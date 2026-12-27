/**
 * @file        cell_bt_common.c
 * @brief       What both kinds of Bluetooth share: waiting, addresses, and the devices nearby.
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

#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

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

        /* Both, as one may ask while a call of the other waits. */
#if (CELL_USE_BT != 0)
        cell_bt_look();
#endif
#if (CELL_USE_BLE != 0)
        cell_ble_look();
#endif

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
 * @brief Take note of a device that was found, for the list of the user and for a call that looks for it.
 *
 * @param[in] address  Its address, as cell_bt_address() makes it.
 * @param[in] id       Its number in the module.
 * @param[in] name     Its name.
 * @param[in] len      The length of that, 0 when it is not known.
 */
void cell_bt_found(const char *address, uint16_t id, const char *name, size_t len)
{
    size_t           count = len;
    uint8_t          i     = 0U;
    cell_bt_device_t *device;

    if (strcmp(address, cell.priv.bt_target) == 0)
    {
        cell.priv.bt_id = id;
        cell_bt_done(CELL_BLE_SEEN);
    }

    /* Some are found more than once. */
    while ((i < cell.priv.bt_count) && (strcmp(address, cell.priv.bt_list[i].address) != 0))
    {
        i++;
    }

    /* A name that is known already stays when it is found without one. */
    if ((i < cell.priv.bt_size) && ((len > 0U) || (i == cell.priv.bt_count)))
    {
        device = &cell.priv.bt_list[i];
        strcpy(device->address, address);

        if (count >= sizeof(device->name))
        {
            /* Not in the middle of a character. */
            count = sizeof(device->name) - 1U;

            while ((count > 0U) && (((uint8_t)name[count] & 0xC0U) == 0x80U))
            {
                count--;
            }
        }

        memcpy(device->name, name, count);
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

#endif /* CELL_USE_BT, CELL_USE_BLE */
