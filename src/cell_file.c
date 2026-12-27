/**
 * @file        cell_file.c
 * @brief       Files in the module's own memory.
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

#if (CELL_USE_FILE != 0)

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_file_begin(const char *name);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Write a file in the module's memory, in place of one with that name.
 *
 * @param[in] name  Its name: letters, digits, dots, dashes and underscores, 40 at most, and no folder.
 * @param[in] data  The bytes.
 * @param[in] len   How many, 1 to 10240.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_file_write(const char *name, const void *data, uint16_t len)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(name != NULL);
    assert_param(data != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_file_begin(name);

        if ((err == CELL_ERR_NONE) && ((len == 0U) || (len > CELL_FILE_MAX)))
        {
            err = CELL_ERR_INVALID;
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_file_write(name, data, len);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read some of a file in the module's memory.
 *
 * @param[in]  name    Its name.
 * @param[in]  offset  The first byte to read, 0 for the beginning.
 * @param[out] data    Where the bytes go.
 * @param[in]  size    The room there.
 * @param[out] len     How many came. 0 behind the end of the file.
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is no such file, or another CELL_ERR_ value.
 */
cell_err_t cell_file_read(const char *name, uint32_t offset, void *data, uint16_t size, uint16_t *len)
{
    cell_err_t err   = CELL_ERR_MUTEX;
    uint32_t   total = 0U;

    assert_param(name != NULL);
    assert_param(data != NULL);
    assert_param(len != NULL);

    *len = 0U;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_file_begin(name);

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_file_size(name, &total);
        }

        if ((err == CELL_ERR_NONE) && (offset < total) && (size > 0U))
        {
            /* Never more than there is, as every module does another thing then. */
            cell_sink(data, size);
            err = cell_module_file_read(name, offset,
                                        ((total - offset) < size) ? (uint16_t)(total - offset) : size);

            *len                = (err == CELL_ERR_NONE) ? cell.priv.sink_len : 0U;
            cell.priv.sink_size = 0U;
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get the size of a file in the module's memory.
 *
 * @param[in]  name  Its name.
 * @param[out] size  Its size in bytes.
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is no such file, or another CELL_ERR_ value.
 */
cell_err_t cell_file_size(const char *name, uint32_t *size)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(name != NULL);
    assert_param(size != NULL);

    *size = 0U;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_file_begin(name);

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_file_size(name, size);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Delete a file in the module's memory.
 *
 * @param[in] name  Its name.
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is no such file, or another CELL_ERR_ value.
 */
cell_err_t cell_file_delete(const char *name)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(name != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_file_begin(name);

        if (err == CELL_ERR_NONE)
        {
            err = cell_module_file_delete(name);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See whether a file can be used now.
 *
 * @param[in] name  Its name.
 * @return CELL_ERR_NONE, or why not.
 */
static cell_err_t cell_file_begin(const char *name)
{
    cell_err_t err = cell_begin(true);

    return ((err == CELL_ERR_NONE) && !cell_is_name(name)) ? CELL_ERR_INVALID : err;
}

#endif /* CELL_USE_FILE */
