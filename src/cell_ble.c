/**
 * @file        cell_ble.c
 * @brief       Bluetooth Low Energy: services for others, or those of others.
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
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#if (CELL_USE_BLE != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* Times, in milliseconds. */
#define CELL_BLE_SCAN_MS        10000U  /* A search. It never ends by itself.       */
#define CELL_BLE_LINK_MS        30000U  /* A connection, until it is there.         */

/* All that a characteristic can be. */
#define CELL_BLE_ALL            (CELL_BLE_READ | CELL_BLE_WRITE_FAST | CELL_BLE_WRITE | CELL_BLE_NOTIFY | \
                                 CELL_BLE_INDICATE)

#if (CELL_MODULE == CELL_MODULE_SIM7600)
/* The most characters it takes at once. */
#define CELL_BLE_TEXT           20U
#endif

/* What stands behind the first eight digits of every UUID that has a short form. */
#define CELL_BLE_BASE           "00001000800000805F9B34FB"

/* The two kinds of parts with a name, in what a device tells of itself. */
#define CELL_BLE_NAME_CUT       0x08U
#define CELL_BLE_NAME_WHOLE     0x09U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_ble_begin(void);
static cell_err_t cell_ble_start(void);
static bool       cell_ble_is_table(const cell_ble_row_t *services);
static void       cell_ble_load(const cell_ble_row_t *services);
static cell_err_t cell_ble_reach(void);
static cell_err_t cell_ble_reply(cell_err_t before);
static bool       cell_ble_next(cell_ble_message_t *message, uint8_t *data);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Turn BLE on, to offer services to others or to use theirs. It comes back by itself when the
 *        module has restarted, with the values you gave last.
 *
 * @param[in] name      The name others see, 1 to 18 bytes in UTF-8.
 * @param[in] services  Your table of services, which has to stay where it is. NULL for a client, which
 *                      uses the services of other devices.
 * @return CELL_ERR_NONE, CELL_ERR_UNSUPPORTED for a module without BLE or one that cannot be a client,
 *         CELL_ERR_INVALID for a wrong table, or another CELL_ERR_ value.
 */
cell_err_t cell_ble_on(const char *name, const cell_ble_row_t *services)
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
        else if ((len == 0U) || (len >= sizeof(cell.priv.ble_name)) || !cell_plain(name) ||
                 ((services != NULL) && !cell_ble_is_table(services)))
        {
            err = CELL_ERR_INVALID;
        }
        else
        {
            strcpy(cell.priv.ble_name, name);
            cell.priv.ble_client = (services == NULL);
            cell_ble_load(services);

            err                  = cell_ble_start();
            cell.priv.ble_wanted = (err == CELL_ERR_NONE);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn BLE off.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_ble_off(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(false);

        if (err == CELL_ERR_NONE)
        {
            /* It is off already in a module that is off. */
            err = cell.priv.ble_ready ? cell_module_ble_off() : CELL_ERR_NONE;

            cell.priv.ble_wanted = false;
            cell_ble_drop();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Look for devices nearby, which takes 10 seconds. For a client.
 *
 * @param[out] devices  Where they go.
 * @param[in]  size     The room there. More than that are left out.
 * @param[out] count    How many there are.
 * @return CELL_ERR_NONE, also when there is none, CELL_ERR_OFF before cell_ble_on(), CELL_ERR_INVALID when
 *         that was given services, or another CELL_ERR_ value.
 */
cell_err_t cell_ble_scan(cell_bt_device_t *devices, uint8_t size, uint8_t *count)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(devices != NULL);
    assert_param(count != NULL);

    *count = 0U;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_ble_begin();

        if ((err == CELL_ERR_NONE) && !cell.priv.ble_client)
        {
            err = CELL_ERR_INVALID;
        }

        if (err == CELL_ERR_NONE)
        {
            cell.priv.bt_list      = devices;
            cell.priv.bt_size      = size;
            cell.priv.bt_count     = 0U;
            cell.priv.bt_target[0] = '\0';
            cell.priv.bt_waits     = CELL_BLE_SEEN;

            err = cell_module_ble_scan(true);

            if (err == CELL_ERR_NONE)
            {
                /* For no device in particular, so the time runs out as it should. */
                err = cell_bt_until(CELL_BLE_SCAN_MS);
                err = (err == CELL_ERR_TIMEOUT) ? cell_module_ble_scan(false) : err;
            }

            *count = cell.priv.bt_count;

            /* The list is the user's again. */
            cell.priv.bt_size  = 0U;
            cell.priv.bt_count = 0U;
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Connect to a device, to use its services. For a client. What your table says it tells by itself
 *        reaches cell_ble_cb() from then on.
 *
 * @param[in] address   Its address, as cell_ble_scan() gives it: "00:1A:7D:DA:71:11".
 * @param[in] services  A table of what you use of it, which has to stay where it is.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when it is not there, CELL_ERR_REFUSED when it does not want to or
 *         has not all of your table, CELL_ERR_BUSY when another one is connected, or another CELL_ERR_
 *         value.
 */
cell_err_t cell_ble_connect(const char *address, const cell_ble_row_t *services)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(address != NULL);
    assert_param(services != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_ble_begin();

        if (err != CELL_ERR_NONE)
        {
            /* As it is. */
        }
        else if (!cell.priv.ble_client || !cell_ble_is_table(services) ||
                 !cell_bt_address(cell.priv.bt_target, address))
        {
            err = CELL_ERR_INVALID;
        }
        else if (cell.data.ble)
        {
            err = CELL_ERR_BUSY;
        }
        else
        {
            cell_ble_load(services);
            err = cell_ble_reach();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Close the connection.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when there is none, CELL_ERR_UNSUPPORTED for a module that cannot
 *         do it, or another CELL_ERR_ value.
 */
cell_err_t cell_ble_disconnect(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_ble_begin();

        if ((err == CELL_ERR_NONE) && !cell.data.ble)
        {
            err = CELL_ERR_CLOSED;
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_ble_disconnect();

            if (err == CELL_ERR_NONE)
            {
                cell_ble_unlinked();
            }
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give a characteristic a value. One of yours is there to be read from then on, and is told to whoever
 *        is connected if your table says so. A client writes it to the device it is connected to.
 *
 * @param[in] uuid  The characteristic, one of your table.
 * @param[in] data  The bytes.
 * @param[in] len   How many, up to CELL_BLE_VALUE.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when your value is set but could not be told, as before the other
 *         end has asked for it, or when the other device did not take it, CELL_ERR_CLOSED for a client that is
 *         not connected, CELL_ERR_INVALID for a characteristic that has none of this or bytes the module
 *         cannot send, or another CELL_ERR_ value.
 */
cell_err_t cell_ble_write(const char *uuid, const void *data, uint16_t len)
{
    cell_err_t      err = CELL_ERR_MUTEX;
    cell_ble_char_t *one;

    assert_param(uuid != NULL);
    assert_param(data != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_ble_begin();
        one = cell_ble_named(uuid);

        if (err != CELL_ERR_NONE)
        {
            /* As it is. */
        }
        else if ((one == NULL) || (len > CELL_BLE_VALUE))
        {
            err = CELL_ERR_INVALID;
        }
#if (CELL_MODULE == CELL_MODULE_SIM7600)
        else if (!cell_ble_is_text(data, len))
        {
            err = CELL_ERR_INVALID;
        }
#endif
        else if (!cell.priv.ble_client)
        {
            memset(one->data, 0, sizeof(one->data));
            memcpy(one->data, data, len);
            one->len = (uint8_t)len;
            one->cut = false;

            err = cell_module_ble_tell(one);
        }
        else if (!cell.data.ble)
        {
            err = CELL_ERR_CLOSED;
        }
        else if ((one->row->what & (CELL_BLE_WRITE | CELL_BLE_WRITE_FAST)) == 0U)
        {
            err = CELL_ERR_INVALID;
        }
        else
        {
            cell_ble_expect();
            err = cell_ble_reply(cell_module_ble_write(one, data, len));
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get the value of a characteristic. Of yours it is the last one, whoever wrote it. A client asks the
 *        device it is connected to.
 *
 * @param[in]  uuid  The characteristic, one of your table.
 * @param[out] data  Where the bytes go.
 * @param[in]  size  The room there.
 * @param[out] len   How many there are.
 * @return CELL_ERR_NONE, CELL_ERR_SIZE when it is longer than the room or than CELL_BLE_VALUE,
 *         CELL_ERR_REFUSED when the other device does not give it, CELL_ERR_CLOSED for a client that is not
 *         connected, CELL_ERR_INVALID for one that cannot be read, or another CELL_ERR_ value.
 */
cell_err_t cell_ble_read(const char *uuid, void *data, uint16_t size, uint16_t *len)
{
    cell_err_t      err = CELL_ERR_MUTEX;
    cell_ble_char_t *one;

    assert_param(uuid != NULL);
    assert_param(data != NULL);
    assert_param(len != NULL);

    *len = 0U;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_ble_begin();
        one = cell_ble_named(uuid);

        if (err != CELL_ERR_NONE)
        {
            /* As it is. */
        }
        else if (one == NULL)
        {
            err = CELL_ERR_INVALID;
        }
        else if (!cell.priv.ble_client)
        {
            /* It is here. */
        }
        else if (!cell.data.ble)
        {
            err = CELL_ERR_CLOSED;
        }
        else if ((one->row->what & CELL_BLE_READ) == 0U)
        {
            err = CELL_ERR_INVALID;
        }
        else
        {
            cell_ble_expect();
            cell.priv.ble_handle = one->handle;
            err                  = cell_ble_reply(cell_module_ble_read(one));
        }

        if (err == CELL_ERR_NONE)
        {
            *len = (one->len < size) ? one->len : size;
            err  = (one->cut || (one->len > size)) ? CELL_ERR_SIZE : CELL_ERR_NONE;
            memcpy(data, one->data, *len);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief A value came over BLE: one of yours that the other end has written, or one that the device tells you
 *        of. Does nothing until you write your own.
 *
 * Comes from cell_process(), and from here you may call anything.
 *
 * @param[in] message  The value. Copy what you keep.
 */
__weak void cell_ble_cb(const cell_ble_message_t *message)
{
    (void)message;
}

/*****************************************************************************************************/
/**
 * @brief Turn it on again after a restart, and answer what the module asks.
 */
void cell_ble_watch(void)
{
#if (CELL_AUTO_ON != 0)
    if (cell.data.on && cell.priv.ble_wanted && !cell.priv.ble_ready &&
        cell_over(cell.priv.ble_tried, CELL_RETRY_MS))
    {
        (void)cell_ble_start();
    }
#endif

    cell_ble_look();
}

/*****************************************************************************************************/
/**
 * @brief Hand the values that came to the user. Without the mutex.
 */
void cell_ble_tell(void)
{
    uint8_t            data[CELL_BLE_VALUE + 1U];
    cell_ble_message_t message = {NULL, data, 0U, false};
    bool               there;

    do
    {
        there = false;

        /* Nothing to wait for: the next pass does it as well. */
        if (osal_mutex_lock(&cell.priv.mutex, 0U) == OSAL_ERR_NONE)
        {
            /* Off the list first: a callback may call cell_process() too. */
            there = cell_ble_next(&message, data);
            osal_mutex_unlock(&cell.priv.mutex);
        }

        if (there)
        {
            cell_ble_cb(&message);
        }
    }
    while (there);
}

/*****************************************************************************************************/
/**
 * @brief Take note that the module does not have it on. It is tried again at once.
 */
void cell_ble_drop(void)
{
    cell_ble_unlinked();

    cell.priv.ble_ready = false;
    cell.priv.ble_asks  = 0U;
    cell.priv.ble_tried = HAL_GetTick() - CELL_RETRY_MS;
}

/*****************************************************************************************************/
/**
 * @brief Read what came, and answer what the module wants to know. It does not wait for long.
 */
void cell_ble_look(void)
{
    uint8_t what;

    (void)atc_process(&cell.priv.atc);

    /* Not for a module that has it on from an earlier run of this program. */
    what               = cell.priv.ble_ready ? cell.priv.ble_asks : 0U;
    cell.priv.ble_asks = 0U;

    if (what != 0U)
    {
        cell_module_ble_answer(what);
    }
}

/*****************************************************************************************************/
/**
 * @brief Take note of a device that was seen, with its name out of what it tells of itself.
 *
 * @param[in] address  Its address, as cell_bt_address() makes it.
 * @param[in] id       What the module needs besides that to connect to it.
 * @param[in] raw      What it tells, in hexadecimal: parts, each with its length, its kind and its bytes.
 */
void cell_ble_seen(const char *address, uint16_t id, const char *raw)
{
    const char *next = &raw[(*raw == '"') ? 1 : 0];
    size_t     left  = strspn(next, CELL_BT_DIGITS) / 2U;
    char       name[CELL_BT_NAME_SIZE];
    size_t     count = 0U;
    size_t     len;
    uint8_t    kind;
    size_t     i;

    while (left > 2U)
    {
        len  = cell_hex(next);
        kind = cell_hex(&next[2]);

        if ((len == 0U) || (len >= left))
        {
            /* The end of it, or nonsense. */
            left = 0U;
        }
        else
        {
            if ((kind == CELL_BLE_NAME_CUT) || (kind == CELL_BLE_NAME_WHOLE))
            {
                for (i = 0U; ((i + 1U) < len) && (i < sizeof(name)); i++)
                {
                    name[i] = (char)cell_hex(&next[4U + (2U * i)]);
                }

                count = i;
            }

            next  = &next[2U * (len + 1U)];
            left -= len + 1U;
        }
    }

    cell_bt_found(address, id, name, count);
}

/*****************************************************************************************************/
/**
 * @brief Take note of a connection.
 *
 * @param[in] address  Whom it is with.
 * @param[in] link     Its number in the module.
 * @param[in] ready    false for one that the module has more to say about first.
 */
void cell_ble_linked(const char *address, uint8_t link, bool ready)
{
    (void)cell_bt_address(cell.data.ble_address, address);

    cell.priv.ble_link = link;
    cell.data.ble      = true;

    if (ready)
    {
        cell_bt_done(CELL_BLE_LINK);
    }
}

/*****************************************************************************************************/
/**
 * @brief Take note that it is over, or that there will be none.
 */
void cell_ble_unlinked(void)
{
    if (cell.data.ble && !cell.priv.ble_client)
    {
        /* A module may have stopped to show itself when somebody connected. */
        cell_ble_asked(CELL_BLE_ASKS_AGAIN, CELL_BLE_NONE, 0U);
    }

    cell.data.ble = false;
    cell_bt_done(CELL_BLE_LINK);
    cell_bt_done(CELL_BLE_DONE);
}

/*****************************************************************************************************/
/**
 * @brief Take note of what the module wants to know. The other end asks for one thing after the other.
 *
 * @param[in] what    One of CELL_BLE_ASKS_VALUE and those below it.
 * @param[in] handle  About which characteristic.
 * @param[in] offset  From which byte on.
 */
void cell_ble_asked(uint8_t what, uint16_t handle, uint16_t offset)
{
    cell.priv.ble_asks   = what;
    cell.priv.ble_handle = handle;
    cell.priv.ble_offset = offset;
}

/*****************************************************************************************************/
/**
 * @brief Get ready for what the other device will say. Before the command, as it may be fast.
 */
void cell_ble_expect(void)
{
    cell.priv.ble_refused = false;
    cell.priv.bt_waits    = CELL_BLE_DONE;
}

/*****************************************************************************************************/
/**
 * @brief Take note of what it says, for the call that waits for it.
 *
 * @param[in] yes  false when it refuses.
 */
void cell_ble_said(bool yes)
{
    cell.priv.ble_refused = !yes;
    cell_bt_done(CELL_BLE_DONE);
}

/*****************************************************************************************************/
/**
 * @brief Take note of a value.
 *
 * @param[in,out] one   Its characteristic, NULL for one that is not in the table.
 * @param[in]     hex   The bytes, two digits for each.
 * @param[in]     tell  true for one that came by itself, which the user is told of.
 */
void cell_ble_came(cell_ble_char_t *one, const char *hex, bool tell)
{
    const char *next = &hex[(*hex == '"') ? 1 : 0];
    size_t     len   = strspn(next, CELL_BT_DIGITS) / 2U;
    uint16_t   used  = cell.priv.ble_len;
    size_t     i;

    if (one != NULL)
    {
        one->cut = (len > CELL_BLE_VALUE);
        one->len = one->cut ? (uint8_t)CELL_BLE_VALUE : (uint8_t)len;
        memset(one->data, 0, sizeof(one->data));

        for (i = 0U; i < one->len; i++)
        {
            one->data[i] = cell_hex(&next[2U * i]);
        }
    }

    if ((one == NULL) || !tell)
    {
        /* Nothing of the user's, or a call waits for it. */
    }
    else if (((size_t)used + one->len + 2U) > CELL_BLE_SIZE)
    {
        cell.priv.ble_lost = true;
    }
    else
    {
        cell.priv.ble_lost            = cell.priv.ble_lost || one->cut;
        cell.priv.ble_data[used]      = (uint8_t)(one - cell.priv.ble_chars);
        cell.priv.ble_data[used + 1U] = one->len;
        cell.priv.ble_len             = (uint16_t)(used + one->len + 2U);
        memcpy(&cell.priv.ble_data[used + 2U], one->data, one->len);
    }
}

/*****************************************************************************************************/
/**
 * @brief Find a characteristic by its UUID.
 *
 * @param[in] uuid  The UUID, in any of the ways to write it.
 * @return The characteristic, NULL when the table has none.
 */
cell_ble_char_t* cell_ble_named(const char *uuid)
{
    cell_ble_char_t *found = NULL;
    char            wanted[CELL_BLE_UUID_SIZE];
    char            other[CELL_BLE_UUID_SIZE];
    bool            good = cell_ble_uuid(wanted, uuid);
    uint8_t         i;

    for (i = 0U; good && (i < cell.priv.ble_count) && (found == NULL); i++)
    {
        (void)cell_ble_uuid(other, cell.priv.ble_chars[i].row->uuid);
        found = (strcmp(wanted, other) == 0) ? &cell.priv.ble_chars[i] : NULL;
    }

    return found;
}

/*****************************************************************************************************/
/**
 * @brief Find a characteristic by its number in the module.
 *
 * @param[in] handle  The number.
 * @return The characteristic, NULL when none has it.
 */
cell_ble_char_t* cell_ble_handled(uint16_t handle)
{
    cell_ble_char_t *found = NULL;
    uint8_t         i;

    for (i = 0U; (i < cell.priv.ble_count) && (found == NULL); i++)
    {
        found = (cell.priv.ble_chars[i].handle == handle) ? &cell.priv.ble_chars[i] : NULL;
    }

    return (handle != CELL_BLE_NONE) ? found : NULL;
}

/*****************************************************************************************************/
/**
 * @brief Read a UUID into its digits: without dashes, in capitals, and as short as it gets.
 *
 * @param[out] out   CELL_BLE_UUID_SIZE bytes: 4 or 32 digits.
 * @param[in]  text  The UUID. It may have a quote or 0x in front of it.
 * @return true when it is one.
 */
bool cell_ble_uuid(char *out, const char *text)
{
    const char *next = &text[(*text == '"') ? 1 : 0];
    size_t     len   = 0U;
    bool       good;

    next = &next[(strncmp(next, "0x", 2U) == 0) ? 2 : 0];

    while ((len < (CELL_BLE_UUID_SIZE - 1U)) && ((*next == '-') || (strspn(next, CELL_BT_DIGITS) > 0U)))
    {
        if (*next != '-')
        {
            out[len] = (*next >= 'a') ? (char)((*next - 'a') + 'A') : *next;
            len++;
        }

        next++;
    }

    /* Nothing else behind it. */
    good     = ((len == 4U) || (len == (CELL_BLE_UUID_SIZE - 1U))) && (strchr("\",", *next) != NULL);
    out[len] = '\0';

    if ((len > 4U) && (strncmp(out, "0000", 4U) == 0) && (strcmp(&out[8], CELL_BLE_BASE) == 0))
    {
        memmove(out, &out[4], 4U);
        out[4] = '\0';
    }

    return good;
}

/*****************************************************************************************************/
/**
 * @brief Send a command that ends with bytes, two digits for each.
 *
 * @param[in] data    The bytes.
 * @param[in] len     How many.
 * @param[in] end     What stands behind them.
 * @param[in] format  The command up to there.
 * @return CELL_ERR_NONE, CELL_ERR_INVALID when it is too long, or another CELL_ERR_ value.
 */
cell_err_t cell_ble_send(const void *data, uint16_t len, const char *end, const char *format, ...)
{
    const uint8_t *bytes = data;
    char          *text  = cell.priv.command;
    size_t        size   = sizeof(cell.priv.command);
    cell_err_t    err    = CELL_ERR_INVALID;
    size_t        length;
    va_list       args;
    uint16_t      i;

    /* Straight into the command. CELL_COMMAND_SIZE was made for the longest value. */
    va_start(args, format);
    length = (size_t)vsnprintf(text, size, format, args);
    va_end(args);

    if ((length + (2U * (size_t)len) + strlen(end)) < size)
    {
        for (i = 0U; i < len; i++)
        {
            length += (size_t)snprintf(&text[length], size - length, "%02X", bytes[i]);
        }

        strcpy(&text[length], end);
        err = cell_run(text, NULL, 0U, "OK", cell.priv.answer, sizeof(cell.priv.answer), CELL_ANSWER_MS);
    }

    return err;
}

#if (CELL_MODULE == CELL_MODULE_SIM7600)
/*****************************************************************************************************/
/**
 * @brief See whether a value can stand in a command as it is: this module takes characters, no bytes.
 *
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return true when it can.
 */
bool cell_ble_is_text(const void *data, uint16_t len)
{
    const uint8_t *bytes = data;
    bool          good   = (len <= CELL_BLE_TEXT);
    uint16_t      i;

    for (i = 0U; good && (i < len); i++)
    {
        good = (bytes[i] >= (uint8_t)' ') && (bytes[i] != (uint8_t)'"');
    }

    return good;
}
#endif

/*****************************************************************************************************/
/**
 * @brief Turn BLE on, in a module without it.
 *
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_on(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Turn it off, in a module without it.
 *
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_off(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Look for devices, in a module that cannot be a client.
 *
 * @param[in] on  true to begin.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_scan(bool on)
{
    (void)on;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Connect to a device, in a module that cannot be a client.
 *
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_connect(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Find the numbers of all characteristics, in a module that cannot be a client.
 *
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_find(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Ask a device to tell a value, in a module that cannot be a client.
 *
 * @param[in] one  The characteristic.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_listen(const cell_ble_char_t *one)
{
    (void)one;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Close the connection, in a module that has no command for that.
 *
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_disconnect(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Tell a value, in a module without BLE.
 *
 * @param[in] one  The characteristic.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_tell(const cell_ble_char_t *one)
{
    (void)one;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Write a characteristic, in a module that cannot be a client.
 *
 * @param[in] one   The characteristic.
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_write(const cell_ble_char_t *one, const void *data, uint16_t len)
{
    (void)one;
    (void)data;
    (void)len;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Read a characteristic, in a module that cannot be a client.
 *
 * @param[in] one  The characteristic.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_ble_read(const cell_ble_char_t *one)
{
    (void)one;

    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Answer what the module wants to know, in one that never asks.
 *
 * @param[in] what  Nothing.
 */
__weak void cell_module_ble_answer(uint8_t what)
{
    (void)what;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See whether BLE can be used now. First thing with the mutex.
 *
 * @return CELL_ERR_NONE, CELL_ERR_OFF when it or the module is off, or another CELL_ERR_ value.
 */
static cell_err_t cell_ble_begin(void)
{
    cell_err_t err = cell_begin(true);

    return ((err == CELL_ERR_NONE) && !cell.priv.ble_ready) ? CELL_ERR_OFF : err;
}

/*****************************************************************************************************/
/**
 * @brief Turn it on with what cell_ble_on() was given.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_ble_start(void)
{
    cell_err_t err;

    /* Before the commands: when the module goes off meanwhile, cell_ble_drop() says to try at once. */
    cell_ble_drop();
    cell.priv.ble_tried = HAL_GetTick();

    err                 = cell_module_ble_on();
    cell.priv.ble_ready = (err == CELL_ERR_NONE);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief See whether a table of services can be used.
 *
 * @param[in] services  The table.
 * @return true when it begins with a service and has 1 to CELL_BLE_COUNT characteristics, each UUID once.
 */
static bool cell_ble_is_table(const cell_ble_row_t *services)
{
    bool    good  = (services[0].uuid != NULL) && (services[0].what == CELL_BLE_SERVICE);
    uint8_t count = 0U;
    char    uuid[CELL_BLE_UUID_SIZE];
    char    other[CELL_BLE_UUID_SIZE];
    size_t  i;
    size_t  j;

    for (i = 0U; good && (services[i].uuid != NULL); i++)
    {
        good = cell_ble_uuid(uuid, services[i].uuid);

        if (services[i].what != CELL_BLE_SERVICE)
        {
            count++;
            good = good && (services[i].what != 0U) && ((services[i].what & ~CELL_BLE_ALL) == 0U);
        }

        /* It is the name of a characteristic in every call, so two cannot have the same. */
        for (j = 0U; good && (j < i); j++)
        {
            (void)cell_ble_uuid(other, services[j].uuid);
            good = (strcmp(uuid, other) != 0);
        }

        good = good && (count <= CELL_BLE_COUNT);
    }

    return good && (count > 0U);
}

/*****************************************************************************************************/
/**
 * @brief Begin anew with a table of services.
 *
 * @param[in] services  The table, NULL for none yet.
 */
static void cell_ble_load(const cell_ble_row_t *services)
{
    const cell_ble_row_t *row = services;

    memset(cell.priv.ble_chars, 0, sizeof(cell.priv.ble_chars));
    cell.priv.ble_rows  = services;
    cell.priv.ble_count = 0U;
    cell.priv.ble_len   = 0U;
    cell.priv.ble_lost  = false;

    for (; (row != NULL) && (row->uuid != NULL); row++)
    {
        if (row->what != CELL_BLE_SERVICE)
        {
            cell.priv.ble_chars[cell.priv.ble_count].row    = row;
            cell.priv.ble_chars[cell.priv.ble_count].handle = CELL_BLE_NONE;
            cell.priv.ble_chars[cell.priv.ble_count].notify = CELL_BLE_NONE;
            cell.priv.ble_count++;
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Connect to cell.priv.bt_target, and get ready to use all of the table.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong. Then there is no connection.
 */
static cell_err_t cell_ble_reach(void)
{
    cell_err_t      err;
    cell_ble_char_t *one;
    uint8_t         i;

    /* A module needs to know more of it than its address, which it has from a search. */
    cell.priv.bt_waits = CELL_BLE_SEEN;
    err                = cell_module_ble_scan(true);

    if (err == CELL_ERR_NONE)
    {
        err = cell_bt_until(CELL_BLE_SCAN_MS);
        (void)cell_module_ble_scan(false);
    }

    if (err == CELL_ERR_NONE)
    {
        cell.priv.bt_waits = CELL_BLE_LINK;
        err                = cell_module_ble_connect();
        err                = (err == CELL_ERR_NONE) ? cell_bt_until(CELL_BLE_LINK_MS) : err;

        if (cell.data.ble && (err == CELL_ERR_TIMEOUT))
        {
            /* The module only had more to say. */
            err = CELL_ERR_NONE;
        }

        err = ((err == CELL_ERR_NONE) && !cell.data.ble) ? CELL_ERR_REFUSED : err;
        err = (err == CELL_ERR_NONE) ? cell_module_ble_find() : err;

        for (i = 0U; (i < cell.priv.ble_count) && (err == CELL_ERR_NONE); i++)
        {
            one = &cell.priv.ble_chars[i];

            if (one->handle == CELL_BLE_NONE)
            {
                err = CELL_ERR_REFUSED;
            }
            else if ((one->row->what & (CELL_BLE_NOTIFY | CELL_BLE_INDICATE)) == 0U)
            {
                /* It has nothing to tell. */
            }
            else if (one->notify == CELL_BLE_NONE)
            {
                err = CELL_ERR_REFUSED;
            }
            else
            {
                cell_ble_expect();
                err = cell_ble_reply(cell_module_ble_listen(one));
            }
        }

        if (err != CELL_ERR_NONE)
        {
            (void)cell_module_ble_disconnect();
            cell_ble_unlinked();
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Wait for what the other device says to a command.
 *
 * @param[in] before  How the command went.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when it says no, CELL_ERR_CLOSED when it has gone, or another
 *         CELL_ERR_ value.
 */
static cell_err_t cell_ble_reply(cell_err_t before)
{
    cell_err_t err = (before == CELL_ERR_NONE) ? cell_bt_until(CELL_ANSWER_MS) : before;

    if (cell.data.on && !cell.data.ble)
    {
        err = CELL_ERR_CLOSED;
    }
    else if ((err == CELL_ERR_ERROR) || ((err == CELL_ERR_NONE) && cell.priv.ble_refused))
    {
        err = CELL_ERR_REFUSED;
    }
    else
    {
        /* As it is. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Take the oldest value that came off the list.
 *
 * @param[out] message  Where it came to.
 * @param[out] data     Its bytes, and a '\0' behind them.
 * @return true when there was one.
 */
static bool cell_ble_next(cell_ble_message_t *message, uint8_t *data)
{
    uint8_t *list = cell.priv.ble_data;
    bool    there = (cell.priv.ble_len > 0U);

    if (there)
    {
        message->uuid = cell.priv.ble_chars[list[0]].row->uuid;
        message->len  = list[1];
        message->lost = cell.priv.ble_lost;
        memcpy(data, &list[2], message->len);
        data[message->len] = '\0';

        cell.priv.ble_lost = false;
        cell.priv.ble_len  = (uint16_t)(cell.priv.ble_len - message->len - 2U);
        memmove(list, &list[message->len + 2U], cell.priv.ble_len);
    }

    return there;
}

#endif /* CELL_USE_BLE */
