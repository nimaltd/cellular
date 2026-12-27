/**
 * @file        cell_call.c
 * @brief       Voice calls.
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

#if (CELL_USE_CALL != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* How often a call is looked at while there is one. */
#define CELL_CALL_LOOK_MS       1000U

/* What the other end can say in place of an OK. */
#define CELL_CALL_OVER          "OK|NO CARRIER|BUSY|NO ANSWER|NO DIALTONE|NO DIAL TONE"

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t  cell_call_begin(void);
static void        cell_call_look(uint32_t ago);
static cell_call_t cell_call_state(int32_t state);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Call a number. How it goes on is told by cell_call_cb(), and is in cell.data.call.
 *
 * @param[in] number  The number: digits, with a plus in front for one of another country.
 * @return CELL_ERR_NONE when it is on its way, CELL_ERR_INVALID for another character,
 *         CELL_ERR_NETWORK when not registered, or another CELL_ERR_ value.
 */
cell_err_t cell_call_dial(const char *number)
{
    cell_err_t err = CELL_ERR_MUTEX;
    size_t     len;

    assert_param(number != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_call_begin();
        len = strlen(number);

        if ((err == CELL_ERR_NONE) &&
            ((len == 0U) || (len >= CELL_NUMBER_SIZE) || (strspn(number, "+0123456789*#") != len)))
        {
            err = CELL_ERR_INVALID;
        }

        if (err == CELL_ERR_NONE)
        {
            /* The semicolon makes it a voice call. */
            err = cell_send(CELL_CALL_OVER, CELL_CALL_MS, "ATD%s;", number);
        }

        if (err == CELL_ERR_NONE)
        {
            /* It may be the one that is there, to call back. */
            memmove(cell.data.number, number, len + 1U);
            cell.data.call = CELL_CALL_DIALING;
            cell_call_look(0U);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Answer the call that comes in.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_call_answer(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_call_begin();

        if (err == CELL_ERR_NONE)
        {
            err = cell_send(CELL_CALL_OVER, CELL_CALL_MS, "ATA");
            cell_call_look(CELL_CALL_LOOK_MS);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief End the call, or refuse the one that comes in.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_call_end(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(true);

        if (err == CELL_ERR_NONE)
        {
            err = cell_send("OK", CELL_CALL_MS, CELL_HANG_UP);
            cell_call_look(CELL_CALL_LOOK_MS);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send the tones of keys during a call.
 *
 * @param[in] keys  The keys: 0 to 9, * and #, and A to D.
 * @return CELL_ERR_NONE, CELL_ERR_INVALID for another character, or another CELL_ERR_ value.
 */
cell_err_t cell_call_keys(const char *keys)
{
    cell_err_t err = CELL_ERR_MUTEX;
    const char *key;

    assert_param(keys != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(true);

        if ((err == CELL_ERR_NONE) && (keys[strspn(keys, "0123456789*#ABCD")] != '\0'))
        {
            err = CELL_ERR_INVALID;
        }

        /* One at a time: how several are written is another thing on every module. */
        for (key = keys; (*key != '\0') && (err == CELL_ERR_NONE); key++)
        {
            err = cell_send("OK", CELL_ANSWER_MS, "AT+VTS=\"%c\"", *key);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief A call goes another way. Does nothing until you write your own.
 *
 * Comes from cell_process(), and may call every function of the library.
 *
 * @param[in] call    How it goes now.
 * @param[in] number  Whom it is with, empty for one who hides it.
 */
__weak void cell_call_cb(cell_call_t call, const char *number)
{
    (void)call;
    (void)number;
}

/*****************************************************************************************************/
/**
 * @brief A key was pressed at the other end. Does nothing until you write your own.
 *
 * Comes from cell_process(), and may call every function of the library.
 *
 * @param[in] key  The key: 0 to 9, * or #, or A to D.
 */
__weak void cell_call_key_cb(char key)
{
    (void)key;
}

/*****************************************************************************************************/
/**
 * @brief See how the call goes.
 */
void cell_call_watch(void)
{
    int32_t    state  = -1;
    const char *found = NULL;
    const char *line;

    if (cell.priv.ring && cell_over(cell.priv.ring_asked, CELL_CALL_LOOK_MS))
    {
        cell_call_look(0U);

        if (cell_send("OK", CELL_ANSWER_MS, "AT+CLCC") == CELL_ERR_NONE)
        {
            /* +CLCC: 1,1,4,0,0,"+989121234567",145 has the state third and the kind fourth. A 4G module
               lists its internet too, as another kind. */
            line = cell_find("+CLCC:");

            while (*line != '\0')
            {
                if ((cell_int(line, 3U) == 0) && ((found == NULL) || (cell_int(line, 2U) < state)))
                {
                    /* The one being talked to comes before one that waits. */
                    found = line;
                    state = cell_int(line, 2U);
                }

                line = &line[strcspn(line, "\n")];
                line = &line[strspn(line, "\n")];
            }

            if (found != NULL)
            {
                cell_text(found, 5U, cell.data.number, sizeof(cell.data.number));
            }

            cell.data.call = (found != NULL) ? cell_call_state(state) : CELL_CALL_NONE;
            cell.priv.ring = (found != NULL);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Tell the user how it goes.
 */
void cell_call_tell(void)
{
    char key;

    if (cell.priv.told_call != cell.data.call)
    {
        cell.priv.told_call = cell.data.call;
        cell_call_cb(cell.priv.told_call, cell.data.number);
    }

    while (cell.priv.key_out != cell.priv.key_in)
    {
        /* Off the list first: a callback may call cell_process() too. */
        key               = cell.priv.keys[cell.priv.key_out];
        cell.priv.key_out = (uint8_t)((cell.priv.key_out + 1U) % sizeof(cell.priv.keys));
        cell_call_key_cb(key);
    }
}

/*****************************************************************************************************/
/**
 * @brief Keep a key that was pressed at the other end. One too many is dropped.
 *
 * @param[in] key  The key.
 */
void cell_call_key(char key)
{
    uint8_t next = (uint8_t)((cell.priv.key_in + 1U) % sizeof(cell.priv.keys));

    if (next != cell.priv.key_out)
    {
        cell.priv.keys[cell.priv.key_in] = key;
        cell.priv.key_in                 = next;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a call comes in, or one has ended.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line.
 */
void cell_on_ring(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_call_look(CELL_CALL_LOOK_MS);
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See whether a call can be made or answered now.
 *
 * @return CELL_ERR_NONE, or why not.
 */
static cell_err_t cell_call_begin(void)
{
    cell_err_t err = cell_begin(true);

    if ((err == CELL_ERR_NONE) && !cell.data.registered)
    {
        err = CELL_ERR_NETWORK;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Look at the call from now on.
 *
 * @param[in] ago  How long the last look is taken to be ago. CELL_CALL_LOOK_MS for a look at once.
 */
static void cell_call_look(uint32_t ago)
{
    cell.priv.ring       = true;
    cell.priv.ring_asked = HAL_GetTick() - ago;
}

/*****************************************************************************************************/
/**
 * @brief Say how a call goes, from the number the module has for it.
 *
 * @param[in] state  The number.
 * @return How it goes.
 */
static cell_call_t cell_call_state(int32_t state)
{
    cell_call_t call;

    switch (state)
    {
        case 0:
            call = CELL_CALL_ACTIVE;
            break;

        case 1:
            call = CELL_CALL_HELD;
            break;

        case 2:
            call = CELL_CALL_DIALING;
            break;

        case 3:
            call = CELL_CALL_RINGING;
            break;

        default:
            /* 4 comes in, and 5 waits behind another one. */
            call = CELL_CALL_INCOMING;
            break;
    }

    return call;
}

#endif /* CELL_USE_CALL */
