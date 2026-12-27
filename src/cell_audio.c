/**
 * @file        cell_audio.c
 * @brief       Voice in files: a call recorded, a message played.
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

#if (CELL_USE_AUDIO != 0)

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_audio_begin(const char *name);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Record the microphone or the call into a file in the module's memory, until cell_audio_stop().
 *
 * @param[in] name  The file. What it may be called differs between the modules, and is in the README.
 * @param[in] call  true for the other end of a call, false for the microphone.
 * @return CELL_ERR_NONE, CELL_ERR_BUSY while it records or plays, or another CELL_ERR_ value.
 */
cell_err_t cell_audio_record(const char *name, bool call)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(name != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_audio_begin(name);

        if (err == CELL_ERR_NONE)
        {
            err                 = cell_module_record(name, call);
            cell.priv.recording = (err == CELL_ERR_NONE);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Play a file of the module's memory, to the speaker or into the call. CELL_EVENT_PLAYED tells
 *        when it has ended.
 *
 * @param[in] name  The file, one that was recorded or came with cell_file_write().
 * @param[in] call  true for the other end of a call, false for the speaker.
 * @return CELL_ERR_NONE when it plays, CELL_ERR_BUSY while it records or plays, or another CELL_ERR_
 *         value.
 */
cell_err_t cell_audio_play(const char *name, bool call)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(name != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_audio_begin(name);

        if (err == CELL_ERR_NONE)
        {
            /* Before the command, as a short one may end with it. */
            cell.priv.playing = true;
            err               = cell_module_play(name, call);
            cell.priv.playing = cell.priv.playing && (err == CELL_ERR_NONE);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Stop to record or to play. Without any of them it does nothing.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_audio_stop(void)
{
    cell_err_t err = CELL_ERR_MUTEX;
    bool       recording;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err       = cell_begin(true);
        recording = cell.priv.recording;

        if ((err == CELL_ERR_NONE) && (recording || cell.priv.playing))
        {
            cell.priv.recording = false;
            cell.priv.playing   = false;
            err                 = cell_module_stop(recording);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Event: the file has been played.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line.
 */
void cell_on_played(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    /* One that was stopped says so too, and the user knows. */
    cell.priv.played  = cell.priv.played || cell.priv.playing;
    cell.priv.playing = false;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See whether something can be recorded or played now.
 *
 * @param[in] name  The file.
 * @return CELL_ERR_NONE, or why not.
 */
static cell_err_t cell_audio_begin(const char *name)
{
    cell_err_t err = cell_begin(true);

    if ((err == CELL_ERR_NONE) && !cell_is_name(name))
    {
        err = CELL_ERR_INVALID;
    }
    else if ((err == CELL_ERR_NONE) && (cell.priv.recording || cell.priv.playing))
    {
        err = CELL_ERR_BUSY;
    }
    else
    {
        /* As it is. */
    }

    return err;
}

#endif /* CELL_USE_AUDIO */
