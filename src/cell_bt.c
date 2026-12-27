/**
 * @file        cell_bt.c
 * @brief       Bluetooth: a serial port without a wire, for a phone or any other device.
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
#include <stdio.h>
#include <string.h>

#if (CELL_USE_BT != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* Times, in milliseconds. */
#define CELL_BT_PAIR_MS         40000U  /* Two devices, until they know each other. */
#define CELL_BT_LINK_MS         30000U  /* A connection, until it is there.         */

/* The PIN another device may have. */
#define CELL_BT_KEY_MIN         4U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_bt_begin(void);
static cell_err_t cell_bt_start(void);
static cell_err_t cell_bt_search(void);
static cell_err_t cell_bt_take(void *data, uint16_t size, uint16_t *len);
static void       cell_bt_look(void);
static bool       cell_bt_is_pin(const char *pin, size_t min, size_t max);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Turn Bluetooth on, so that others see the module by a name and can connect. It comes back by
 *        itself when the module has restarted.
 *
 * @param[in] name  The name, 1 to 18 bytes in UTF-8.
 * @param[in] pin   Four digits that others need to pair, NULL to let everybody in.
 * @return CELL_ERR_NONE, CELL_ERR_UNSUPPORTED for a module without Bluetooth, or a PIN on one that has
 *         none, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_on(const char *name, const char *pin)
{
    cell_err_t err = CELL_ERR_MUTEX;
    size_t     len;

    assert_param(name != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(true);
        len = strlen(name);

        if (err != CELL_ERR_NONE)
        {
            /* As it is. */
        }
        else if ((len == 0U) || (len >= sizeof(cell.priv.bt_name)) || !cell_plain(name) ||
                 !cell_bt_is_pin(pin, sizeof(cell.priv.bt_pin) - 1U, sizeof(cell.priv.bt_pin) - 1U))
        {
            err = CELL_ERR_INVALID;
        }
        else
        {
            strcpy(cell.priv.bt_name, name);
            strcpy(cell.priv.bt_pin, (pin != NULL) ? pin : "");

            err                 = cell_bt_start();
            cell.priv.bt_wanted = (err == CELL_ERR_NONE);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn Bluetooth off.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_bt_off(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(false);

        if (err == CELL_ERR_NONE)
        {
            /* It is off already in a module that is off. */
            err = cell.priv.bt_ready ? cell_module_bt_off() : CELL_ERR_NONE;

            cell.priv.bt_wanted = false;
            cell_bt_drop();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Look for devices nearby, which takes 10 to 15 seconds.
 *
 * @param[out] devices  Where they go.
 * @param[in]  size     The room there. More than that are left out.
 * @param[out] count    How many there are.
 * @return CELL_ERR_NONE, also when there is none, CELL_ERR_OFF before cell_bt_on(), or another CELL_ERR_
 *         value.
 */
cell_err_t cell_bt_scan(cell_bt_device_t *devices, uint8_t size, uint8_t *count)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(devices != NULL);
    assert_param(count != NULL);

    *count = 0U;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_begin();

        if (err == CELL_ERR_NONE)
        {
            cell.priv.bt_list  = devices;
            cell.priv.bt_size  = size;
            cell.priv.bt_count = 0U;

            err    = cell_bt_search();
            *count = cell.priv.bt_count;

            /* Nothing may write there from here on. */
            cell.priv.bt_size = 0U;
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Connect to a device, and pair with it before that if need be.
 *
 * @param[in] address  Its address, as cell_bt_scan() gives it: "00:1A:7D:DA:71:11".
 * @param[in] pin      The PIN of that device, 4 to 16 digits. NULL for one without.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when it is not there, CELL_ERR_REFUSED when it does not want
 *         to, CELL_ERR_BUSY when another one is connected, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_connect(const char *address, const char *pin)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(address != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_begin();

        if (err != CELL_ERR_NONE)
        {
            /* As it is. */
        }
        else if (!cell_bt_is_pin(pin, CELL_BT_KEY_MIN, sizeof(cell.priv.bt_key) - 1U) ||
                 !cell_bt_address(cell.priv.bt_target, address))
        {
            err = CELL_ERR_INVALID;
        }
        else if (cell.data.bt)
        {
            err = CELL_ERR_BUSY;
        }
        else
        {
            strcpy(cell.priv.bt_key, (pin != NULL) ? pin : "");

            err = cell_module_bt_connect();
            err = (err == CELL_ERR_NONE) ? cell_bt_until(CELL_BT_LINK_MS) : err;

            if ((err == CELL_ERR_NONE) && !cell.data.bt)
            {
                err = CELL_ERR_REFUSED;
            }

            cell.priv.bt_key[0] = '\0';
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Close the connection.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_disconnect(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_begin();

        if ((err == CELL_ERR_NONE) && !cell.data.bt)
        {
            err = CELL_ERR_CLOSED;
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_bt_disconnect();

            if (err == CELL_ERR_NONE)
            {
                cell_bt_unlinked();
            }
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send bytes to the device that is connected.
 *
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when nobody is connected, CELL_ERR_INVALID for a byte the module
 *         cannot send, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_send(const void *data, size_t len)
{
    const uint8_t *next = data;
    size_t        left  = len;
    cell_err_t    err   = CELL_ERR_NONE;
    uint16_t      count;

    assert_param(data != NULL);

    while ((left > 0U) && (err == CELL_ERR_NONE))
    {
        count = (left < UINT16_MAX) ? (uint16_t)left : (uint16_t)UINT16_MAX;
        err   = CELL_ERR_MUTEX;

        /* Given back after each piece, so other threads get at the module. */
        if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
        {
            err = cell_bt_begin();

            if (err == CELL_ERR_NONE)
            {
                err = cell.data.bt ? cell_module_bt_send(next, &count) : CELL_ERR_CLOSED;

                /* It may have gone while the bytes were on their way. */
                err = ((err != CELL_ERR_NONE) && cell.data.on && !cell.data.bt) ? CELL_ERR_CLOSED : err;
            }

            osal_mutex_unlock(&cell.priv.mutex);
        }

        next += count;
        left -= count;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get the bytes there are, or wait for some.
 *
 * @param[out] data        Where they go.
 * @param[in]  size        The room there.
 * @param[out] len         How many came: 1 to size with CELL_ERR_NONE, and 0 otherwise.
 * @param[in]  timeout_ms  How long to wait for the first one, 0 for not at all.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when none came, CELL_ERR_CLOSED when nobody is connected and
 *         all is read, CELL_ERR_LOST when more came than fits into CELL_BT_SIZE, or another CELL_ERR_
 *         value.
 */
cell_err_t cell_bt_receive(void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms)
{
    uint32_t   start = HAL_GetTick();
    cell_err_t err;

    assert_param(data != NULL);
    assert_param(len != NULL);

    *len = 0U;

    do
    {
        err = CELL_ERR_MUTEX;

        if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
        {
            err = (size > 0U) ? cell_begin(false) : CELL_ERR_INVALID;

            if (err == CELL_ERR_NONE)
            {
                err = cell_bt_take(data, size, len);
            }

            osal_mutex_unlock(&cell.priv.mutex);
        }

        if ((err == CELL_ERR_TIMEOUT) && (timeout_ms > 0U))
        {
            cell_rest();
        }
    }
    while ((err == CELL_ERR_TIMEOUT) && !cell_over(start, timeout_ms));

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Forget every device that has paired. Each has to pair again.
 *
 * @return CELL_ERR_NONE, CELL_ERR_BUSY while one is connected, CELL_ERR_UNSUPPORTED for a module that
 *         cannot do it, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_forget(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_begin();

        if (err == CELL_ERR_NONE)
        {
            err = cell.data.bt ? CELL_ERR_BUSY : cell_module_bt_forget();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn it on again after a restart, and answer what the module asks.
 */
void cell_bt_watch(void)
{
#if (CELL_AUTO_ON != 0)
    if (cell.data.on && cell.priv.bt_wanted && !cell.priv.bt_ready &&
        cell_over(cell.priv.bt_tried, CELL_RETRY_MS))
    {
        (void)cell_bt_start();
    }
#endif

    cell_bt_look();
}

/*****************************************************************************************************/
/**
 * @brief Take note that the module does not have it on. It is tried again at once.
 */
void cell_bt_drop(void)
{
    cell_bt_unlinked();

    cell.priv.bt_ready = false;
    cell.priv.bt_tried = HAL_GetTick() - CELL_RETRY_MS;
}

/*****************************************************************************************************/
/**
 * @brief Wait until cell.priv.bt_waits is 0. Whoever sets it does so before the command, as the event may
 *        come right behind the answer.
 *
 * @param[in] ms  How long.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT, or CELL_ERR_OFF when the module goes off.
 */
cell_err_t cell_bt_until(uint32_t ms)
{
    uint32_t   start = HAL_GetTick();
    cell_err_t err;

    do
    {
        cell_rest();
        cell_bt_look();

        if (cell.priv.down || !cell.data.on)
        {
            err = CELL_ERR_OFF;
        }
        else
        {
            err = (cell.priv.bt_waits == 0U) ? CELL_ERR_NONE : CELL_ERR_TIMEOUT;
        }
    }
    while ((err == CELL_ERR_TIMEOUT) && !cell_over(start, ms));

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Say that something has come, for the call that may wait for it.
 *
 * @param[in] what  One of CELL_BT_SCAN and those below it.
 */
void cell_bt_done(uint8_t what)
{
    /* A phone may connect by itself in the middle of a search. */
    if (cell.priv.bt_waits == what)
    {
        cell.priv.bt_waits = 0U;
    }
}

/*****************************************************************************************************/
/**
 * @brief Take note of a connection.
 *
 * @param[in] address  Whom it is with.
 * @param[in] ready    false for one that cannot be used before its first bytes have come.
 */
void cell_bt_linked(const char *address, bool ready)
{
    (void)cell_bt_address(cell.data.bt_address, address);

    /* What the last one sent is not from this one. */
    cell.priv.bt_out  = 0U;
    cell.priv.bt_len  = 0U;
    cell.priv.bt_lost = false;
    cell.data.bt      = ready;
    cell_bt_done(CELL_BT_LINK);
}

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more, or that there will be none. What came can still be read.
 */
void cell_bt_unlinked(void)
{
    cell.data.bt = false;
    cell_bt_done(CELL_BT_LINK);
}

/*****************************************************************************************************/
/**
 * @brief Keep bytes that came until the user reads them.
 *
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 */
void cell_bt_put(const void *data, size_t len)
{
    const uint8_t *bytes = data;
    size_t        i;

    for (i = 0U; i < len; i++)
    {
        /* Nothing goes in behind a hole before the user knows of it. */
        cell.priv.bt_lost = cell.priv.bt_lost || (cell.priv.bt_len >= CELL_BT_SIZE);

        if (!cell.priv.bt_lost)
        {
            cell.priv.bt_data[((uint32_t)cell.priv.bt_out + cell.priv.bt_len) % CELL_BT_SIZE] = bytes[i];
            cell.priv.bt_len++;
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Take note of a device that was found, for the list of the user and for a call that looks for it.
 *
 * @param[in] address  Its address, as cell_bt_address() makes it.
 * @param[in] id       Its number in the module.
 * @param[in] name     Its name, which may have quotes around it.
 * @param[in] len      The length of that.
 */
void cell_bt_found(const char *address, uint8_t id, const char *name, size_t len)
{
    bool             quoted = (len >= 2U) && (name[0] == '"');
    size_t           count  = quoted ? (len - 2U) : len;
    uint8_t          i      = 0U;
    cell_bt_device_t *device;

    if (strcmp(address, cell.priv.bt_target) == 0)
    {
        cell.priv.bt_id = id;
    }

    /* Some are found more than once. */
    while ((i < cell.priv.bt_count) && (strcmp(address, cell.priv.bt_list[i].address) != 0))
    {
        i++;
    }

    if (i < cell.priv.bt_size)
    {
        device = &cell.priv.bt_list[i];
        strcpy(device->address, address);

        if (count >= sizeof(device->name))
        {
            /* Not in the middle of a character. */
            count = sizeof(device->name) - 1U;

            while ((count > 0U) && (((uint8_t)name[count + (quoted ? 1U : 0U)] & 0xC0U) == 0x80U))
            {
                count--;
            }
        }

        memcpy(device->name, &name[quoted ? 1U : 0U], count);
        device->name[count] = '\0';
        cell.priv.bt_count  = (i == cell.priv.bt_count) ? (uint8_t)(i + 1U) : cell.priv.bt_count;
    }
}

/*****************************************************************************************************/
/**
 * @brief Read an address, with colons or without, into one such as "00:1A:7D:DA:71:11".
 *
 * @param[out] out   CELL_BT_ADDRESS_SIZE bytes, empty when it is none.
 * @param[in]  text  Where it begins, or the quote in front of it.
 * @return true when it is an address.
 */
bool cell_bt_address(char *out, const char *text)
{
    const char *next = &text[(*text == '"') ? 1 : 0];
    bool       good  = true;
    size_t     i;

    for (i = 0U; (i < CELL_BT_ADDRESS_SIZE) && good; i += 3U)
    {
        good = (strspn(next, CELL_BT_DIGITS) >= 2U);

        if (good)
        {
            (void)snprintf(&out[i], CELL_BT_ADDRESS_SIZE - i, "%02X:", cell_hex(next));
            next = &next[2];
            next = &next[((*next == ':') && ((i + 3U) < CELL_BT_ADDRESS_SIZE)) ? 1 : 0];
        }
    }

    /* More digits make it something else. */
    good = good && (strchr("\", ", *next) != NULL);

    out[good ? (CELL_BT_ADDRESS_SIZE - 1U) : 0U] = '\0';

    return good;
}

#if (CELL_MODULE != CELL_MODULE_QUECTEL)
/*****************************************************************************************************/
/**
 * @brief Get the number that cell.priv.bt_target has among the devices that have paired, and pair with it
 *        first if it has none.
 *
 * @param[out] id  The number, 0 for none.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when it is not there, CELL_ERR_REFUSED when it does not want to
 *         or needs another PIN, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_meet(uint8_t *id)
{
    cell_err_t err = CELL_ERR_NONE;

    *id = cell_module_bt_known();

    if (*id == 0U)
    {
        /* One that has not can only be named by its place in the last search. */
        err = cell_bt_search();

        if ((err == CELL_ERR_NONE) && (cell.priv.bt_id == 0U))
        {
            err = CELL_ERR_TIMEOUT;
        }

        if (err == CELL_ERR_NONE)
        {
            cell.priv.bt_waits = CELL_BT_PAIR;
            err                = cell_send("OK", CELL_ANSWER_MS, "AT+BTPAIR=0,%u", cell.priv.bt_id);
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_bt_until(CELL_BT_PAIR_MS);
        }

        if (err == CELL_ERR_NONE)
        {
            *id = cell_module_bt_known();
            err = (*id == 0U) ? CELL_ERR_REFUSED : CELL_ERR_NONE;
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Find the address in a line, which stands behind a name that may have anything in it.
 *
 * @param[in]  line     The line.
 * @param[in]  index    Which value the name is.
 * @param[out] address  The address, CELL_BT_ADDRESS_SIZE bytes. Empty when there is none.
 * @return The comma between the two, or the end of the line.
 */
const char *cell_bt_behind(const char *line, uint32_t index, char *address)
{
    const char *next = cell_value(line, index);
    bool       found = false;

    next       = &next[strcspn(next, ",")];
    address[0] = '\0';

    while ((*next != '\0') && !found)
    {
        found = cell_bt_address(address, &next[1U + strspn(&next[1], " ")]);

        if (!found)
        {
            next++;
            next = &next[strcspn(next, ",")];
        }
    }

    return next;
}

/*****************************************************************************************************/
/**
 * @brief Event: a device was found.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTSCAN: 0,2,"My phone",00:1a:7d:da:71:10,-55
 */
void cell_on_bt_found(atc_t *handle, const atc_message_t *message)
{
    const char *name = cell_value(message->line, 2U);
    char       address[CELL_BT_ADDRESS_SIZE];
    const char *end = cell_bt_behind(message->line, 2U, address);

    (void)handle;

    if (address[0] != '\0')
    {
        cell_bt_found(address, (uint8_t)cell_int(message->line, 1U), name, (size_t)(end - name));
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: the search is over.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTSCAN: 1
 */
void cell_on_bt_scanned(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_bt_done(CELL_BT_SCAN);
}

/*****************************************************************************************************/
/**
 * @brief Event: two devices have paired, or will not. Which of it shows in the list of those that have.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTPAIR: 1,"My phone",00:1a:7d:da:71:10
 */
void cell_on_bt_paired(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_bt_done(CELL_BT_PAIR);
}
#endif

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See whether Bluetooth can be used now. First thing with the mutex.
 *
 * @return CELL_ERR_NONE, CELL_ERR_OFF when it or the module is off, or another CELL_ERR_ value.
 */
static cell_err_t cell_bt_begin(void)
{
    cell_err_t err = cell_begin(true);

    return ((err == CELL_ERR_NONE) && !cell.priv.bt_ready) ? CELL_ERR_OFF : err;
}

/*****************************************************************************************************/
/**
 * @brief Turn it on with what cell_bt_on() was given.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_bt_start(void)
{
    cell_err_t err;

    /* Before the commands: when the module goes off meanwhile, cell_bt_drop() says to try at once. */
    cell_bt_drop();
    cell.priv.bt_tried = HAL_GetTick();

    err                = cell_module_bt_on();
    cell.priv.bt_ready = (err == CELL_ERR_NONE);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Look for devices, and wait until that is over.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_bt_search(void)
{
    cell_err_t err;

    cell.priv.bt_waits = CELL_BT_SCAN;
    err                = cell_module_bt_scan(true);

    if (err == CELL_ERR_NONE)
    {
#if (CELL_MODULE != CELL_MODULE_QUECTEL)
        if (*cell_find("+BTSCAN:") != '\0')
        {
            /* Some firmware says OK last of all, and what came before it is in the answer. */
            cell_bt_done(CELL_BT_SCAN);
        }
#endif

        err = cell_bt_until(CELL_BT_SCAN_MS);

        if (err == CELL_ERR_TIMEOUT)
        {
            /* What it has found is as good, though it did not say that it is done. */
            err = cell_module_bt_scan(false);
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get what came.
 *
 * @param[out] data  Where it goes.
 * @param[in]  size  The room there.
 * @param[out] len   How many bytes it is.
 * @return CELL_ERR_NONE for 1 or more, CELL_ERR_TIMEOUT for none, or another CELL_ERR_ value.
 */
static cell_err_t cell_bt_take(void *data, uint16_t size, uint16_t *len)
{
    uint8_t    *bytes = data;
    cell_err_t err    = CELL_ERR_NONE;
    uint16_t   count;
    uint16_t   i;

    /* Some may be in already. */
    cell_bt_look();

    count = (cell.priv.bt_len < size) ? cell.priv.bt_len : size;

    for (i = 0U; i < count; i++)
    {
        bytes[i]         = cell.priv.bt_data[cell.priv.bt_out];
        cell.priv.bt_out = (uint16_t)((cell.priv.bt_out + 1U) % CELL_BT_SIZE);
    }

    cell.priv.bt_len = (uint16_t)(cell.priv.bt_len - count);
    *len             = count;

    if (count > 0U)
    {
        /* What came before a hole is good. */
    }
    else if (cell.priv.bt_lost)
    {
        cell.priv.bt_lost = false;
        err               = CELL_ERR_LOST;
    }
    else
    {
        err = cell.data.bt ? CELL_ERR_TIMEOUT : CELL_ERR_CLOSED;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read what came, and answer what the module wants to know: it does not wait for long.
 */
static void cell_bt_look(void)
{
    uint8_t what;

    (void)atc_process(&cell.priv.atc);

    /* Not for a module that has it on from an earlier run of this program. */
    what              = cell.priv.bt_ready ? cell.priv.bt_asks : 0U;
    cell.priv.bt_asks = 0U;

    if (what != 0U)
    {
        cell_module_bt_answer(what);

        if (*cell_find("+BTPAIR:") != '\0')
        {
            /* It was that fast. */
            cell_bt_done(CELL_BT_PAIR);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief See whether a text can be a PIN.
 *
 * @param[in] pin  The text, NULL for none.
 * @param[in] min  The fewest digits.
 * @param[in] max  The most.
 * @return true for one that can, and for none.
 */
static bool cell_bt_is_pin(const char *pin, size_t min, size_t max)
{
    size_t len = (pin != NULL) ? strlen(pin) : min;

    return (len >= min) && (len <= max) && ((pin == NULL) || (strspn(pin, "0123456789") == len));
}

#endif /* CELL_USE_BT */
