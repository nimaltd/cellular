/**
 * @file        cell_bt_file.c
 * @brief       Bluetooth and files: send one to a phone, and take those that come.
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

#if (CELL_USE_BT_FILE != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* A file, until the other end has it. Somebody has to say yes there first. */
#define CELL_BT_FILE_MS         120000U

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Send a file of the module's memory to a device, and pair with it before that if need be. It can
 *        take up to two minutes, as somebody has to accept the file there.
 *
 * @param[in] address  The device, as cell_bt_scan() gives it: "00:1A:7D:DA:71:11".
 * @param[in] pin      Its PIN, 4 to 16 digits. NULL for one without.
 * @param[in] name     The file, as cell_file_write() has it.
 * @return CELL_ERR_NONE when it is there, CELL_ERR_REFUSED when the device did not take it, CELL_ERR_ERROR
 *         when there is no such file, CELL_ERR_BUSY while another one comes in, CELL_ERR_UNSUPPORTED for a
 *         module that cannot do it, or another CELL_ERR_ value.
 */
cell_err_t cell_bt_file_send(const char *address, const char *pin, const char *name)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(address != NULL);
    assert_param(name != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_begin();
        err = (err == CELL_ERR_NONE) ? cell_bt_aim(address, pin) : err;

        if ((err == CELL_ERR_NONE) && !cell_is_name(name))
        {
            err = CELL_ERR_INVALID;
        }

        if ((err == CELL_ERR_NONE) && cell.priv.bt_file_comes)
        {
            /* The module says of both that they are done, and not which one. */
            err = CELL_ERR_BUSY;
        }

        if (err == CELL_ERR_NONE)
        {
            cell.priv.bt_file_sent = false;

            err = cell_module_bt_file(name);
            err = (err == CELL_ERR_NONE) ? cell_bt_until(CELL_BT_FILE_MS) : err;

            if ((err == CELL_ERR_NONE) && !cell.priv.bt_file_sent)
            {
                err = CELL_ERR_REFUSED;
            }

            /* One that comes is refused meanwhile, and not for longer. */
            cell.priv.bt_waits = 0U;
        }

        cell.priv.bt_key[0] = '\0';
        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief A file came. Does nothing until you write your own.
 *
 * Comes from cell_process(), and may call every function of the library.
 *
 * @param[in] name  Its name for cell_file_read(), cell_file_size() and cell_file_delete(). Good until you
 *                  return.
 */
__weak void cell_bt_file_cb(const char *name)
{
    (void)name;
}

/*****************************************************************************************************/
/**
 * @brief Tell the user of a file that came.
 */
void cell_bt_file_tell(void)
{
    char name[CELL_BT_FILE_SIZE];

    if (cell.priv.bt_file_here)
    {
        /* A copy, as the next one may be on its way before the callback returns. */
        strcpy(name, cell.priv.bt_file);
        cell.priv.bt_file_here = false;
        cell_bt_file_cb(name);
    }
}

/*****************************************************************************************************/
/**
 * @brief Take note that nothing comes any more.
 */
void cell_bt_file_drop(void)
{
    cell.priv.bt_file_comes = false;
}

/*****************************************************************************************************/
/**
 * @brief The default for a module that sends no files.
 *
 * @param[in] name  The file.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_bt_file(const char *name)
{
    (void)name;

    return CELL_ERR_UNSUPPORTED;
}

#endif /* CELL_USE_BT_FILE */
