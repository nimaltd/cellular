/**
 * @file        cell_http.c
 * @brief       HTTP, over the connections of cell_tcp.c. So it is the same on every module.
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

#if (CELL_USE_HTTP != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The ports a URL means without naming one. */
#define CELL_HTTP_PORT          80U
#define CELL_HTTP_PORT_TLS      443U

/* Content without a length: it goes on until the server closes. */
#define CELL_HTTP_ENDLESS       UINT32_MAX

/* Room for the name of a server, and for the part of a header line that matters here. */
#define CELL_HTTP_HOST_SIZE     64U
#define CELL_HTTP_LINE_SIZE     48U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t  cell_http_exchange(const char *method, const char *url, const char *headers,
                                      const void *content, size_t len, char *answer, size_t size,
                                      uint16_t *status);
static cell_err_t  cell_http_connect(const char *url, char *host, const char **path);
static cell_err_t  cell_http_answer(cell_http_t *answer, bool has_content);
static const char *cell_http_header(const char *line, const char *name);
static cell_err_t  cell_http_chunk(void);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Get a page as text.
 *
 * @param[in]  url     Its address, such as "http://example.com/time?zone=3".
 * @param[out] answer  The content, with a '\0' at its end.
 * @param[in]  size    The room there.
 * @param[out] status  What the server said, 200 for a page that is there. NULL if you do not care.
 * @return CELL_ERR_NONE when the server answered, whatever it said, CELL_ERR_SIZE when the content did
 *         not fit and is cut, or another CELL_ERR_ value.
 */
cell_err_t cell_http_get(const char *url, char *answer, size_t size, uint16_t *status)
{
    return cell_http_exchange("GET", url, NULL, NULL, 0U, answer, size, status);
}

/*****************************************************************************************************/
/**
 * @brief Send content to a page, and get what it says as text.
 *
 * @param[in]  url      Its address.
 * @param[in]  type     What the content is, such as "application/json".
 * @param[in]  content  The bytes.
 * @param[in]  len      How many.
 * @param[out] answer   What the server sends back, with a '\0' at its end. NULL for nowhere.
 * @param[in]  size     The room there.
 * @param[out] status   What the server said, 200 as a rule. NULL if you do not care.
 * @return CELL_ERR_NONE when the server answered, whatever it said, CELL_ERR_SIZE when its content did
 *         not fit and is cut, or another CELL_ERR_ value.
 */
cell_err_t cell_http_post(const char *url, const char *type, const void *content, size_t len,
                          char *answer, size_t size, uint16_t *status)
{
    char header[CELL_HTTP_HOST_SIZE + 20U];
    int  length;

    assert_param(type != NULL);
    assert_param(content != NULL);

    length = snprintf(header, sizeof(header), "Content-Type: %s\r\n", type);

    return ((length > 0) && ((size_t)length < sizeof(header)))
               ? cell_http_exchange("POST", url, header, content, len, answer, size, status)
               : CELL_ERR_INVALID;
}

/*****************************************************************************************************/
/**
 * @brief Begin an exchange of any kind, for content of any length. End it with cell_http_close().
 *
 * @param[in]  method   "GET", "POST", "PUT", "DELETE" and so on.
 * @param[in]  url      The address. http:// or https://, with a port if it is another one.
 * @param[in]  headers  More lines for the server, each with "\r\n" at its end, or NULL.
 * @param[in]  content  Bytes for the server, NULL for none.
 * @param[in]  len      How many.
 * @param[out] answer   What the server said.
 * @return CELL_ERR_NONE when the server answered, whatever it said, CELL_ERR_INVALID for an address that
 *         is not one, CELL_ERR_BUSY while another exchange is under way, or another CELL_ERR_ value.
 */
cell_err_t cell_http_open(const char *method, const char *url, const char *headers, const void *content,
                          size_t len, cell_http_t *answer)
{
    cell_err_t    err = CELL_ERR_BUSY;
    cell_stream_t *out = &cell.priv.http;
    char          host[CELL_HTTP_HOST_SIZE];
    char          line[CELL_HTTP_LINE_SIZE];
    const char    *path;

    assert_param(method != NULL);
    assert_param(url != NULL);
    assert_param(answer != NULL);

    memset(answer, 0, sizeof(*answer));

    if (cell_claim(&cell.priv.http_open))
    {
        err = cell_http_connect(url, host, &path);

        if (err == CELL_ERR_NONE)
        {
            cell_stream_print(out, method);
            cell_stream_print(out, (path[0] == '/') ? " " : " /");
            cell_stream_print(out, path);
            cell_stream_print(out, " HTTP/1.1\r\nHost: ");
            cell_stream_print(out, host);
            cell_stream_print(out, "\r\nConnection: close\r\n");

            if ((content != NULL) || (method[0] == 'P'))
            {
                /* POST, PUT and PATCH say so too when there is none. */
                (void)snprintf(line, sizeof(line), "Content-Length: %lu\r\n", (unsigned long)len);
                cell_stream_print(out, line);
            }

            cell_stream_print(out, (headers != NULL) ? headers : "");
            cell_stream_print(out, "\r\n");

            if (content != NULL)
            {
                cell_stream_put(out, content, len);
            }

            err = cell_stream_flush(out);

            if (err == CELL_ERR_NONE)
            {
                err = cell_http_answer(answer, strcmp(method, "HEAD") != 0);
            }

            if (err != CELL_ERR_NONE)
            {
                (void)cell_tcp_close(cell.priv.http.id);
            }
        }

        if (err != CELL_ERR_NONE)
        {
            cell.priv.http_open = false;
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get the next piece of the content.
 *
 * @param[out] data  Where it goes.
 * @param[in]  size  The room there.
 * @param[out] len   How many bytes came. 0 with CELL_ERR_NONE is the end of it.
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when the server closed before all of it came, or another
 *         CELL_ERR_ value.
 */
cell_err_t cell_http_read(void *data, uint16_t size, uint16_t *len)
{
    cell_err_t err = CELL_ERR_NONE;
    uint16_t   count;

    assert_param(data != NULL);
    assert_param(len != NULL);

    *len = 0U;

    if (!cell.priv.http_open || (size == 0U))
    {
        err = CELL_ERR_INVALID;
    }
    else if (cell.priv.http_chunked && (cell.priv.http_left == 0U))
    {
        err = cell_http_chunk();
    }
    else
    {
        /* In the middle of it, or behind its end. */
    }

    if ((err == CELL_ERR_NONE) && (cell.priv.http_left > 0U))
    {
        count = (cell.priv.http_left < size) ? (uint16_t)cell.priv.http_left : size;
        err   = cell_stream_read(&cell.priv.http, data, count, len);

        if (cell.priv.http_left != CELL_HTTP_ENDLESS)
        {
            cell.priv.http_left -= *len;
        }
        else if (err == CELL_ERR_CLOSED)
        {
            /* That is how the server says that it was all. */
            cell.priv.http_left = 0U;
            err                 = CELL_ERR_NONE;
        }
        else
        {
            /* There may be more. */
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief End the exchange, also before all of the content came.
 *
 * @return CELL_ERR_NONE, or CELL_ERR_INVALID when there is none.
 */
cell_err_t cell_http_close(void)
{
    cell_err_t err = CELL_ERR_INVALID;

    if (cell.priv.http_open)
    {
        err                 = cell_tcp_close(cell.priv.http.id);
        cell.priv.http_open = false;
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
 * @brief Do a whole exchange, with the content as text.
 *
 * @param[in]  method   "GET" or "POST".
 * @param[in]  url      The address.
 * @param[in]  headers  More lines for the server, or NULL.
 * @param[in]  content  Bytes for the server, NULL for none.
 * @param[in]  len      How many.
 * @param[out] answer   The content that comes back, NULL for nowhere.
 * @param[in]  size     The room there.
 * @param[out] status   What the server said, or NULL.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_http_exchange(const char *method, const char *url, const char *headers,
                                     const void *content, size_t len, char *answer, size_t size,
                                     uint16_t *status)
{
    cell_http_t head;
    bool        all  = (answer == NULL) || (size == 0U);
    size_t      used = 0U;
    size_t      room;
    uint16_t    count;
    char        more;
    cell_err_t  err;

    if (!all)
    {
        answer[0] = '\0';
    }

    err = cell_http_open(method, url, headers, content, len, &head);

    if (status != NULL)
    {
        *status = head.status;
    }

    if (err == CELL_ERR_NONE)
    {
        while ((err == CELL_ERR_NONE) && !all)
        {
            room = size - used - 1U;

            if (room > 0U)
            {
                room = (room < UINT16_MAX) ? room : UINT16_MAX;
                err  = cell_http_read(&answer[used], (uint16_t)room, &count);

                used        += count;
                answer[used] = '\0';
                all          = (count == 0U);
            }
            else
            {
                /* It is full. Whether that was all is said by the next byte. */
                err = cell_http_read(&more, 1U, &count);
                err = (count > 0U) ? CELL_ERR_SIZE : err;
                all = true;
            }
        }

        (void)cell_http_close();
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Connect to the server of an address.
 *
 * @param[in]  url   The address.
 * @param[out] host  The server as the address has it, with its port if there is one.
 * @param[out] path  Where the rest of the address begins.
 * @return CELL_ERR_NONE, CELL_ERR_INVALID for one that is not an address, or another CELL_ERR_ value.
 */
static cell_err_t cell_http_connect(const char *url, char *host, const char **path)
{
    cell_err_t    err  = CELL_ERR_INVALID;
    bool          tls  = (strncmp(url, "https://", 8U) == 0);
    uint32_t      port = tls ? CELL_HTTP_PORT_TLS : CELL_HTTP_PORT;
    const char    *name = strstr(url, "://");
    const char    *next = url;
    const char    *digits;
    char          *colon;
    size_t        len;

    /* A space or a line end in it would let it write lines of its own. */
    while ((uint8_t)*next > (uint8_t)' ')
    {
        next++;
    }

    if ((*next == '\0') && (tls || (strncmp(url, "http://", 7U) == 0)))
    {
        name = &name[3];
        len  = strcspn(name, "/?#");

        if ((len > 0U) && (len < CELL_HTTP_HOST_SIZE))
        {
            memcpy(host, name, len);
            host[len] = '\0';
            *path     = &name[len];
            colon     = strchr(host, ':');

            if (colon != NULL)
            {
                digits = &colon[1];
                port   = cell_number(&digits, 10U);
                *colon = '\0';
            }

            if ((port > 0U) && (port <= UINT16_MAX))
            {
                err = cell_tcp_open(&cell.priv.http.id, host, (uint16_t)port, tls);
                cell_stream_begin(&cell.priv.http, cell.priv.http.id);
            }

            if (colon != NULL)
            {
                /* The server is told the port too. */
                *colon = ':';
            }
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read what the server says before the content.
 *
 * @param[out] answer       What it says.
 * @param[in]  has_content  false for a method whose answer has none.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when it is not HTTP, or another CELL_ERR_ value.
 */
static cell_err_t cell_http_answer(cell_http_t *answer, bool has_content)
{
    char       line[CELL_HTTP_LINE_SIZE];
    const char *value;
    cell_err_t err;

    do
    {
        cell.priv.http_left    = CELL_HTTP_ENDLESS;
        cell.priv.http_chunked = false;
        cell.priv.http_first   = true;

        /* HTTP/1.1 200 OK */
        err   = cell_stream_line(&cell.priv.http, line, sizeof(line));
        value = strchr(line, ' ');

        if ((err == CELL_ERR_NONE) && ((strncmp(line, "HTTP/", 5U) != 0) || (value == NULL)))
        {
            err = CELL_ERR_REFUSED;
        }

        answer->status = (err == CELL_ERR_NONE) ? (uint16_t)cell_number(&value, 10U) : 0U;

        /* A line each, until an empty one. */
        while ((err == CELL_ERR_NONE) && (line[0] != '\0'))
        {
            err   = cell_stream_line(&cell.priv.http, line, sizeof(line));
            value = cell_http_header(line, "content-length:");

            if (value != NULL)
            {
                cell.priv.http_left = cell_number(&value, 10U);
            }

            value = cell_http_header(line, "transfer-encoding:");

            if ((value != NULL) && (strstr(value, "chunked") != NULL))
            {
                cell.priv.http_chunked = true;
            }
        }
    }
    while ((err == CELL_ERR_NONE) && (answer->status < 200U));

    if (!has_content || (answer->status == 204U) || (answer->status == 304U))
    {
        cell.priv.http_left    = 0U;
        cell.priv.http_chunked = false;
    }

    /* What comes in pieces has a length for each of them only. */
    answer->length      = cell.priv.http_chunked ? CELL_HTTP_ENDLESS : cell.priv.http_left;
    cell.priv.http_left = cell.priv.http_chunked ? 0U : cell.priv.http_left;

    return err;
}

/*****************************************************************************************************/
/**
 * @brief See whether a line is the header with a name, however that is written.
 *
 * @param[in] line  The line.
 * @param[in] name  The name in small letters, with its colon.
 * @return Its value, or NULL when it is another.
 */
static const char *cell_http_header(const char *line, const char *name)
{
    const char *value = line;
    const char *next  = name;

    /* The bit that makes a letter small is set in the other characters of a name already. */
    while ((*next != '\0') && ((char)(*value | 0x20) == *next))
    {
        value++;
        next++;
    }

    return (*next == '\0') ? value : NULL;
}

/*****************************************************************************************************/
/**
 * @brief Read how long the next piece of the content is. 0 for the last one.
 *
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when there is no length, or another CELL_ERR_ value.
 */
static cell_err_t cell_http_chunk(void)
{
    char       line[CELL_HTTP_LINE_SIZE];
    const char *end = line;
    cell_err_t err = CELL_ERR_NONE;

    if (!cell.priv.http_first)
    {
        /* The line end behind the piece before. */
        err = cell_stream_line(&cell.priv.http, line, sizeof(line));
    }

    cell.priv.http_first = false;

    if (err == CELL_ERR_NONE)
    {
        err = cell_stream_line(&cell.priv.http, line, sizeof(line));
    }

    if (err == CELL_ERR_NONE)
    {
        cell.priv.http_left = cell_number(&end, 16U);

        if (end == line)
        {
            err = CELL_ERR_REFUSED;
        }
        else
        {
            /* Nothing of use comes behind the last one, and the connection is not used again. */
            cell.priv.http_chunked = (cell.priv.http_left > 0U);
        }
    }

    return err;
}

#endif /* CELL_USE_HTTP */
