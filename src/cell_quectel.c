/**
 * @file        cell_quectel.c
 * @brief       What the modules of Quectel do in their own way: EC2x, EG9x, EC200 and EG915.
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

#if (CELL_MODULE == CELL_MODULE_QUECTEL)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The file of cell_tls_trust(). */
#define CELL_QUECTEL_TRUST      "cell_ca.pem"

/* The number that listens for clients. They get the ones below it, as our own connections do. */
#define CELL_QUECTEL_LISTENER   CELL_LINK_COUNT

/* The two kinds of records. */
#define CELL_QUECTEL_AMR        3
#define CELL_QUECTEL_WAV        13

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

#if (CELL_USE_TCP != 0)
static cell_err_t cell_quectel_serve(uint8_t number, const char *kind, uint16_t port);
static int32_t    cell_quectel_session(const char *line);
static void       cell_quectel_on_bytes(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_closed(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_client(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_UDP != 0)
static void       cell_quectel_on_packet(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_CALL != 0)
static void       cell_quectel_on_key(atc_t *handle, const atc_message_t *message);
#endif

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

const atc_event_t cell_module_events[] =
{
    CELL_EVENTS,
    {"APP RDY", cell_on_check},
    {"+CFUN:", cell_on_check},
    {"+QUSIM:", cell_on_check},
    {"+QIND:", cell_on_check},
    {"+QIURC: \"pdpdeact\",<context>", cell_on_offline},
#if (CELL_USE_SMS != 0)
    {"+CMTI:", cell_on_sms},
#endif
#if (CELL_USE_CALL != 0)
    CELL_CALL_EVENTS,
    {"+QTONEDET:", cell_quectel_on_key},
#endif
#if (CELL_USE_TCP != 0)
    {"+QIURC: \"recv\",<id>", cell_quectel_on_bytes},
    {"+QIURC: \"closed\",<id>", cell_quectel_on_closed},
    {"+QIURC: \"incoming\",<id>", cell_quectel_on_client},
    {"+QIRD: <len>", cell_on_data},
    {"+QSSLURC: \"recv\",<id>", cell_quectel_on_bytes},
    {"+QSSLURC: \"closed\",<id>", cell_quectel_on_closed},
    {"+QSSLRECV: <len>", cell_on_data},
#endif
#if (CELL_USE_UDP != 0)
    {"+QIRD: <len>,<from>", cell_quectel_on_packet},
#endif
#if (CELL_USE_FILE != 0)
    {"CONNECT <len>", cell_on_data},
#endif
#if (CELL_USE_AUDIO != 0)
    {"+QPSND: 0", cell_on_played},
#endif
    {NULL, NULL},
};

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What it needs after a start, besides what all of them need.
 */
void cell_module_setup(void)
{
    /* What it says by itself goes to the UART, and not to its USB. */
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+QURCCFG=\"urcport\",\"uart1\"");

    /* The clock from the network, in local time as the others have it. */
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+CTZU=3");

#if (CELL_USE_CALL != 0)
    /* The keys pressed at the other end of a call. */
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+QTONEDET=1");
#endif
}

/*****************************************************************************************************/
/**
 * @brief Tell it to go off.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_off(void)
{
    return cell_send("POWERED DOWN", CELL_GONE_MS, "AT+QPOWD=1");
}

/*****************************************************************************************************/
/**
 * @brief Go on the internet with cell.priv.apn.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_net_open(void)
{
    cell_err_t err;

    /* From the start, whatever is left of the last time. */
    (void)cell_module_net_close();

    err = cell_send("OK", CELL_ANSWER_MS, "AT+QICSGP=1,1,\"%s\",\"%s\",\"%s\",%d", cell.priv.apn,
                    cell.priv.user, cell.priv.password, (cell.priv.user[0] != '\0') ? 1 : 0);

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_NET_MS, "AT+QIACT=1");
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Leave the internet.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_net_close(void)
{
    return cell_send("OK", CELL_NET_MS, "AT+QIDEACT=1");
}

/*****************************************************************************************************/
/**
 * @brief Get the address there into cell.data.address.
 *
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_module_net_address(void)
{
    /* +QIACT: 1,1,1,"10.7.157.1" is there while it is on the internet. */
    cell_err_t err   = cell_send("OK", CELL_ANSWER_MS, "AT+QIACT?");
    const char *line = cell_find("+QIACT: 1,1,");

    if ((err == CELL_ERR_NONE) && (*line == '\0'))
    {
        err = CELL_ERR_ERROR;
    }

    if (err == CELL_ERR_NONE)
    {
        cell_text(line, 3U, cell.data.address, sizeof(cell.data.address));
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Set the clock from a time server.
 *
 * @param[in] server  The server.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when it had no time, or another CELL_ERR_ value.
 */
cell_err_t cell_module_time_sync(const char *server)
{
    cell_err_t err = cell_send("+QNTP:", CELL_NTP_MS, "AT+QNTP=1,\"%s\",123,1", server);

    return cell_reason(err, "+QNTP:", 0U);
}

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Connect.
 *
 * @param[in] id    The connection.
 * @param[in] host  The server, NULL for packets from anybody.
 * @param[in] port  Its port, or ours.
 * @param[in] tls   true for an encrypted one.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server is not there, or another CELL_ERR_ value.
 */
cell_err_t cell_module_tcp_open(uint8_t id, const char *host, uint16_t port, bool tls)
{
    uint8_t    number = cell.priv.tcp[id].session;
    cell_err_t err    = CELL_ERR_NONE;

    if (tls)
    {
        /* What the module says of these does not mean a client with the same number. */
        cell.priv.tcp[id].session += CELL_TCP_TLS;

        /* Any version of TLS, whatever the clock says, and with the server's name for a machine that has
           more than one. */
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+QSSLCFG=\"sslversion\",1,4");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+QSSLCFG=\"ciphersuite\",1,0XFFFF");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+QSSLCFG=\"ignorelocaltime\",1,1");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+QSSLCFG=\"sni\",1,1");

        /* These two have to work, or nobody would be checked. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+QSSLCFG=\"seclevel\",1,%d",
                        cell.priv.tls_check ? 1 : 0);

        if ((err == CELL_ERR_NONE) && cell.priv.tls_check)
        {
            err = cell_send("OK", CELL_ANSWER_MS, "AT+QSSLCFG=\"cacert\",1,\"%s\"", CELL_QUECTEL_TRUST);
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_send("+QSSLOPEN:", CELL_CONNECT_MS, "AT+QSSLOPEN=1,1,%u,\"%s\",%u,0", number,
                            host, port);
            err = cell_reason(err, "+QSSLOPEN:", 1U);
        }
    }
    else if (host == NULL)
    {
        err = cell_quectel_serve(number, "UDP SERVICE", port);
    }
    else
    {
        err = cell_send("+QIOPEN:", CELL_CONNECT_MS, "AT+QIOPEN=1,%u,\"%s\",\"%s\",%u,0,0", number,
                        cell.priv.tcp[id].udp ? "UDP" : "TCP", host, port);
        err = cell_reason(err, "+QIOPEN:", 1U);
    }

    if (err == CELL_ERR_REFUSED)
    {
        /* Its number is taken all the same. */
        (void)cell_module_tcp_close(id);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send up to CELL_TCP_PIECE bytes.
 *
 * @param[in]     id    The connection.
 * @param[in]     to    Who gets them, NULL for the server it was opened for.
 * @param[in]     data  The bytes.
 * @param[in,out] len   How many, then how many went. 0 while the module is full.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_tcp_send(uint8_t id, const cell_peer_t *to, const void *data, uint16_t *len)
{
    char       peer[CELL_PEER_SIZE] = "";
    cell_err_t err;

    if (to != NULL)
    {
        (void)snprintf(peer, sizeof(peer), ",\"%s\",%u", to->address, to->port);
    }

    err = cell_send_data(data, *len, "SEND OK|SEND FAIL", CELL_SEND_MS, "AT+%s=%u,%u%s",
                         cell.priv.tcp[id].tls ? "QSSLSEND" : "QISEND",
                         cell.priv.tcp[id].session % CELL_TCP_TLS, *len, peer);

    if ((err == CELL_ERR_ERROR) && (strstr(cell.priv.answer, "SEND FAIL") != NULL))
    {
        *len = 0U;
        err  = CELL_ERR_NONE;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get up to size bytes into the sink.
 *
 * @param[in] id    The connection.
 * @param[in] size  How many at most.
 * @return CELL_ERR_NONE, also when there are none, or another CELL_ERR_ value.
 */
cell_err_t cell_module_tcp_receive(uint8_t id, uint16_t size)
{
    uint32_t number = cell.priv.tcp[id].session % CELL_TCP_TLS;

    /* From anybody it is one whole packet each time, and the module takes no size. */
    return cell.priv.tcp[id].anybody
               ? cell_send("OK", CELL_ANSWER_MS, "AT+QIRD=%u", (unsigned)number)
               : cell_send("OK", CELL_ANSWER_MS, "AT+%s=%u,%u",
                           cell.priv.tcp[id].tls ? "QSSLRECV" : "QIRD", (unsigned)number, size);
}

/*****************************************************************************************************/
/**
 * @brief Close.
 *
 * @param[in] id  The connection.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_tcp_close(uint8_t id)
{
    return cell_send("OK", CELL_SEND_MS, "AT+%s=%u", cell.priv.tcp[id].tls ? "QSSLCLOSE" : "QICLOSE",
                     cell.priv.tcp[id].session % CELL_TCP_TLS);
}

/*****************************************************************************************************/
/**
 * @brief Let clients connect to a port.
 *
 * @param[in] port  The port, 0 to stop.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_tcp_listen(uint16_t port)
{
    cell_err_t err = CELL_ERR_NONE;
    cell_err_t closed;

    if (port != 0U)
    {
        err = cell_quectel_serve(CELL_QUECTEL_LISTENER, "TCP LISTENER", port);
    }

    if ((port == 0U) || (err != CELL_ERR_NONE))
    {
        /* Its number is taken also when it does not work. */
        closed = cell_send("OK", CELL_SEND_MS, "AT+QICLOSE=%u", CELL_QUECTEL_LISTENER);
        err    = (port == 0U) ? closed : err;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give the module the certificate that servers have to be signed with.
 *
 * @param[in] certificate  The certificate, as text.
 * @param[in] len          Its length.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_trust(const char *certificate, uint16_t len)
{
    return cell_module_file_write(CELL_QUECTEL_TRUST, certificate, len);
}
#endif

#if (CELL_USE_FILE != 0) || (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Write a file.
 *
 * @param[in] name  Its name.
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_file_write(const char *name, const void *data, uint16_t len)
{
    /* It does not write over an old one. */
    (void)cell_send("OK", CELL_FILE_MS, "AT+QFDEL=\"%s\"", name);

    return cell_send_data(data, len, "+QFUPL:", CELL_FILE_MS, "AT+QFUPL=\"%s\",%u,10", name, len);
}
#endif

#if (CELL_USE_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Read some of a file into the sink.
 *
 * @param[in] name    Its name.
 * @param[in] offset  The first byte.
 * @param[in] size    How many. The file has them, and the sink has room for them.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_file_read(const char *name, uint32_t offset, uint16_t size)
{
    /* 2 is to read only. */
    cell_err_t    err  = cell_send("+QFOPEN:", CELL_FILE_MS, "AT+QFOPEN=\"%s\",2", name);
    unsigned long file = (unsigned long)cell_int(cell_find("+QFOPEN:"), 0U);

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_FILE_MS, "AT+QFSEEK=%lu,%lu,0", file, (unsigned long)offset);

        if (err == CELL_ERR_NONE)
        {
            err = cell_send("OK", CELL_FILE_MS, "AT+QFREAD=%lu,%u", file, size);
        }

        (void)cell_send("OK", CELL_FILE_MS, "AT+QFCLOSE=%lu", file);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Get the size of a file.
 *
 * @param[in]  name  Its name.
 * @param[out] size  Its size.
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_module_file_size(const char *name, uint32_t *size)
{
    /* +QFLST: "UFS:name",1024 */
    cell_err_t err   = cell_send("OK", CELL_FILE_MS, "AT+QFLST=\"%s\"", name);
    const char *line = cell_find("+QFLST:");

    *size = (uint32_t)cell_int(line, 1U);

    return ((err == CELL_ERR_NONE) && (*line == '\0')) ? CELL_ERR_ERROR : err;
}

/*****************************************************************************************************/
/**
 * @brief Delete a file.
 *
 * @param[in] name  Its name.
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_module_file_delete(const char *name)
{
    return cell_send("OK", CELL_FILE_MS, "AT+QFDEL=\"%s\"", name);
}
#endif

#if (CELL_USE_AUDIO != 0)
/*****************************************************************************************************/
/**
 * @brief Record into a file.
 *
 * @param[in] name  The file.
 * @param[in] call  true for the other end of a call, false for the microphone.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_record(const char *name, bool call)
{
    /* It does not write over an old one. */
    (void)cell_send("OK", CELL_FILE_MS, "AT+QFDEL=\"%s\"", name);

    return cell_send("OK", CELL_ANSWER_MS, "AT+QAUDRD=1,\"%s\",%d,%d", name,
                     (strstr(name, ".amr") != NULL) ? CELL_QUECTEL_AMR : CELL_QUECTEL_WAV, call ? 1 : 0);
}

/*****************************************************************************************************/
/**
 * @brief Play a file.
 *
 * @param[in] name  The file.
 * @param[in] call  true for the other end of a call, false for the speaker alone.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_play(const char *name, bool call)
{
    /* Once, then whether the other end hears it, then whether the speaker does. */
    return cell_send("OK", CELL_ANSWER_MS, "AT+QPSND=1,\"%s\",0,%d,1", name, call ? 1 : 0);
}

/*****************************************************************************************************/
/**
 * @brief Stop to record, or to play.
 *
 * @param[in] recording  true for a record.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_stop(bool recording)
{
    return cell_send("OK", CELL_ANSWER_MS, "%s", recording ? "AT+QAUDRD=0" : "AT+QPSND=0");
}
#endif

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Let others come to a port: clients, or packets from anybody.
 *
 * @param[in] number  The connection, as the module counts them.
 * @param[in] kind    What the module calls it.
 * @param[in] port    The port.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the port is taken, or another CELL_ERR_ value.
 */
static cell_err_t cell_quectel_serve(uint8_t number, const char *kind, uint16_t port)
{
    cell_err_t err = cell_send("+QIOPEN:", CELL_CONNECT_MS, "AT+QIOPEN=1,%u,\"%s\",\"127.0.0.1\",0,%u,0",
                               number, kind, port);

    return cell_reason(err, "+QIOPEN:", 1U);
}

/*****************************************************************************************************/
/**
 * @brief Read which connection a line is about.
 *
 * @param[in] line  The line: +QIURC: "recv",0 or +QSSLURC: "recv",0
 * @return Its session.
 */
static int32_t cell_quectel_session(const char *line)
{
    bool tls = (strncmp(line, "+QSSL", 5U) == 0);

    return cell_int(line, 1U) + (tls ? (int32_t)CELL_TCP_TLS : 0);
}

/*****************************************************************************************************/
/**
 * @brief Event: bytes have come for a connection.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QIURC: "recv",0
 */
static void cell_quectel_on_bytes(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark(cell_quectel_session(message->line), false);
}

/*****************************************************************************************************/
/**
 * @brief Event: the other end has closed a connection.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QIURC: "closed",0
 */
static void cell_quectel_on_closed(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark(cell_quectel_session(message->line), true);
}

/*****************************************************************************************************/
/**
 * @brief Event: a client has connected.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QIURC: "incoming",10,11,"10.7.76.34",54091
 */
static void cell_quectel_on_client(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_came(cell_int(message->line, 1U), cell_value(message->line, 3U));
}
#endif

#if (CELL_USE_UDP != 0)
/*****************************************************************************************************/
/**
 * @brief Event: a packet from anybody.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The bytes, after +QIRD: 4,"10.7.76.34",7687
 */
static void cell_quectel_on_packet(atc_t *handle, const atc_message_t *message)
{
    cell_tcp_caller(&cell.priv.from, cell_value(message->line, 1U));
    cell_on_data(handle, message);
}
#endif

#if (CELL_USE_CALL != 0)
/*****************************************************************************************************/
/**
 * @brief Event: a key was pressed at the other end of a call.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with the character's number: +QTONEDET: 53
 */
static void cell_quectel_on_key(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_call_key((char)cell_int(message->line, 0U));
}
#endif

#endif /* CELL_MODULE */
