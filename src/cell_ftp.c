/**
 * @file        cell_ftp.c
 * @brief       FTP, over the connections of cell_tcp.c. So it is the same on every module.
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

#if (CELL_USE_FTP != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The first digit of what a server says: it begins, it is done, or it wants more. */
#define CELL_FTP_BEGINS         1U
#define CELL_FTP_DONE           2U
#define CELL_FTP_MORE           3U

/* Room for the part of a line that matters here. */
#define CELL_FTP_LINE_SIZE      80U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_ftp_ask(uint32_t wanted, const char *command, const char *text, char *line);
static cell_err_t cell_ftp_answer(uint32_t wanted, char *line);
static cell_err_t cell_ftp_move(const char *command, const char *path);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Connect to an FTP server. One at a time. The user and the password go there as plain text, as
 *        FTP does it.
 *
 * @param[in] host      The server's name or address.
 * @param[in] port      Its port, 21 as a rule.
 * @param[in] user      The user, "anonymous" for a public one.
 * @param[in] password  The password.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server does not take them, with its reason in
 *         cell.data.error, or another CELL_ERR_ value.
 */
cell_err_t cell_ftp_open(const char *host, uint16_t port, const char *user, const char *password)
{
    cell_err_t err = CELL_ERR_BUSY;
    char       line[CELL_FTP_LINE_SIZE];
    uint8_t    id = 0U;

    assert_param(host != NULL);
    assert_param(user != NULL);
    assert_param(password != NULL);

    if (cell_claim(&cell.priv.ftp_open))
    {
        err = CELL_ERR_INVALID;

        if (strlen(host) < sizeof(cell.priv.ftp_host))
        {
            err = cell_tcp_open(&id, host, port, false);
        }

        if (err == CELL_ERR_NONE)
        {
            /* Files come and go on a connection of their own, to the same server. */
            strcpy(cell.priv.ftp_host, host);
            cell_stream_begin(&cell.priv.ftp, id);

            err = cell_ftp_answer(CELL_FTP_DONE, line);

            if (err == CELL_ERR_NONE)
            {
                err = cell_ftp_ask(CELL_FTP_MORE, "USER ", user, line);

                if (err == CELL_ERR_NONE)
                {
                    err = cell_ftp_ask(CELL_FTP_DONE, "PASS ", password, line);
                }
                else if (line[0] == '2')
                {
                    /* In already, without a password. */
                    err = CELL_ERR_NONE;
                }
                else
                {
                    /* As it is. */
                }
            }

            if (err == CELL_ERR_NONE)
            {
                /* Every byte as it is. */
                err = cell_ftp_ask(CELL_FTP_DONE, "TYPE ", "I", line);
            }

            if (err != CELL_ERR_NONE)
            {
                (void)cell_tcp_close(id);
            }
        }

        if (err != CELL_ERR_NONE)
        {
            cell.priv.ftp_open = false;
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send a command of FTP: DELE, MKD, RMD or CWD, and its path.
 *
 * @param[in] command  The command.
 * @param[in] path     The file or the folder.
 * @return CELL_ERR_NONE when it is done, CELL_ERR_REFUSED when the server says no, with its reason in
 *         cell.data.error, or another CELL_ERR_ value.
 */
cell_err_t cell_ftp_command(const char *command, const char *path)
{
    char line[CELL_FTP_LINE_SIZE];

    assert_param(command != NULL);
    assert_param(path != NULL);

    (void)snprintf(line, sizeof(line), "%.8s ", command);

    return cell_ftp_ask(CELL_FTP_DONE, line, path, line);
}

/*****************************************************************************************************/
/**
 * @brief Get the size of a file.
 *
 * @param[in]  path  The file.
 * @param[out] size  Its size in bytes.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_ftp_size(const char *path, uint32_t *size)
{
    char       line[CELL_FTP_LINE_SIZE];
    const char *value = &line[3];
    cell_err_t err;

    assert_param(path != NULL);
    assert_param(size != NULL);

    err = cell_ftp_ask(CELL_FTP_DONE, "SIZE ", path, line);

    /* 213 1234 */
    *size = (err == CELL_ERR_NONE) ? cell_number(&value, 10U) : 0U;

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Begin to get a file. Read it with cell_ftp_read(), and end it with cell_ftp_end().
 *
 * @param[in] path  The file.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server says no, with its reason in cell.data.error,
 *         or another CELL_ERR_ value.
 */
cell_err_t cell_ftp_get(const char *path)
{
    assert_param(path != NULL);

    return cell_ftp_move("RETR ", path);
}

/*****************************************************************************************************/
/**
 * @brief Get the next piece of it.
 *
 * @param[out] data  Where it goes.
 * @param[in]  size  The room there.
 * @param[out] len   How many bytes came. 0 with CELL_ERR_NONE is the end of the file.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_ftp_read(void *data, uint16_t size, uint16_t *len)
{
    cell_err_t err = CELL_ERR_INVALID;

    assert_param(data != NULL);
    assert_param(len != NULL);

    *len = 0U;

    if (cell.priv.ftp_moving)
    {
        err = cell_tcp_receive(cell.priv.ftp_data, data, size, len, CELL_REPLY_MS);

        /* That is how the server ends a file. Whether it was all is said by cell_ftp_end(). */
        err = (err == CELL_ERR_CLOSED) ? CELL_ERR_NONE : err;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Begin to send a file, a new one or more of one that is there. Write it with cell_ftp_write(),
 *        and end it with cell_ftp_end().
 *
 * @param[in] path    The file.
 * @param[in] append  true to add to it, false to begin anew.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server says no, with its reason in cell.data.error,
 *         or another CELL_ERR_ value.
 */
cell_err_t cell_ftp_put(const char *path, bool append)
{
    assert_param(path != NULL);

    return cell_ftp_move(append ? "APPE " : "STOR ", path);
}

/*****************************************************************************************************/
/**
 * @brief Send the next piece of it.
 *
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_ftp_write(const void *data, size_t len)
{
    assert_param(data != NULL);

    return cell.priv.ftp_moving ? cell_tcp_send(cell.priv.ftp_data, data, len) : CELL_ERR_INVALID;
}

/*****************************************************************************************************/
/**
 * @brief End the file, and learn whether the server has it.
 *
 * @return CELL_ERR_NONE when all of it came or went, CELL_ERR_REFUSED when not, with the server's reason
 *         in cell.data.error, or another CELL_ERR_ value.
 */
cell_err_t cell_ftp_end(void)
{
    char       line[CELL_FTP_LINE_SIZE];
    cell_err_t err = CELL_ERR_INVALID;

    if (cell.priv.ftp_moving)
    {
        /* The end of the connection is the end of the file. */
        (void)cell_tcp_close(cell.priv.ftp_data);
        cell.priv.ftp_moving = false;
        err                  = cell_ftp_answer(CELL_FTP_DONE, line);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Leave the server.
 *
 * @return CELL_ERR_NONE, or CELL_ERR_INVALID when there is none.
 */
cell_err_t cell_ftp_close(void)
{
    char       line[CELL_FTP_LINE_SIZE];
    cell_err_t err = CELL_ERR_INVALID;

    if (cell.priv.ftp_open)
    {
        if (cell.priv.ftp_moving)
        {
            (void)cell_ftp_end();
        }

        (void)cell_ftp_ask(CELL_FTP_DONE, "QUIT", "", line);
        err                = cell_tcp_close(cell.priv.ftp.id);
        cell.priv.ftp_open = false;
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
 * @brief Send a command, and read what the server says to it.
 *
 * @param[in]  wanted   The first digit of a good answer.
 * @param[in]  command  The command, with a space at its end if a text follows.
 * @param[in]  text     That text.
 * @param[out] line     The last line of the answer. CELL_FTP_LINE_SIZE characters, and may be command.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED for another answer, or another CELL_ERR_ value.
 */
static cell_err_t cell_ftp_ask(uint32_t wanted, const char *command, const char *text, char *line)
{
    cell_stream_t *stream = &cell.priv.ftp;
    cell_err_t    err     = CELL_ERR_INVALID;

    /* While a file is on its way the server hears nothing. A line end in the text would begin another
       command. */
    if (cell.priv.ftp_open && !cell.priv.ftp_moving && (text[strcspn(text, "\r\n")] == '\0'))
    {
        cell_stream_begin(stream, stream->id);
        cell_stream_print(stream, command);
        cell_stream_print(stream, text);
        cell_stream_print(stream, "\r\n");
        err = cell_stream_flush(stream);
    }

    /* The command is out, so its room can be the same. */
    line[0] = '\0';

    return (err == CELL_ERR_NONE) ? cell_ftp_answer(wanted, line) : err;
}

/*****************************************************************************************************/
/**
 * @brief Read what the server says.
 *
 * @param[in]  wanted  The first digit of a good answer.
 * @param[out] line    Its last line. CELL_FTP_LINE_SIZE characters.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED for another answer, or another CELL_ERR_ value.
 */
static cell_err_t cell_ftp_answer(uint32_t wanted, char *line)
{
    const char *code = line;
    cell_err_t err;

    do
    {
        /* 220-Welcome has more lines to come. 220 Ready is the last one. */
        err = cell_stream_line(&cell.priv.ftp, line, CELL_FTP_LINE_SIZE);
    }
    while ((err == CELL_ERR_NONE) &&
           ((strspn(line, "0123456789") != 3U) || ((line[3] != ' ') && (line[3] != '\0'))));

    if ((err == CELL_ERR_NONE) && ((uint32_t)(line[0] - '0') != wanted))
    {
        cell.data.error = (uint16_t)cell_number(&code, 10U);
        err             = CELL_ERR_REFUSED;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Open the connection of a file, and say which file it is for.
 *
 * @param[in] command  What is to happen, with a space at its end.
 * @param[in] path     The file.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_ftp_move(const char *command, const char *path)
{
    char          line[CELL_FTP_LINE_SIZE];
    cell_err_t    err  = cell_ftp_ask(CELL_FTP_DONE, "PASV", "", line);
    const char    *next = strchr(line, '(');
    uint32_t      port  = 0U;
    uint32_t      i;

    if (err == CELL_ERR_NONE)
    {
        /* 227 Entering Passive Mode (192,168,1,2,19,137) has the address, then the port in two halves.
           The address is that of the server, and wrong behind a router, so it is left alone. */
        for (i = 0U; (i < 6U) && (next != NULL); i++)
        {
            next++;
            port = ((port << 8) | cell_number(&next, 10U)) & 0xFFFFU;
            next = strchr(next, ',');
        }

        err = ((i == 6U) && (port != 0U)) ? CELL_ERR_NONE : CELL_ERR_REFUSED;
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_tcp_open(&cell.priv.ftp_data, cell.priv.ftp_host, (uint16_t)port, false);
    }

    if (err == CELL_ERR_NONE)
    {
        err                  = cell_ftp_ask(CELL_FTP_BEGINS, command, path, line);
        cell.priv.ftp_moving = (err == CELL_ERR_NONE);

        if (err != CELL_ERR_NONE)
        {
            (void)cell_tcp_close(cell.priv.ftp_data);
        }
    }

    return err;
}

#endif /* CELL_USE_FTP */
