/**
 * @file        cell_bt_music.c
 * @brief       Bluetooth and music: be the speaker of a phone, and its buttons.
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

#if (CELL_USE_BT_MUSIC != 0)

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Connect to a phone, to be its speaker: what it plays is heard here. A phone can also do so by
 *        itself, once cell_bt_on() was called.
 *
 * @param[in] address  Its address, as cell_bt_scan() gives it: "00:1A:7D:DA:71:11".
 * @param[in] pin      Its PIN, 4 to 16 digits. NULL for one without.
 * @return As cell_bt_connect(), and CELL_ERR_UNSUPPORTED for a module that cannot do it, or has to wait
 *         until the phone connects.
 */
cell_err_t cell_bt_music_connect(const char *address, const char *pin)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(address != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_join(CELL_BT_MUSIC, &cell.data.bt_music, address, pin);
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
cell_err_t cell_bt_music_disconnect(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_leave(CELL_BT_MUSIC, &cell.data.bt_music);

        if (err == CELL_ERR_NONE)
        {
            cell_bt_music_unlinked();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Let the phone play, stop or go on to another song. Whether it plays is in cell.data.bt_playing.
 *
 * @param[in] what  What it shall do.
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when no phone is connected, CELL_ERR_INVALID for no
 *         CELL_BT_MUSIC_ value, CELL_ERR_UNSUPPORTED for one this module cannot ask for, or another
 *         CELL_ERR_ value.
 */
cell_err_t cell_bt_music_control(cell_bt_music_t what)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_bt_begin();

        if ((err == CELL_ERR_NONE) && !cell.data.bt_music)
        {
            err = CELL_ERR_CLOSED;
        }

        if ((err == CELL_ERR_NONE) && ((uint32_t)what > (uint32_t)CELL_BT_MUSIC_QUIETER))
        {
            err = CELL_ERR_INVALID;
        }

        err = (err == CELL_ERR_NONE) ? cell_module_bt_music(what) : err;

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Take note of a phone with music. The buttons for it may come later, so whoever waits goes on.
 *
 * @param[in] address  Which one.
 */
void cell_bt_music_linked(const char *address)
{
    (void)cell_bt_address(cell.data.bt_music_address, address);

    cell.data.bt_music = true;
}

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more.
 */
void cell_bt_music_unlinked(void)
{
    cell.data.bt_music   = false;
    cell.data.bt_playing = false;
    cell_bt_done(CELL_BT_MUSIC);
}

/*****************************************************************************************************/
/**
 * @brief The default for a module without music. No phone is ever connected for it then.
 *
 * @param[in] what  What the phone shall do.
 * @return CELL_ERR_UNSUPPORTED.
 */
__weak cell_err_t cell_module_bt_music(cell_bt_music_t what)
{
    (void)what;

    return CELL_ERR_UNSUPPORTED;
}

#endif /* CELL_USE_BT_MUSIC */
