/**
 * @file        cell_sim7600.c
 * @brief       What SIM7500 and SIM7600, and A7600, A7608, A7670 and A7672 do in their own way.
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

#if (CELL_MODULE == CELL_MODULE_SIM7600) || (CELL_MODULE == CELL_MODULE_A7670)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* Encrypted connections have numbers of their own, 0 and 1. */
#define CELL_SIM7600_TLS_COUNT  2U

/* The file of cell_tls_trust(). */
#define CELL_SIM7600_TRUST      "cell_ca.pem"

/* The first of the ports the packets of UDP leave from. Each connection needs its own, and the module
   picks none. */
#define CELL_SIM7600_UDP_PORT   50000U

/* An OK that comes after the end of a command on some firmware. */
#define CELL_SIM7600_LATE_MS    100U

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

#if (CELL_USE_UDP != 0)
/* Where the packets of each connection go, as AT+CIPSEND wants it every time. */
static char cell_sim7600_peer[CELL_TCP_COUNT][CELL_PEER_SIZE];
#endif

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

#if (CELL_USE_UDP != 0)
static cell_err_t cell_sim7600_udp_open(uint8_t id, const char *host, uint16_t port);
#endif
#if (CELL_USE_TCP != 0)
static cell_err_t cell_sim7600_tls_open(uint8_t id, const char *host, uint16_t port);
static bool       cell_sim7600_tls_used(uint8_t session);
static void       cell_sim7600_on_bytes(atc_t *handle, const atc_message_t *message);
static void       cell_sim7600_on_closed(atc_t *handle, const atc_message_t *message);
static void       cell_sim7600_on_client(atc_t *handle, const atc_message_t *message);
static void       cell_sim7600_on_tls_bytes(atc_t *handle, const atc_message_t *message);
static void       cell_sim7600_on_tls_closed(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_CALL != 0)
static void       cell_sim7600_on_key(atc_t *handle, const atc_message_t *message);
#endif

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

const atc_event_t cell_module_events[] =
{
    CELL_EVENTS,
    {"*ATREADY:", cell_on_check},
    {"+CIPEVENT:", cell_on_offline},
#if (CELL_USE_SMS != 0)
    {"+CMTI:", cell_on_sms},
#endif
#if (CELL_USE_CALL != 0)
    CELL_CALL_EVENTS,
    {"+RXDTMF:", cell_sim7600_on_key},
#endif
#if (CELL_USE_TCP != 0)
    {"+CIPRXGET: 1,<id>", cell_sim7600_on_bytes},
    {"+CIPRXGET: 2,<id>,<len>,<rest>", cell_on_data},
    {"+IPCLOSE:", cell_sim7600_on_closed},
    {"+CLIENT:", cell_sim7600_on_client},
    {"+CCHEVENT:", cell_sim7600_on_tls_bytes},
    {"+CCHRECV: DATA,<id>,<len>", cell_on_data},
    {"+CCH_PEER_CLOSED:", cell_sim7600_on_tls_closed},
    {"+CCH_RECV_CLOSED:", cell_sim7600_on_tls_closed},
#endif
#if (CELL_USE_FILE != 0)
    {"+CFTRANTX: DATA,<len>", cell_on_data},
    {"+CFTRANTX: DATA, <len>", cell_on_data},
#endif
#if (CELL_USE_AUDIO != 0)
    {"+AUDIOSTATE: audio play stop", cell_on_played},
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
    /* The clock from the network. */
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+CTZU=1");
}

/*****************************************************************************************************/
/**
 * @brief Tell it to go off.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_off(void)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+CPOF");
}

/*****************************************************************************************************/
/**
 * @brief Go on the internet with cell.priv.apn.
 *
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the network does not let it, or another CELL_ERR_ value.
 */
cell_err_t cell_module_net_open(void)
{
    cell_err_t err;

    /* From the start, whatever is left of the last time. */
    (void)cell_module_net_close();

    err = cell_send("OK", CELL_ANSWER_MS, "AT+CGDCONT=1,\"IP\",\"%s\"", cell.priv.apn);

    if (err == CELL_ERR_NONE)
    {
        /* The password comes first here. */
        err = (cell.priv.user[0] != '\0')
                  ? cell_send("OK", CELL_ANSWER_MS, "AT+CGAUTH=1,1,\"%s\",\"%s\"", cell.priv.password,
                              cell.priv.user)
                  : cell_send("OK", CELL_ANSWER_MS, "AT+CGAUTH=1,0");
    }

    if (err == CELL_ERR_NONE)
    {
        /* Bytes that come are kept until asked for. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CIPRXGET=1");
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("+NETOPEN:", CELL_NET_MS, "AT+NETOPEN");
        err = cell_reason(err, "+NETOPEN:", 0U);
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
#if (CELL_USE_TCP != 0)
    (void)cell_send("+CCHSTOP:", CELL_NET_MS, "AT+CCHSTOP");
#endif

    return cell_send("+NETCLOSE:", CELL_NET_MS, "AT+NETCLOSE");
}

/*****************************************************************************************************/
/**
 * @brief Get the address there into cell.data.address.
 *
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_module_net_address(void)
{
    cell_err_t err = cell_send("+IPADDR:", CELL_ANSWER_MS, "AT+IPADDR");

    if (err == CELL_ERR_NONE)
    {
        cell_text(cell_find("+IPADDR:"), 0U, cell.data.address, sizeof(cell.data.address));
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
    cell_err_t err = cell_send("OK", CELL_ANSWER_MS, "AT+CNTP=\"%s\",0", server);

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("+CNTP:", CELL_NTP_MS, "AT+CNTP");
        err = cell_reason(err, "+CNTP:", 0U);
    }

    return err;
}

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Connect.
 *
 * @param[in] id    The connection.
 * @param[in] host  The server, NULL for packets from anybody.
 * @param[in] port  Its port, or ours.
 * @param[in] tls   true for an encrypted one. There can be two of them.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server is not there, or another CELL_ERR_ value.
 */
cell_err_t cell_module_tcp_open(uint8_t id, const char *host, uint16_t port, bool tls)
{
    cell_err_t err;

    if (tls)
    {
        err = cell_sim7600_tls_open(id, host, port);
    }
#if (CELL_USE_UDP != 0)
    else if (cell.priv.tcp[id].udp)
    {
        err = cell_sim7600_udp_open(id, host, port);
    }
#endif
    else
    {
        err = cell_send("+CIPOPEN:", CELL_CONNECT_MS, "AT+CIPOPEN=%u,\"TCP\",\"%s\",%u",
                        cell.priv.tcp[id].session, host, port);
        err = cell_reason(err, "+CIPOPEN:", 1U);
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
    uint8_t    session = cell.priv.tcp[id].session;
    const char *peer   = "";
    cell_err_t err;
    int32_t    count;

#if (CELL_USE_UDP != 0)
    if (to != NULL)
    {
        (void)snprintf(cell_sim7600_peer[id], sizeof(cell_sim7600_peer[id]), ",\"%s\",%u", to->address,
                       to->port);
    }

    peer = cell.priv.tcp[id].udp ? cell_sim7600_peer[id] : peer;
#else
    (void)to;
#endif

    if (cell.priv.tcp[id].tls)
    {
        err = cell_send_data(data, *len, "+CCHSEND:", CELL_SEND_MS, "AT+CCHSEND=%u,%u",
                             session - CELL_TCP_TLS, *len);
        err = cell_reason(err, "+CCHSEND:", 1U);
    }
    else
    {
        err = cell_send_data(data, *len, "+CIPSEND:", CELL_SEND_MS, "AT+CIPSEND=%u,%u%s", session, *len,
                             peer);

        /* +CIPSEND: 0,1460,1460 has what was asked, then what was taken. That can be less. */
        count = cell_int(cell_find("+CIPSEND:"), 2U);
        err   = ((err == CELL_ERR_NONE) && (count < 0)) ? CELL_ERR_CLOSED : err;
        *len  = ((count >= 0) && (count < (int32_t)*len)) ? (uint16_t)count : *len;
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
    uint8_t    session = cell.priv.tcp[id].session;
    cell_err_t err;

    /* How many there are first, as to read none is an error here. */
    if (cell.priv.tcp[id].tls)
    {
        session -= CELL_TCP_TLS;
        err      = cell_send("OK", CELL_ANSWER_MS, "AT+CCHRECV?");

        if ((err == CELL_ERR_NONE) && (cell_int(cell_find("+CCHRECV: LEN"), 1U + session) > 0))
        {
            err = cell_send("+CCHRECV: <id>,<err>", CELL_ANSWER_MS, "AT+CCHRECV=%u,%u", session, size);
        }
    }
    else
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CIPRXGET=4,%u", session);

        if ((err == CELL_ERR_NONE) && (cell_int(cell_find("+CIPRXGET: 4"), 2U) > 0))
        {
            err = cell_send("OK", CELL_ANSWER_MS, "AT+CIPRXGET=2,%u,%u", session, size);
        }
    }

    return err;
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
    uint8_t session = cell.priv.tcp[id].session;

    return cell.priv.tcp[id].tls
               ? cell_send("+CCHCLOSE:", CELL_SEND_MS, "AT+CCHCLOSE=%u", session - CELL_TCP_TLS)
               : cell_send("+CIPCLOSE:", CELL_SEND_MS, "AT+CIPCLOSE=%u", session);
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
    /* It may do so already, as when the STM32 alone has restarted. It says no when it does not. */
    cell_err_t err = cell_send("+SERVERSTOP:", CELL_ANSWER_MS, "AT+SERVERSTOP=0");

    err = cell_reason(err, "+SERVERSTOP:", 1U);

    if (port != 0U)
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+SERVERSTART=%u,0", port);
        err = cell_reason(err, "+CIPERROR:", 0U);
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
    return cell_send_data(certificate, len, "OK", CELL_FILE_MS, "AT+CCERTDOWN=\"%s\",%u",
                          CELL_SIM7600_TRUST, len);
}
#endif

#if (CELL_USE_FILE != 0)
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
    return cell_send_data(data, len, "OK", CELL_FILE_MS, "AT+CFTRANRX=\"%s%s\",%u", CELL_FOLDER, name,
                          len);
}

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
    cell_err_t err = cell_send("+CFTRANTX: 0", CELL_FILE_MS, "AT+CFTRANTX=\"%s%s\",%lu,%u", CELL_FOLDER,
                               name, (unsigned long)offset, size);

    if (err == CELL_ERR_NONE)
    {
        /* Some firmware says OK before the bytes and once more behind them. The next command would take
           that one for its own. */
        (void)cell_run(NULL, NULL, 0U, "OK", NULL, 0U, CELL_SIM7600_LATE_MS);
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
    cell_err_t err;

    (void)cell_send("OK", CELL_FILE_MS, "AT+FSCD=%s", CELL_DRIVE);

    err   = cell_send("+FSATTRI:", CELL_FILE_MS, "AT+FSATTRI=%s", name);
    *size = (uint32_t)cell_int(cell_find("+FSATTRI:"), 0U);

    return err;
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
    (void)cell_send("OK", CELL_FILE_MS, "AT+FSCD=%s", CELL_DRIVE);

    return cell_send("OK", CELL_FILE_MS, "AT+FSDEL=%s", name);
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
    return cell_send("OK", CELL_ANSWER_MS, "AT+CREC=%d,\"%s%s\"", call ? 2 : 1, CELL_FOLDER, name);
}

/*****************************************************************************************************/
/**
 * @brief Play a file.
 *
 * @param[in] name  The file.
 * @param[in] call  true for the other end of a call, false for the speaker.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_play(const char *name, bool call)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+CCMXPLAY=\"%s%s\",%d,0", CELL_FOLDER, name, call ? 1 : 0);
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
    return cell_send("OK", CELL_ANSWER_MS, "%s", recording ? "AT+CREC=0" : "AT+CCMXSTOP");
}
#endif

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

#if (CELL_USE_UDP != 0)
/*****************************************************************************************************/
/**
 * @brief Get ready to exchange packets with a server.
 *
 * @param[in] id    The connection.
 * @param[in] host  The server, NULL for packets from anybody.
 * @param[in] port  Its port, or ours.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the name is not known, or another CELL_ERR_ value.
 */
static cell_err_t cell_sim7600_udp_open(uint8_t id, const char *host, uint16_t port)
{
    char       found[16];
    const char *address = (host != NULL) ? host : "";
    size_t     len      = strspn(address, "0123456789.");
    uint8_t    session  = cell.priv.tcp[id].session;
    cell_err_t err      = CELL_ERR_NONE;

    if ((address[len] != '\0') || (len >= sizeof(found)))
    {
        /* Not an address, and a packet needs one. */
        err     = cell_send("+CDNSGIP:", CELL_CONNECT_MS, "AT+CDNSGIP=\"%s\"", host);
        err     = cell_reason(err, "+CDNSGIP: 0", 1U);
        address = found;
        cell_text(cell_find("+CDNSGIP:"), 2U, found, sizeof(found));
    }

    if (err == CELL_ERR_NONE)
    {
        (void)snprintf(cell_sim7600_peer[id], sizeof(cell_sim7600_peer[id]), ",\"%s\",%u", address,
                       port);

        /* The port is ours. Packets from anybody come in there. */
        err = cell_send("+CIPOPEN:", CELL_CONNECT_MS, "AT+CIPOPEN=%u,\"UDP\",,,%u", session,
                        (host != NULL) ? (unsigned)(CELL_SIM7600_UDP_PORT + id) : (unsigned)port);
        err = cell_reason(err, "+CIPOPEN:", 1U);
    }

    return err;
}
#endif

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Open an encrypted connection.
 *
 * @param[in] id    The connection.
 * @param[in] host  The server.
 * @param[in] port  Its port.
 * @return CELL_ERR_NONE, CELL_ERR_BUSY when both are in use, or another CELL_ERR_ value.
 */
static cell_err_t cell_sim7600_tls_open(uint8_t id, const char *host, uint16_t port)
{
    cell_err_t err     = CELL_ERR_BUSY;
    uint8_t    session = 0U;

    while ((session < CELL_SIM7600_TLS_COUNT) && cell_sim7600_tls_used(session))
    {
        session++;
    }

    if (session < CELL_SIM7600_TLS_COUNT)
    {
        cell.priv.tcp[id].session = CELL_TCP_TLS + session;

        /* Started once, with bytes kept until asked for and a word on how each send went. It refuses
           when it runs already. */
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CCHSET=1,1");
        (void)cell_send("+CCHSTART:", CELL_NET_MS, "AT+CCHSTART");

        /* Any version of TLS, whatever the clock says, and with the server's name for a machine that has
           more than one. */
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CSSLCFG=\"sslversion\",0,4");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CSSLCFG=\"ignorelocaltime\",0,1");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CSSLCFG=\"enableSNI\",0,1");

        /* These two have to work, or nobody would be checked. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CSSLCFG=\"authmode\",0,%d",
                        cell.priv.tls_check ? 1 : 0);

        if ((err == CELL_ERR_NONE) && cell.priv.tls_check)
        {
            err = cell_send("OK", CELL_ANSWER_MS, "AT+CSSLCFG=\"cacert\",0,\"%s\"", CELL_SIM7600_TRUST);
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_send("OK", CELL_ANSWER_MS, "AT+CCHSSLCFG=%u,0", session);
        }

        if (err == CELL_ERR_NONE)
        {
            err = cell_send("+CCHOPEN:", CELL_CONNECT_MS, "AT+CCHOPEN=%u,\"%s\",%u,2", session, host,
                            port);
            err = cell_reason(err, "+CCHOPEN:", 1U);
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief See whether an encrypted connection is in use.
 *
 * @param[in] session  Its number.
 * @return true when it is.
 */
static bool cell_sim7600_tls_used(uint8_t session)
{
    bool     used = false;
    uint32_t i;

    for (i = 0U; i < CELL_TCP_COUNT; i++)
    {
        used = used || (cell.priv.tcp[i].open &&
                        (cell.priv.tcp[i].session == (CELL_TCP_TLS + session)));
    }

    return used;
}

/*****************************************************************************************************/
/**
 * @brief Event: bytes have come for a connection.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +CIPRXGET: 1,0
 */
static void cell_sim7600_on_bytes(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark(cell_int(message->line, 1U), false);
}

/*****************************************************************************************************/
/**
 * @brief Event: a connection is over.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +IPCLOSE: 0,1
 */
static void cell_sim7600_on_closed(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark(cell_int(message->line, 0U), true);
}

/*****************************************************************************************************/
/**
 * @brief Event: a client has connected.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with its number first: +CLIENT: 0,0,10.7.76.34:57202
 */
static void cell_sim7600_on_client(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_came(cell_int(message->line, 0U), cell_value(message->line, 2U));
}

/*****************************************************************************************************/
/**
 * @brief Event: bytes have come for an encrypted connection.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +CCHEVENT: 0,RECV EVENT
 */
static void cell_sim7600_on_tls_bytes(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark((int32_t)CELL_TCP_TLS + cell_int(message->line, 0U), false);
}

/*****************************************************************************************************/
/**
 * @brief Event: an encrypted connection is over.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +CCH_PEER_CLOSED: 0
 */
static void cell_sim7600_on_tls_closed(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark((int32_t)CELL_TCP_TLS + cell_int(message->line, 0U), true);
}
#endif

#if (CELL_USE_CALL != 0)
/*****************************************************************************************************/
/**
 * @brief Event: a key was pressed at the other end of a call.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +RXDTMF: 5
 */
static void cell_sim7600_on_key(atc_t *handle, const atc_message_t *message)
{
    char key[2];

    (void)handle;

    cell_text(message->line, 0U, key, sizeof(key));
    cell_call_key(key[0]);
}
#endif

#endif /* CELL_MODULE */
