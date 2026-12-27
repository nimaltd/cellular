/**
 * @file        cell_tcp.c
 * @brief       Connections over TCP, plain or with TLS, and packets over UDP.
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

#if (CELL_USE_TCP != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The module says when bytes have come. It is asked all the same now and then, as such a line can get
   lost, and some modules say it once only. */
#define CELL_TCP_LOOK_MS        500U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_tcp_start(uint8_t *id, const char *host, uint16_t port, bool tls, bool udp);
static cell_err_t cell_tcp_free(uint8_t *id);
static bool       cell_tcp_number(uint8_t id);
static cell_err_t cell_tcp_check(uint8_t id);
static cell_err_t cell_tcp_put(uint8_t id, const cell_peer_t *to, const void *data, size_t len);
static cell_err_t cell_tcp_get(uint8_t id, cell_peer_t *from, void *data, uint16_t size, uint16_t *len,
                               uint32_t timeout_ms);
static cell_err_t cell_tcp_take(uint8_t id, void *data, uint16_t size);
static void       cell_tcp_leave(uint8_t id);
static cell_err_t cell_tcp_next(uint8_t *id, cell_peer_t *from);
static cell_err_t cell_tcp_stop(void);
static void       cell_tcp_peer(cell_peer_t *peer, const cell_caller_t *caller);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Connect to a server.
 *
 * @param[out] id    The connection, for the other calls. Give it back with cell_tcp_close().
 * @param[in]  host  The server's name or address.
 * @param[in]  port  Its port.
 * @param[in]  tls   true for an encrypted one.
 * @return CELL_ERR_NONE, CELL_ERR_NETWORK when not on the internet, CELL_ERR_BUSY when all
 *         CELL_TCP_COUNT are in use, or another CELL_ERR_ value.
 */
cell_err_t cell_tcp_open(uint8_t *id, const char *host, uint16_t port, bool tls)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(id != NULL);
    assert_param(host != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_tcp_start(id, host, port, tls, false);
        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send bytes. They are with the module or the network by the time it returns, and maybe not yet
 *        with the server.
 *
 * @param[in] id    The connection.
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when the connection is over, or another CELL_ERR_ value.
 */
cell_err_t cell_tcp_send(uint8_t id, const void *data, size_t len)
{
    return cell_tcp_put(id, NULL, data, len);
}

/*****************************************************************************************************/
/**
 * @brief Get the bytes there are, or wait for some.
 *
 * @param[in]  id          The connection.
 * @param[out] data        Where they go.
 * @param[in]  size        The room there.
 * @param[out] len         How many came: 1 to size with CELL_ERR_NONE, and 0 otherwise.
 * @param[in]  timeout_ms  How long to wait for the first one, 0 for not at all.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when none came, CELL_ERR_CLOSED when none will come any more,
 *         or another CELL_ERR_ value.
 */
cell_err_t cell_tcp_receive(uint8_t id, void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms)
{
    return cell_tcp_get(id, NULL, data, size, len, timeout_ms);
}

/*****************************************************************************************************/
/**
 * @brief Close a connection. Also one that the other end has closed, as it is yours until then.
 *
 * @param[in] id  The connection.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_tcp_close(uint8_t id)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_tcp_check(id);

        if (err == CELL_ERR_NONE)
        {
            cell_tcp_leave(id);
            cell.priv.tcp[id].open = false;
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Be a server: let clients connect to a port. When the internet was gone they can come again by
 *        themselves, until this is called with 0.
 *
 * @param[in] port  The port, 0 to stop. Close the clients you have before that.
 * @return CELL_ERR_NONE, CELL_ERR_NETWORK when not on the internet, CELL_ERR_BUSY when it listens
 *         already, or another CELL_ERR_ value.
 */
cell_err_t cell_tcp_listen(uint16_t port)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(port != 0U);

        if (err != CELL_ERR_NONE)
        {
            /* As it is. */
        }
        else if (port == 0U)
        {
            err = cell_tcp_stop();
        }
        else if (cell.priv.listen != 0U)
        {
            /* One port at a time, as a SIM800 has no more. */
            err = CELL_ERR_BUSY;
        }
        else
        {
            cell.priv.listen = port;
            err              = cell_tcp_serve();
            cell.priv.listen = (err == CELL_ERR_NONE) ? port : 0U;
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Take the next client, or wait for one. Not before cell_tcp_listen().
 *
 * @param[out] id          The connection, as if you had opened it. Give it back with cell_tcp_close().
 * @param[out] from        Who it is. NULL when you do not need that.
 * @param[in]  timeout_ms  How long to wait, 0 for not at all.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when nobody came, CELL_ERR_BUSY when somebody waits and all
 *         CELL_TCP_COUNT are in use, CELL_ERR_NETWORK while the internet is gone, or another CELL_ERR_
 *         value.
 */
cell_err_t cell_tcp_accept(uint8_t *id, cell_peer_t *from, uint32_t timeout_ms)
{
    uint32_t   start = HAL_GetTick();
    cell_err_t err;

    assert_param(id != NULL);

    do
    {
        err = CELL_ERR_MUTEX;

        if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
        {
            err = cell_begin(true);

            if (err == CELL_ERR_NONE)
            {
                err = (cell.priv.listen != 0U) ? cell_tcp_serve() : CELL_ERR_INVALID;
            }

            if (err == CELL_ERR_NONE)
            {
                err = cell_tcp_next(id, from);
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
 * @brief Say who has to have signed the certificate of a server, for TLS from here on. Without it a
 *        connection is encrypted, but nobody checks with whom.
 *
 * @param[in] certificate  That of the authority, as text (PEM). It is written into the module's memory.
 *                         NULL to check nothing any more.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_tls_trust(const char *certificate)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(certificate != NULL);

        if ((err == CELL_ERR_NONE) && (certificate == NULL))
        {
            cell.priv.tls_check = false;
        }
        else if ((err == CELL_ERR_NONE) && (certificate[0] != '\0') &&
                 (strlen(certificate) <= CELL_FILE_MAX))
        {
            /* From now on, also when it fails: better no connection than one nobody checked. */
            cell.priv.tls_check = true;
            err                 = cell_module_trust(certificate, (uint16_t)strlen(certificate));
        }
        else
        {
            err = (err == CELL_ERR_NONE) ? CELL_ERR_INVALID : err;
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

#if (CELL_USE_UDP != 0)
/*****************************************************************************************************/
/**
 * @brief Get ready to exchange packets with a server. It is not asked whether it is there.
 *
 * @param[out] id    The connection, for the other calls. Give it back with cell_udp_close().
 * @param[in]  host  The server's name or address.
 * @param[in]  port  Its port.
 * @return CELL_ERR_NONE, CELL_ERR_NETWORK when not on the internet, CELL_ERR_BUSY when all
 *         CELL_TCP_COUNT are in use, or another CELL_ERR_ value.
 */
cell_err_t cell_udp_open(uint8_t *id, const char *host, uint16_t port)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(id != NULL);
    assert_param(host != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_tcp_start(id, host, port, false, true);
        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send one packet. It is on its way by the time it returns, and nobody says whether it arrives.
 *
 * @param[in] id    The connection.
 * @param[in] data  The bytes.
 * @param[in] len   How many, 1 to 1460.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_udp_send(uint8_t id, const void *data, uint16_t len)
{
    /* What fits into one command goes out as one packet. */
    return ((len > 0U) && (len <= CELL_TCP_PIECE)) ? cell_tcp_send(id, data, len) : CELL_ERR_INVALID;
}

/*****************************************************************************************************/
/**
 * @brief Get a packet, or wait for one.
 *
 * @param[in]  id          The connection.
 * @param[out] data        Where it goes.
 * @param[in]  size        The room there. Make it that of the longest packet.
 * @param[out] len         How many bytes came: 1 to size with CELL_ERR_NONE, and 0 otherwise.
 * @param[in]  timeout_ms  How long to wait, 0 for not at all.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when none came, or another CELL_ERR_ value.
 */
cell_err_t cell_udp_receive(uint8_t id, void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms)
{
    return cell_tcp_receive(id, data, size, len, timeout_ms);
}

/*****************************************************************************************************/
/**
 * @brief Be done with it.
 *
 * @param[in] id  The connection.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_udp_close(uint8_t id)
{
    return cell_tcp_close(id);
}

/*****************************************************************************************************/
/**
 * @brief Get ready for packets from anybody, at a port of yours.
 *
 * @param[out] id    The connection, for the other calls. Give it back with cell_udp_close().
 * @param[in]  port  The port.
 * @return CELL_ERR_NONE, CELL_ERR_NETWORK when not on the internet, CELL_ERR_BUSY when all
 *         CELL_TCP_COUNT are in use, or another CELL_ERR_ value.
 */
cell_err_t cell_udp_listen(uint8_t *id, uint16_t port)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(id != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_tcp_start(id, NULL, port, false, true);
        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send one packet to somebody, such as the one whose packet you got.
 *
 * @param[in] id    The connection, from cell_udp_listen().
 * @param[in] to    Who gets it. An address and not a name.
 * @param[in] data  The bytes.
 * @param[in] len   How many, 1 to 1460.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_udp_send_to(uint8_t id, const cell_peer_t *to, const void *data, uint16_t len)
{
    bool good;

    assert_param(to != NULL);

    good = (to->port != 0U) && (to->address[0] != '\0') &&
           (to->address[strspn(to->address, "0123456789.")] == '\0') && (len > 0U) &&
           (len <= CELL_TCP_PIECE);

    return good ? cell_tcp_put(id, to, data, len) : CELL_ERR_INVALID;
}

/*****************************************************************************************************/
/**
 * @brief Get a packet, or wait for one, and see who sent it.
 *
 * @param[in]  id          The connection, from cell_udp_listen().
 * @param[out] from        Who sent it, for cell_udp_send_to(). A SIM7600 and an A7670 do not say it, and
 *                         the address is empty then.
 * @param[out] data        Where it goes.
 * @param[in]  size        The room there. Make it that of the longest packet.
 * @param[out] len         How many bytes came: 1 to size with CELL_ERR_NONE, and 0 otherwise.
 * @param[in]  timeout_ms  How long to wait, 0 for not at all.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when none came, or another CELL_ERR_ value.
 */
cell_err_t cell_udp_receive_from(uint8_t id, cell_peer_t *from, void *data, uint16_t size, uint16_t *len,
                                 uint32_t timeout_ms)
{
    assert_param(from != NULL);

    return cell_tcp_get(id, from, data, size, len, timeout_ms);
}
#endif

/*****************************************************************************************************/
/**
 * @brief Mark a connection, by the session it has in the module.
 *
 * @param[in] session  The session.
 * @param[in] closed   true when the other end has closed it, false when bytes have come.
 */
void cell_tcp_mark(int32_t session, bool closed)
{
    uint32_t i;

    for (i = 0U; i < CELL_TCP_COUNT; i++)
    {
        if (cell.priv.tcp[i].open && ((int32_t)cell.priv.tcp[i].session == session))
        {
            /* What came before the end can still be read. */
            cell.priv.tcp[i].waiting = true;
            cell.priv.tcp[i].closed  = cell.priv.tcp[i].closed || closed;
        }
    }

    if (closed && (session >= 0) && (session < (int32_t)CELL_LINK_COUNT))
    {
        /* Or a client that nobody took yet. What it sent is still there. */
        cell.priv.callers[session].closed = true;
    }
}

/*****************************************************************************************************/
/**
 * @brief A client has connected. It waits for cell_tcp_accept().
 *
 * @param[in] number   The number the module gave it.
 * @param[in] address  Its address and port.
 */
void cell_tcp_came(int32_t number, const char *address)
{
    uint32_t i;

    for (i = 0U; i < CELL_TCP_COUNT; i++)
    {
        if ((int32_t)cell.priv.tcp[i].session == number)
        {
            /* The one that had it is over, and closing it now would close the new one. */
            cell.priv.tcp[i].session = CELL_TCP_GONE;
            cell.priv.tcp[i].waiting = false;
            cell.priv.tcp[i].closed  = true;
        }
    }

    if ((number >= 0) && (number < (int32_t)CELL_LINK_COUNT))
    {
        cell_tcp_caller(&cell.priv.callers[number], address);
    }
}

/*****************************************************************************************************/
/**
 * @brief Read who it is, address and port.
 *
 * @param[out] caller  The other end.
 * @param[in]  text    Such as 10.7.76.34:7687 or "10.7.76.34",7687, or nothing.
 */
void cell_tcp_caller(cell_caller_t *caller, const char *text)
{
    static const char digits[] = "0123456789";
    const char        *next    = text;
    uint32_t          i;

    for (i = 0U; i < sizeof(caller->address); i++)
    {
        next               = &next[strcspn(next, digits)];
        caller->address[i] = (uint8_t)cell_number(&next, 10U);
    }

    next           = &next[strcspn(next, digits)];
    caller->port   = (uint16_t)cell_number(&next, 10U);
    caller->here   = (*text != '\0');
    caller->closed = false;
}

/*****************************************************************************************************/
/**
 * @brief Take every connection for closed.
 */
void cell_tcp_drop(void)
{
    uint32_t i;

    for (i = 0U; i < CELL_TCP_COUNT; i++)
    {
        cell.priv.tcp[i].waiting = false;
        cell.priv.tcp[i].closed  = true;
    }

    /* The clients too. */
    memset(cell.priv.callers, 0, sizeof(cell.priv.callers));
    cell.priv.listens = false;
}

/*****************************************************************************************************/
/**
 * @brief Let clients come, when the user wants them and the module does not know it. With the mutex.
 *
 * @return CELL_ERR_NONE, CELL_ERR_NETWORK when not on the internet, or another CELL_ERR_ value.
 */
cell_err_t cell_tcp_serve(void)
{
    cell_err_t err = cell.data.online ? CELL_ERR_NONE : CELL_ERR_NETWORK;

    if ((err == CELL_ERR_NONE) && !cell.priv.listens)
    {
        err               = cell_module_tcp_listen(cell.priv.listen);
        cell.priv.listens = (err == CELL_ERR_NONE);
    }

    return err;
}

#if (CELL_USE_HTTP != 0) || (CELL_USE_FTP != 0) || (CELL_USE_MQTT != 0)
/*****************************************************************************************************/
/**
 * @brief Begin with a connection, or with the next thing to send on it.
 *
 * @param[out] stream  The stream.
 * @param[in]  id      The connection.
 */
void cell_stream_begin(cell_stream_t *stream, uint8_t id)
{
    stream->id  = id;
    stream->err = CELL_ERR_NONE;
    stream->len = 0U;
    stream->pos = 0U;
}

/*****************************************************************************************************/
/**
 * @brief Put bytes on their way out. What goes wrong is said by cell_stream_flush().
 *
 * @param[in,out] stream  The stream.
 * @param[in]     data    The bytes.
 * @param[in]     len     How many.
 */
void cell_stream_put(cell_stream_t *stream, const void *data, size_t len)
{
    const uint8_t *next = data;
    size_t        left  = len;
    size_t        count;

    while ((left > 0U) && (stream->err == CELL_ERR_NONE))
    {
        if ((stream->len == 0U) && (left >= sizeof(stream->data)))
        {
            /* Enough for a command of its own. */
            count       = left;
            stream->err = cell_tcp_send(stream->id, next, count);
        }
        else
        {
            count = sizeof(stream->data) - stream->len;
            count = (left < count) ? left : count;

            memcpy(&stream->data[stream->len], next, count);
            stream->len += (uint16_t)count;

            if (stream->len == sizeof(stream->data))
            {
                (void)cell_stream_flush(stream);
            }
        }

        next += count;
        left -= count;
    }
}

/*****************************************************************************************************/
/**
 * @brief Send what is still there, and say how all of it went.
 *
 * @param[in,out] stream  The stream.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_stream_flush(cell_stream_t *stream)
{
    if ((stream->len > 0U) && (stream->err == CELL_ERR_NONE))
    {
        stream->err = cell_tcp_send(stream->id, stream->data, stream->len);
    }

    stream->len = 0U;

    return stream->err;
}
#endif

#if (CELL_USE_HTTP != 0) || (CELL_USE_FTP != 0)
/*****************************************************************************************************/
/**
 * @brief Put a text on its way out.
 *
 * @param[in,out] stream  The stream.
 * @param[in]     text    The text.
 */
void cell_stream_print(cell_stream_t *stream, const char *text)
{
    cell_stream_put(stream, text, strlen(text));
}

/*****************************************************************************************************/
/**
 * @brief Read some bytes. At least one, unless something goes wrong.
 *
 * @param[in,out] stream  The stream.
 * @param[out]    data    Where they go.
 * @param[in]     size    The room there.
 * @param[out]    len     How many came.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_stream_read(cell_stream_t *stream, void *data, uint16_t size, uint16_t *len)
{
    cell_err_t err = CELL_ERR_NONE;
    uint16_t   count;

    *len = 0U;

    if (stream->pos == stream->len)
    {
        stream->pos = 0U;
        stream->len = 0U;

        /* Straight to the user when that takes no more commands. */
        err = (size >= sizeof(stream->data))
                  ? cell_tcp_receive(stream->id, data, size, len, CELL_REPLY_MS)
                  : cell_tcp_receive(stream->id, stream->data, sizeof(stream->data), &stream->len,
                                     CELL_REPLY_MS);
    }

    count = stream->len - stream->pos;

    if (count > 0U)
    {
        count = (size < count) ? size : count;

        memcpy(data, &stream->data[stream->pos], count);
        stream->pos += count;
        *len         = count;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read a line, without its end. What does not fit is dropped.
 *
 * @param[in,out] stream  The stream.
 * @param[out]    line    Where it goes, with a '\0' at its end.
 * @param[in]     size    The room there.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_stream_line(cell_stream_t *stream, char *line, size_t size)
{
    size_t     used = 0U;
    char       c    = '\0';
    uint16_t   len;
    cell_err_t err;

    do
    {
        err = cell_stream_read(stream, &c, 1U, &len);

        if ((err == CELL_ERR_NONE) && (c != '\r') && (c != '\n') && ((used + 1U) < size))
        {
            line[used] = c;
            used++;
        }
    }
    while ((err == CELL_ERR_NONE) && (c != '\n'));

    line[used] = '\0';

    return err;
}
#endif

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Open one that is free. With the mutex.
 *
 * @param[out] id    Which one it is.
 * @param[in]  host  The server's name or address, NULL for packets from anybody.
 * @param[in]  port  Its port, or ours.
 * @param[in]  tls   true for an encrypted one.
 * @param[in]  udp   true for UDP.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_tcp_start(uint8_t *id, const char *host, uint16_t port, bool tls, bool udp)
{
    cell_err_t err = cell_begin(true);
    uint8_t    i   = 0U;

    if (err != CELL_ERR_NONE)
    {
        /* As it is. */
    }
    else if ((host != NULL) ? !cell_plain(host) : (port == 0U))
    {
        err = CELL_ERR_INVALID;
    }
    else if (!cell.data.online)
    {
        err = CELL_ERR_NETWORK;
    }
    else
    {
        /* A client that has just come has one of the numbers. */
        (void)atc_process(&cell.priv.atc);
        err = cell_tcp_free(&i);
    }

    if (err == CELL_ERR_NONE)
    {
        cell.priv.tcp[i].tls     = tls;
        cell.priv.tcp[i].udp     = udp;
        cell.priv.tcp[i].anybody = (host == NULL);

        err = cell_tcp_number(i) ? cell_module_tcp_open(i, host, port, tls) : CELL_ERR_BUSY;
        *id = i;

        if (err == CELL_ERR_TIMEOUT)
        {
            /* The module may still be at it, and its number would not be free. */
            cell_tcp_leave(i);
        }

        cell.priv.tcp[i].open = (err == CELL_ERR_NONE);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Find one that is free, and make it somebody's.
 *
 * @param[out] id  Which one it is.
 * @return CELL_ERR_NONE, or CELL_ERR_BUSY when all are in use.
 */
static cell_err_t cell_tcp_free(uint8_t *id)
{
    cell_err_t err = CELL_ERR_BUSY;
    uint8_t    i   = 0U;

    while ((i < CELL_TCP_COUNT) && cell.priv.tcp[i].open)
    {
        i++;
    }

    if (i < CELL_TCP_COUNT)
    {
        /* Open already, so what the module says of it from now on finds it. */
        memset(&cell.priv.tcp[i], 0, sizeof(cell.priv.tcp[i]));
        cell.priv.tcp[i].open = true;

        *id = i;
        err = CELL_ERR_NONE;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give a connection its number in the module. It is its own, unless a client has that: those get
 *        theirs from the module.
 *
 * @param[in] id  The connection.
 * @return true, or false when all numbers are in use.
 */
static bool cell_tcp_number(uint8_t id)
{
    bool     used = true;
    uint8_t  number;
    uint32_t tries;
    uint32_t i;

    for (tries = 0U; (tries < CELL_LINK_COUNT) && used; tries++)
    {
        number = (uint8_t)((id + tries) % CELL_LINK_COUNT);
        used   = cell.priv.callers[number].here;

        for (i = 0U; i < CELL_TCP_COUNT; i++)
        {
            used = used || ((i != id) && cell.priv.tcp[i].open &&
                            ((cell.priv.tcp[i].session % CELL_TCP_TLS) == number));
        }

        cell.priv.tcp[id].session = number;
    }

    return !used;
}

/*****************************************************************************************************/
/**
 * @brief See whether a connection is there.
 *
 * @param[in] id  The connection.
 * @return CELL_ERR_NONE, or why not.
 */
static cell_err_t cell_tcp_check(uint8_t id)
{
    cell_err_t err = cell_begin(false);

    if ((err == CELL_ERR_NONE) && ((id >= CELL_TCP_COUNT) || !cell.priv.tcp[id].open))
    {
        err = CELL_ERR_INVALID;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send bytes, a piece at a time.
 *
 * @param[in] id    The connection.
 * @param[in] to    Who gets them, NULL for the server it was opened for.
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_tcp_put(uint8_t id, const cell_peer_t *to, const void *data, size_t len)
{
    const uint8_t *next = data;
    size_t        left  = len;
    uint32_t      start = HAL_GetTick();
    cell_err_t    err   = CELL_ERR_NONE;
    uint16_t      count;

    assert_param(data != NULL);

    while ((left > 0U) && (err == CELL_ERR_NONE))
    {
        count = (left < CELL_TCP_PIECE) ? (uint16_t)left : (uint16_t)CELL_TCP_PIECE;
        err   = CELL_ERR_MUTEX;

        /* Given back after each piece, so other threads get at the module. */
        if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
        {
            err = cell_tcp_check(id);

            if ((err == CELL_ERR_NONE) && (cell.priv.tcp[id].anybody != (to != NULL)))
            {
                /* It has no server, or one only. */
                err = CELL_ERR_INVALID;
            }

            if (err == CELL_ERR_NONE)
            {
                err = cell.priv.tcp[id].closed ? CELL_ERR_CLOSED
                                               : cell_module_tcp_send(id, to, next, &count);

                if (err != CELL_ERR_NONE)
                {
                    err = cell.priv.tcp[id].closed ? CELL_ERR_CLOSED : err;
                }
                else if (count > 0U)
                {
                    next += count;
                    left -= count;
                    start = HAL_GetTick();
                }
                else if (!cell_over(start, CELL_SEND_MS))
                {
                    /* The module is full, until the network has taken some. */
                    cell_wait(CELL_ASK_MS);
                }
                else
                {
                    err = CELL_ERR_TIMEOUT;
                }
            }

            osal_mutex_unlock(&cell.priv.mutex);
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get the bytes there are, or wait for some.
 *
 * @param[in]  id          The connection.
 * @param[out] from        Who sent them, as far as the module says so. NULL when nobody asks.
 * @param[out] data        Where they go.
 * @param[in]  size        The room there.
 * @param[out] len         How many came: 1 to size with CELL_ERR_NONE, and 0 otherwise.
 * @param[in]  timeout_ms  How long to wait for the first one, 0 for not at all.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when none came, or another CELL_ERR_ value.
 */
static cell_err_t cell_tcp_get(uint8_t id, cell_peer_t *from, void *data, uint16_t size, uint16_t *len,
                               uint32_t timeout_ms)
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
            err = (size > 0U) ? cell_tcp_check(id) : CELL_ERR_INVALID;

            if (err == CELL_ERR_NONE)
            {
                cell.priv.from.here = false;

                err  = cell_tcp_take(id, data, size);
                *len = (err == CELL_ERR_NONE) ? cell.priv.sink_len : 0U;

                if (from != NULL)
                {
                    cell_tcp_peer(from, &cell.priv.from);
                }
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
 * @brief Get the bytes the module has for a connection.
 *
 * @param[in]  id    The connection.
 * @param[out] data  Where they go.
 * @param[in]  size  The room there.
 * @return CELL_ERR_NONE for 1 or more, CELL_ERR_TIMEOUT for none, or another CELL_ERR_ value.
 */
static cell_err_t cell_tcp_take(uint8_t id, void *data, uint16_t size)
{
    cell_tcp_t *tcp = &cell.priv.tcp[id];
    cell_err_t err  = CELL_ERR_TIMEOUT;

    /* The line that says that some have come may be in already. */
    (void)atc_process(&cell.priv.atc);

    if (tcp->waiting || (!tcp->closed && cell_over(tcp->asked, CELL_TCP_LOOK_MS)))
    {
        /* Before the question, as more may come while it is asked. */
        tcp->waiting = false;
        tcp->asked   = HAL_GetTick();

        cell_sink(data, size);
        err = cell_module_tcp_receive(id, (size < CELL_TCP_PIECE) ? size : (uint16_t)CELL_TCP_PIECE);

        /* Nothing may write there from here on. */
        cell.priv.sink_size = 0U;

        if (err != CELL_ERR_NONE)
        {
            /* A module may refuse the question once the connection is over. One that stops in the middle
               of its answer has taken bytes with it, which is not the same as no bytes. */
            err = (err == CELL_ERR_TIMEOUT) ? CELL_ERR_LOST : err;
            err = tcp->closed ? CELL_ERR_CLOSED : err;
        }
        else if (cell.priv.sink_len > 0U)
        {
            tcp->waiting = true;
        }
        else
        {
            err = CELL_ERR_TIMEOUT;
        }
    }

    if ((err == CELL_ERR_TIMEOUT) && tcp->closed && !tcp->waiting)
    {
        err = CELL_ERR_CLOSED;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Close a connection in the module.
 *
 * @param[in] id  The connection.
 */
static void cell_tcp_leave(uint8_t id)
{
    uint16_t error = cell.data.error;

    /* Without the internet the module has none left, and one whose number is another's by now is over. */
    if (cell.data.online && (cell.priv.tcp[id].session != CELL_TCP_GONE))
    {
        /* It may refuse, for one that the other end has closed. The user asks for another reason. */
        (void)cell_module_tcp_close(id);
        cell.data.error = error;
    }
}

/*****************************************************************************************************/
/**
 * @brief Make the next client that waits a connection.
 *
 * @param[out] id    Which one it is.
 * @param[out] from  Who it is. NULL when nobody asks.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT when there is none, or CELL_ERR_BUSY without a free connection.
 */
static cell_err_t cell_tcp_next(uint8_t *id, cell_peer_t *from)
{
    cell_err_t    err    = CELL_ERR_TIMEOUT;
    cell_caller_t *caller = NULL;
    uint8_t       number = 0U;
    uint8_t       i      = 0U;

    /* The line that says that one has come may be in already. */
    (void)atc_process(&cell.priv.atc);

    while ((number < CELL_LINK_COUNT) && !cell.priv.callers[number].here)
    {
        number++;
    }

    if (number < CELL_LINK_COUNT)
    {
        /* Without a free one it goes on waiting. */
        caller = &cell.priv.callers[number];
        err    = cell_tcp_free(&i);
    }

    if (err == CELL_ERR_NONE)
    {
        /* It may have sent something, and even closed after that. */
        cell.priv.tcp[i].session = number;
        cell.priv.tcp[i].waiting = true;
        cell.priv.tcp[i].closed  = caller->closed;

        if (from != NULL)
        {
            cell_tcp_peer(from, caller);
        }

        caller->here = false;
        *id          = i;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Let no more clients come.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_tcp_stop(void)
{
    cell_err_t err;
    uint8_t    id;

    /* Those nobody took are turned away. Some modules do not stop while they have any. */
    do
    {
        err = cell_tcp_next(&id, NULL);

        if (err == CELL_ERR_NONE)
        {
            cell_tcp_leave(id);
            cell.priv.tcp[id].open = false;
        }
    }
    while (err == CELL_ERR_NONE);

    if (err == CELL_ERR_TIMEOUT)
    {
        /* There are none left. */
        err = cell.priv.listens ? cell_module_tcp_listen(0U) : CELL_ERR_NONE;
    }

    if (err == CELL_ERR_NONE)
    {
        cell.priv.listen  = 0U;
        cell.priv.listens = false;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Write who it is as the user wants it.
 *
 * @param[out] peer    The other end.
 * @param[in]  caller  The same, as short as it gets.
 */
static void cell_tcp_peer(cell_peer_t *peer, const cell_caller_t *caller)
{
    memset(peer, 0, sizeof(*peer));

    if (caller->here)
    {
        (void)snprintf(peer->address, sizeof(peer->address), "%u.%u.%u.%u", caller->address[0],
                       caller->address[1], caller->address[2], caller->address[3]);
        peer->port = caller->port;
    }
}

#endif /* CELL_USE_TCP */
