/**
 * @file        cell_bt_phone.c
 * @brief       Bluetooth and calls: be the hands-free set of a phone, or give your own calls to a headset.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 * @linkedin    https://www.linkedin.com/in/nimaltd
 * @youtube     https://www.youtube.com/@nimaltd
 * @instagram   https://instagram.com/github.nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 */

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "cell_priv.h"
#include <string.h>

#if (CELL_USE_BT_PHONE != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* How often the call of the phone is looked at while there is one. */
#define CELL_BT_PHONE_LOOK_MS   1000U

/* The steps of the volume, as the standard has them. */
#define CELL_BT_PHONE_LOUD      15U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_bt_phone_begin(void);
static void       cell_bt_phone_ask(uint32_t ago);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Connect to a phone, to be its hands-free set: its calls are heard here. A phone can also do so by
 *        itself, once cell_bt_on() was called.
 *
 * @param[in] address  Its address, as cell_bt_scan() gives it: "00:1A:7D:DA:71:11".
 * @param[in] pin      Its PIN, 4 to 16 digits. NULL for one without.
 * @return As cell_bt_connect(), and CELL_ERR_UNSUPPORTED for a module that cannot do it.
 */
cell_err_t cell_bt_phone_connect(const char *address, const char *pin)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(address != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_join(CELL_BT_PHONE, &cell.data.bt_phone, address, pin);
        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Close that connection.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_phone_disconnect(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_leave(CELL_BT_PHONE, &cell.data.bt_phone);

        if (err == CELL_ERR_NONE)
        {
            cell_bt_phone_unlinked();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Call a number with the phone. How it goes on is told by cell_bt_phone_cb(), and is in
 *        cell.data.bt_call.
 *
 * @param[in] number  The number, or NULL to call the last one once more.
 * @return CELL_ERR_NONE when it is on its way, CELL_ERR_CLOSED when no phone is connected,
 *         CELL_ERR_INVALID for another character than a number has, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_phone_dial(const char *number)
{
    cell_err_t err = CELL_ERR_MUTEX;
    size_t     len;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_phone_begin();
        len = (number != NULL) ? strlen(number) : 0U;

        if ((err == CELL_ERR_NONE) && (number != NULL) &&
            ((len == 0U) || (len >= CELL_NUMBER_SIZE) || (strspn(number, "+0123456789*#") != len)))
        {
            err = CELL_ERR_INVALID;
        }

        err = (err == CELL_ERR_NONE) ? cell_module_bt_phone_dial(number) : err;

        if ((err == CELL_ERR_NONE) && cell.data.bt_phone)
        {
            /* The phone may have said more by now. The number may be the one that is there. */
            cell.data.bt_call = (cell.data.bt_call == CELL_CALL_NONE) ? CELL_CALL_DIALING : cell.data.bt_call;
            memmove(cell.data.bt_number, (number != NULL) ? number : "", len + 1U);
            cell_bt_phone_ask(0U);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Answer the call that comes in on the phone.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when no phone is connected, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_phone_answer(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_phone_begin();

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_bt_phone_answer();
            cell_bt_phone_ask(CELL_BT_PHONE_LOOK_MS);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief End the phone's call, or refuse the one that comes in.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when no phone is connected, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_phone_end(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_phone_begin();

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_bt_phone_end();
            cell_bt_phone_ask(CELL_BT_PHONE_LOOK_MS);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send the tones of keys during the phone's call.
 *
 * @param[in] keys  The keys: 0 to 9, * and #, and A to D.
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when no phone is connected, CELL_ERR_INVALID for another
 *         character, CELL_ERR_UNSUPPORTED for a module that cannot do it, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_phone_keys(const char *keys)
{
    cell_err_t err = CELL_ERR_MUTEX;
    const char *key;

    assert_param(keys != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_phone_begin();

        if ((err == CELL_ERR_NONE) && (keys[strspn(keys, "0123456789*#ABCD")] != '\0'))
        {
            err = CELL_ERR_INVALID;
        }

        for (key = keys; (*key != '\0') && (err == CELL_ERR_NONE); key++)
        {
            err = cell_module_bt_phone_key(*key);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Say how loud the phone's calls are here.
 *
 * @param[in] percent  0 to 100. There are 16 steps, and 0 is quiet but not silent on some modules.
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when no phone is connected, CELL_ERR_INVALID for more than 100, or
 *         another CELL_ERR_ value.
 */
cell_err_t cell_bt_phone_volume(uint8_t percent)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_phone_begin();

        if ((err == CELL_ERR_NONE) && (percent > 100U))
        {
            err = CELL_ERR_INVALID;
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_bt_phone_volume((uint8_t)(((percent * CELL_BT_PHONE_LOUD) + 50U) / 100U));
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief The phone's call goes another way. Does nothing until you write your own.
 *
 * Comes from cell_process(), and may call every function of the library.
 *
 * @param[in] call    How it goes now.
 * @param[in] number  Whom it is with, empty when nobody says.
 */
__weak void cell_bt_phone_cb(cell_call_t call, const char *number)
{
    (void)call;
    (void)number;
}

/*****************************************************************************************************/
/**
 * @brief Connect to a headset, which gets the sound of the module's own calls and has its microphone. A
 *        headset can also do so by itself, once cell_bt_on() was called.
 *
 * @param[in] address  Its address, as cell_bt_scan() gives it: "00:1A:7D:DA:71:11".
 * @param[in] pin      Its PIN, 4 to 16 digits, often "0000". NULL for one without.
 * @return As cell_bt_connect(), and CELL_ERR_UNSUPPORTED for a module that cannot do it.
 */
cell_err_t cell_bt_headset_connect(const char *address, const char *pin)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(address != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_join(CELL_BT_HEADSET, &cell.data.bt_headset, address, pin);
        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Close that connection. The sound comes back to the module.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_headset_disconnect(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_leave(CELL_BT_HEADSET, &cell.data.bt_headset);

        if (err == CELL_ERR_NONE)
        {
            cell_bt_headset_unlinked();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief See how the call of the phone goes, if the module has to be asked, and give a new headset its
 *        sound.
 */
void cell_bt_phone_watch(void)
{
    if (cell.priv.bt_headset_new)
    {
        cell.priv.bt_headset_new = false;
        cell_module_bt_headset();
    }

    if (cell.data.bt_phone && cell.priv.bt_phone_look &&
        cell_over(cell.priv.bt_phone_asked, CELL_BT_PHONE_LOOK_MS))
    {
        /* Set again by whatever is told meanwhile, and as long as there is a call. */
        cell.priv.bt_phone_look  = false;
        cell.priv.bt_phone_asked = HAL_GetTick();

        cell_module_bt_phone_look();

        cell.priv.bt_phone_look = cell.priv.bt_phone_look || (cell.data.bt_call != CELL_CALL_NONE);
    }
}

/*****************************************************************************************************/
/**
 * @brief Tell the user how it goes.
 */
void cell_bt_phone_tell(void)
{
    if (cell.priv.told_bt_call != cell.data.bt_call)
    {
        cell.priv.told_bt_call = cell.data.bt_call;
        cell_bt_phone_cb(cell.priv.told_bt_call, cell.data.bt_number);
    }
}

/*****************************************************************************************************/
/**
 * @brief Take note of a phone.
 *
 * @param[in] address  Which one.
 */
void cell_bt_phone_linked(const char *address)
{
    (void)cell_bt_address(cell.data.bt_phone_address, address);

    /* It may be in the middle of a call. */
    cell.data.bt_phone     = true;
    cell.priv.bt_phone_new = true;
    cell_bt_phone_ask(CELL_BT_PHONE_LOOK_MS);
    cell_bt_done(CELL_BT_PHONE);
}

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more. Its call goes on without us.
 */
void cell_bt_phone_unlinked(void)
{
    cell.data.bt_phone = false;
    cell.data.bt_call  = CELL_CALL_NONE;
    memset(cell.priv.bt_phone_says, 0, sizeof(cell.priv.bt_phone_says));
    cell_bt_done(CELL_BT_PHONE);
}

/*****************************************************************************************************/
/**
 * @brief Take note of a headset.
 *
 * @param[in] address  Which one.
 */
void cell_bt_headset_linked(const char *address)
{
    (void)cell_bt_address(cell.data.bt_headset_address, address);

    cell.data.bt_headset     = true;
    cell.priv.bt_headset_new = true;
    cell_bt_done(CELL_BT_HEADSET);
}

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more.
 */
void cell_bt_headset_unlinked(void)
{
    cell.data.bt_headset     = false;
    cell.priv.bt_headset_new = false;
    cell_bt_done(CELL_BT_HEADSET);
}

/*****************************************************************************************************/
/**
 * @brief Event: something about the phone's call has changed.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line.
 */
void cell_on_bt_phone(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_bt_phone_ask(CELL_BT_PHONE_LOOK_MS);
}

/*****************************************************************************************************/
/**
 * @brief The default for a module that cannot be a hands-free set. No phone is ever connected then.
 *
 * @param[in] number  The number.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_bt_phone_dial(const char *number)
{
    (void)number;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief The same.
 *
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_bt_phone_answer(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief The same.
 *
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_bt_phone_end(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief The default for a module that has no command for keys.
 *
 * @param[in] key  The key.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_bt_phone_key(char key)
{
    (void)key;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief The default for a module that cannot be a hands-free set.
 *
 * @param[in] volume  How loud.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_bt_phone_volume(uint8_t volume)
{
    (void)volume;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief The default for a module that tells of each change by itself.
 */
__weak void cell_module_bt_phone_look(void)
{
}

/*****************************************************************************************************/
/**
 * @brief The default for a module that takes no headset.
 */
__weak void cell_module_bt_headset(void)
{
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See whether a phone is there. First thing with the mutex.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when there is none, or another CELL_ERR_ value.
 */
static cell_err_t cell_bt_phone_begin(void)
{
    cell_err_t err = cell_bt_begin();

    return ((err == CELL_ERR_NONE) && !cell.data.bt_phone) ? CELL_ERR_CLOSED : err;
}

/*****************************************************************************************************/
/**
 * @brief Look at the phone's call from now on.
 *
 * @param[in] ago  How long the last look is taken to be ago. CELL_BT_PHONE_LOOK_MS for a look at once.
 */
static void cell_bt_phone_ask(uint32_t ago)
{
    cell.priv.bt_phone_look  = true;
    cell.priv.bt_phone_asked = HAL_GetTick() - ago;
}

#endif /* CELL_USE_BT_PHONE */
