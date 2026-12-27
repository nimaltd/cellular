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

/* Bluetooth: what it is wanted for among all it can do, the time it takes to go on or off, and the most
   bytes that fit into a command. */
#define CELL_QUECTEL_BT_SPP     4
#define CELL_QUECTEL_BT_PHONE   ((CELL_USE_BT_PHONE != 0) ? 8 : 0)
#define CELL_QUECTEL_BT_MUSIC   ((CELL_USE_BT_MUSIC != 0) ? 16 : 0)
#define CELL_QUECTEL_BT_MS      15000U
#define CELL_QUECTEL_BT_PIECE   200U

/* The volume of music, and how much of it is one step. A phone has 16 of them. */
#define CELL_QUECTEL_BT_LOUD    127
#define CELL_QUECTEL_BT_STEP    8

/* BLE: what it is among all that Bluetooth can do, and three UUIDs as this module writes them: where one
   asks to be told a value, and where the next characteristic or the next service begins. */
#define CELL_QUECTEL_BLE_SERVER 1
#define CELL_QUECTEL_BLE_CLIENT 2
#define CELL_QUECTEL_BLE_NOTIFY 10498
#define CELL_QUECTEL_BLE_CHAR   10243
#define CELL_QUECTEL_BLE_NEXT   10240

/* How far behind a value the place to ask for it may be. */
#define CELL_QUECTEL_BLE_BEHIND 4U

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
#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)
static cell_err_t cell_quectel_bt_up(bool spp, bool gatt);
static void       cell_quectel_bt_plain(char *out, const char *address);
#endif
#if (CELL_USE_BT != 0)
static void       cell_quectel_on_found(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_scanned(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_linked(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_unlinked(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_text(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_BT_PHONE != 0)
static cell_err_t cell_quectel_bt_phone(const char *command, int what);
static void       cell_quectel_bt_call(void);
static void       cell_quectel_on_phone(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_phone_gone(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_phone_call(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_BT_MUSIC != 0)
static cell_err_t cell_quectel_bt_step(int32_t step);
static void       cell_quectel_on_music(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_sound(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_BLE != 0)
static cell_err_t cell_quectel_ble_serve(void);
static void       cell_quectel_ble_place(const cell_ble_row_t *row, uint32_t *service, uint32_t *number);
static void       cell_quectel_ble_turn(char *out, const char *uuid);
static void       cell_quectel_ble_uuid(char *out, const char *uuid);
static void       cell_quectel_on_ble_link(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_unlink(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_state(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_read(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_write(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_seen(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_found(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_descriptor(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_refused(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_done(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_value(atc_t *handle, const atc_message_t *message);
static void       cell_quectel_on_ble_told(atc_t *handle, const atc_message_t *message);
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
#if (CELL_USE_BT != 0)
    {"+QBTINQUIRY: \"<address>\",", cell_quectel_on_found},
    {"+QBTINQSTATE:", cell_quectel_on_scanned},
    {"+QBTSPPSCON:", cell_quectel_on_linked},
    {"+QBTSPPSDCON:", cell_quectel_on_unlinked},
    {"+QBTSPPREVDATA:", cell_quectel_on_text},
#endif
#if (CELL_USE_BT_PHONE != 0)
    {"+QBTHFPSCON:", cell_quectel_on_phone},
    {"+QBTHFPSDCON:", cell_quectel_on_phone_gone},
    {"+QBTHFPCALL: 0,", cell_quectel_on_phone_call},
    {"+QBTHFPCALL: 1,", cell_quectel_on_phone_call},
    {"+QBTHFPCALS:", cell_quectel_on_phone_call},
    {"+QBTHFPCALH:", cell_quectel_on_phone_call},
#endif
#if (CELL_USE_BT_MUSIC != 0)
    {"+QBTA2DPSCON:", cell_quectel_on_music},
    {"+QBTA2DPSDCON:", cell_quectel_on_music},
    {"+QBTA2DPAUDIOSTART:", cell_quectel_on_sound},
    {"+QBTA2DPAUDIOSTOPPED:", cell_quectel_on_sound},
#endif
#if (CELL_USE_BLE != 0)
    {"+QBTGATSCON:", cell_quectel_on_ble_link},
    {"+QBTGATSDCON:", cell_quectel_on_ble_unlink},
    {"+QBTLESTATE:", cell_quectel_on_ble_state},
    {"+QBTGATRDDATAIND:", cell_quectel_on_ble_read},
    {"+QBTLEVALDATA:", cell_quectel_on_ble_write},
    {"+QBTSCANDATAIND:", cell_quectel_on_ble_seen},
    {"+QBTCHARDATA:", cell_quectel_on_ble_found},
    {"+QBTDESCDATA:", cell_quectel_on_ble_descriptor},
    {"+QBTATTERR:", cell_quectel_on_ble_refused},
    {"+QBTGATWRCHAR:", cell_quectel_on_ble_done},
    {"+QBTGATWRCHARNORSP:", cell_quectel_on_ble_done},
    {"+QBTGATWRDESC:", cell_quectel_on_ble_done},
    {"+QBTGATRDCHAR:", cell_quectel_on_ble_value},
    {"+QBTGATNOD:", cell_quectel_on_ble_told},
    {"+QBTGATIND:", cell_quectel_on_ble_told},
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

#if (CELL_USE_BT != 0)
/*****************************************************************************************************/
/**
 * @brief Turn Bluetooth on with cell.priv.bt_name.
 *
 * @return CELL_ERR_NONE, CELL_ERR_UNSUPPORTED for a module without it, and for a PIN, or another CELL_ERR_
 *         value.
 */
cell_err_t cell_module_bt_on(void)
{
    /* It has no PIN of its own. To go on without one would let in who should not. */
    return (cell.priv.bt_pin[0] == '\0') ? cell_quectel_bt_up(true, CELL_BLE_READY) : CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Turn it off.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_off(void)
{
    return cell_quectel_bt_up(false, CELL_BLE_READY);
}

/*****************************************************************************************************/
/**
 * @brief Begin to look for devices, or stop.
 *
 * @param[in] on  true to begin.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_scan(bool on)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+QBTINQUIRY=%d", on ? 1 : 0);
}

/*****************************************************************************************************/
/**
 * @brief Begin to connect to cell.priv.bt_target. It pairs by itself.
 *
 * @param[in] kind  One of CELL_BT_LINK and those below it.
 * @return CELL_ERR_NONE when it is on its way, CELL_ERR_UNSUPPORTED for a PIN, and for a kind that only the
 *         other end can connect or that it does not have, or another CELL_ERR_ value.
 */
cell_err_t cell_module_bt_connect(uint8_t kind)
{
    char       address[CELL_BT_ADDRESS_SIZE];
    cell_err_t err = CELL_ERR_UNSUPPORTED;

    if ((cell.priv.bt_key[0] == '\0') && ((kind == CELL_BT_LINK) || (kind == CELL_BT_PHONE)))
    {
        cell_quectel_bt_plain(address, cell.priv.bt_target);
        cell.priv.bt_waits = kind;

        err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBT%sCONN=\"%s\"",
                        (kind == CELL_BT_LINK) ? "SPP" : "HFP", address);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Close the connection of that kind.
 *
 * @param[in] kind  One of CELL_BT_LINK and those below it.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_disconnect(uint8_t kind)
{
    char       address[CELL_BT_ADDRESS_SIZE];
    cell_err_t err;

    switch (kind)
    {
#if (CELL_USE_BT_PHONE != 0)
        case CELL_BT_PHONE:
            cell_quectel_bt_plain(address, cell.data.bt_phone_address);
            err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTHFPDISCONN=\"%s\"", address);
            break;
#endif

#if (CELL_USE_BT_MUSIC != 0)
        case CELL_BT_MUSIC:
            cell_quectel_bt_plain(address, cell.data.bt_music_address);
            err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTA2DPDISCONN=\"%s\"", address);
            break;
#endif

        default:
            (void)address;
            err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTSPPDISCONN");
            break;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send some text.
 *
 * @param[in]     data  The text.
 * @param[in,out] len   Its length, then how much of it went.
 * @return CELL_ERR_NONE, CELL_ERR_INVALID for what cannot stand between quotes, or another CELL_ERR_
 *         value.
 */
cell_err_t cell_module_bt_send(const void *data, uint16_t *len)
{
    const uint8_t *bytes = data;
    bool          good   = true;
    uint16_t      i;

    /* All of it before the first piece goes, so there is no half. */
    for (i = 0U; i < *len; i++)
    {
        good = good && (bytes[i] >= (uint8_t)' ') && (bytes[i] != (uint8_t)'"');
    }

    *len = (*len < CELL_QUECTEL_BT_PIECE) ? *len : (uint16_t)CELL_QUECTEL_BT_PIECE;

    return good ? cell_send("OK", CELL_SEND_MS, "AT+QBTSPPSENDDATA=\"%.*s\"", (int)*len, (const char *)data)
                : CELL_ERR_INVALID;
}

/*****************************************************************************************************/
/**
 * @brief Forget every device that has paired.
 *
 * @return CELL_ERR_UNSUPPORTED, as it has no command for that.
 */
cell_err_t cell_module_bt_forget(void)
{
    return CELL_ERR_UNSUPPORTED;
}

/*****************************************************************************************************/
/**
 * @brief Answer what the module wants to know. It never asks.
 *
 * @param[in] what  Nothing.
 */
void cell_module_bt_answer(uint8_t what)
{
    (void)what;
}
#endif

#if (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief Call a number with the phone.
 *
 * @param[in] number  The number, NULL for the last one.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_dial(const char *number)
{
    char address[CELL_BT_ADDRESS_SIZE];

    cell_quectel_bt_plain(address, cell.data.bt_phone_address);

    return (number != NULL) ? cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTHFPDIAL=0,\"%s\",\"%s\"", address, number)
                            : cell_quectel_bt_phone("DIAL", 1);
}

/*****************************************************************************************************/
/**
 * @brief Answer the phone's call.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_answer(void)
{
    return cell_quectel_bt_phone("CALL", 1);
}

/*****************************************************************************************************/
/**
 * @brief End it, or refuse it.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_end(void)
{
    return cell_quectel_bt_phone("CALL", (cell.data.bt_call == CELL_CALL_INCOMING) ? 0 : 2);
}

/*****************************************************************************************************/
/**
 * @brief Say how loud it is here.
 *
 * @param[in] volume  0 to 15, and this module has no 0.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_volume(uint8_t volume)
{
    return cell_quectel_bt_phone("VOL", (volume > 0U) ? volume : 1);
}
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*****************************************************************************************************/
/**
 * @brief Let the phone do something with its music.
 *
 * @param[in] what  What.
 * @return CELL_ERR_NONE, CELL_ERR_UNSUPPORTED for a pause, or another CELL_ERR_ value.
 */
cell_err_t cell_module_bt_music(cell_bt_music_t what)
{
    cell_err_t err;

    switch (what)
    {
        case CELL_BT_MUSIC_STOP:
            err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTAVRCPCTRL=0");
            break;

        case CELL_BT_MUSIC_PLAY:
            err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTAVRCPCTRL=1");
            break;

        case CELL_BT_MUSIC_BACK:
            err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTAVRCPCTRL=2");
            break;

        case CELL_BT_MUSIC_NEXT:
            err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTAVRCPCTRL=3");
            break;

        case CELL_BT_MUSIC_LOUDER:
            err = cell_quectel_bt_step(CELL_QUECTEL_BT_STEP);
            break;

        case CELL_BT_MUSIC_QUIETER:
            err = cell_quectel_bt_step(-CELL_QUECTEL_BT_STEP);
            break;

        default:
            err = CELL_ERR_UNSUPPORTED;
            break;
    }

    return err;
}
#endif

#if (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief Turn BLE on with cell.priv.ble_name, and with the services when it is not a client.
 *
 * @return CELL_ERR_NONE, CELL_ERR_UNSUPPORTED for a module without it, or another CELL_ERR_ value.
 */
cell_err_t cell_module_ble_on(void)
{
    return cell_quectel_bt_up(CELL_BT_READY, true);
}

/*****************************************************************************************************/
/**
 * @brief Turn it off.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_off(void)
{
    return cell_quectel_bt_up(CELL_BT_READY, false);
}

/*****************************************************************************************************/
/**
 * @brief Begin to look for devices, or stop.
 *
 * @param[in] on  true to begin.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_scan(bool on)
{
    /* Active, as many devices only say their name when they are asked: every 60 ms for 30 ms. */
    cell_err_t err = on ? cell_send("OK", CELL_ANSWER_MS, "AT+QBTSCANPARA=1,96,48,0,0") : CELL_ERR_NONE;

    return (err == CELL_ERR_NONE) ? cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATSCAN=%d", on ? 1 : 0) : err;
}

/*****************************************************************************************************/
/**
 * @brief Begin to connect to cell.priv.bt_target.
 *
 * @return CELL_ERR_NONE when it is on its way, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_connect(void)
{
    char address[CELL_BT_ADDRESS_SIZE];

    /* The search has said which kind of address it is. */
    cell_quectel_bt_plain(address, cell.priv.bt_target);

    return cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATCONN=1,%u,\"%s\"", cell.priv.bt_id, address);
}

/*****************************************************************************************************/
/**
 * @brief Find the numbers of all characteristics in the device that is connected. Each is an event.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_find(void)
{
    cell_ble_char_t *one;
    cell_err_t      err;
    uint8_t         i;

    /* Those of all services, until the other device says that there are no more. */
    cell_ble_expect();
    err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATCHAR=%u,1,65535", cell.priv.ble_link);
    err = (err == CELL_ERR_NONE) ? cell_bt_until(CELL_QUECTEL_BT_MS) : err;

    for (i = 0U; (i < cell.priv.ble_count) && (err == CELL_ERR_NONE); i++)
    {
        one = &cell.priv.ble_chars[i];

        if ((one->handle != CELL_BLE_NONE) && ((one->row->what & (CELL_BLE_NOTIFY | CELL_BLE_INDICATE)) != 0U))
        {
            cell_ble_expect();
            cell.priv.ble_handle = one->handle;
            err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATDESC=%u,%u,%u", cell.priv.ble_link,
                            one->handle + 1U, one->handle + CELL_QUECTEL_BLE_BEHIND);
            err = (err == CELL_ERR_NONE) ? cell_bt_until(CELL_QUECTEL_BT_MS) : err;
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Ask the other device to tell the values of a characteristic.
 *
 * @param[in] one  The characteristic.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_listen(const cell_ble_char_t *one)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATWRDESC=%u,%u,2,\"%s\"", cell.priv.ble_link, one->notify,
                     ((one->row->what & CELL_BLE_NOTIFY) != 0U) ? "0100" : "0200");
}

/*****************************************************************************************************/
/**
 * @brief Close the connection.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_disconnect(void)
{
    /* It has no command to give up on one that is not there yet. */
    return cell.data.ble ? cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATDISCONN=%u", cell.priv.ble_link)
                         : CELL_ERR_NONE;
}

/*****************************************************************************************************/
/**
 * @brief Take the new value of a characteristic of ours, and tell it to whoever is connected.
 *
 * @param[in] one  The characteristic.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when it did not go out, or another CELL_ERR_ value.
 */
cell_err_t cell_module_ble_tell(const cell_ble_char_t *one)
{
    bool       notify = ((one->row->what & CELL_BLE_NOTIFY) != 0U);
    uint32_t   service;
    uint32_t   number;
    cell_err_t err;

    /* All of its room, as what a shorter one leaves would stay from the value before. */
    cell_quectel_ble_place(one->row, &service, &number);
    err = cell_ble_send(one->data, CELL_BLE_VALUE, "\"", "AT+QBTGATCHSCV=%lu,%lu,%u,\"",
                        (unsigned long)service, (unsigned long)number, CELL_BLE_VALUE);

    if ((err == CELL_ERR_NONE) && cell.data.ble &&
        (notify || ((one->row->what & CELL_BLE_INDICATE) != 0U)))
    {
        err = cell_ble_send(one->data, one->len, "\"", "AT+%s=0,%u,%u,%u,\"",
                            notify ? "QBTGATSNOD" : "QBTGATSIND", cell.priv.ble_link, one->handle, one->len);
        err = (err == CELL_ERR_ERROR) ? CELL_ERR_REFUSED : err;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Write a characteristic of the other device.
 *
 * @param[in] one   The characteristic.
 * @param[in] data  The bytes.
 * @param[in] len   How many.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_write(const cell_ble_char_t *one, const void *data, uint16_t len)
{
    bool sure = ((one->row->what & CELL_BLE_WRITE) != 0U);

    return cell_ble_send(data, len, sure ? "\",0,0" : "\"", "AT+%s=%u,%u,%u,\"",
                         sure ? "QBTWRCHAR" : "QBTWRCHARNORSP", cell.priv.ble_link, one->handle, len);
}

/*****************************************************************************************************/
/**
 * @brief Ask for the value of one. It is an event.
 *
 * @param[in] one  The characteristic.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_ble_read(const cell_ble_char_t *one)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+QBTRDCHARHAND=%u,%u,0,0", cell.priv.ble_link, one->handle);
}

/*****************************************************************************************************/
/**
 * @brief Answer what the module wants to know. It answers those who read or write by itself.
 *
 * @param[in] what  CELL_BLE_ASKS_AGAIN.
 */
void cell_module_ble_answer(uint8_t what)
{
    if (what == CELL_BLE_ASKS_AGAIN)
    {
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+QBTADV=1");
    }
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

#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief Turn on what is needed of Bluetooth. Both kinds share one switch here, so one that is on already
 *        begins anew with the other.
 *
 * @param[in] spp   true for the serial port, and what else is wanted besides it.
 * @param[in] gatt  true for BLE.
 * @return CELL_ERR_NONE, CELL_ERR_UNSUPPORTED for a module without it, or another CELL_ERR_ value.
 */
static cell_err_t cell_quectel_bt_up(bool spp, bool gatt)
{
    const char *name = "";
    int        what  = 0;
    cell_err_t err;

    /* Only EC200U, EC600U and EG915U know the command, and only those ordered with Bluetooth. */
    err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTPWR?");
    err = (err == CELL_ERR_ERROR) ? CELL_ERR_UNSUPPORTED : err;

    if ((err == CELL_ERR_NONE) && (cell_int(cell_find("+QBTPWR:"), 0U) != 0))
    {
        err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTPWR=0");
    }

    /* Whoever was connected is gone. The two share the name as well. */
#if (CELL_USE_BLE != 0)
    cell_ble_unlinked();
    cell.priv.ble_asks = 0U;
    name               = cell.priv.ble_name;
    what              += !gatt ? 0 : (cell.priv.ble_client ? CELL_QUECTEL_BLE_CLIENT : CELL_QUECTEL_BLE_SERVER);
#endif
#if (CELL_USE_BT != 0)
    cell_bt_alone();
    name  = spp ? cell.priv.bt_name : name;
    what += spp ? (CELL_QUECTEL_BT_SPP + CELL_QUECTEL_BT_PHONE + CELL_QUECTEL_BT_MUSIC) : 0;
#endif

    if ((err == CELL_ERR_NONE) && (what != 0))
    {
        err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTPWR=%d", what);
    }

    if ((err == CELL_ERR_NONE) && (what != 0))
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTNAME=0,\"%s\"", name);
    }

    if ((err == CELL_ERR_NONE) && spp)
    {
        /* Others can find it, and connect. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTSCANMODE=3");
    }

    /* When it did not work, the other kind is off too, and is tried again by itself. */
#if (CELL_USE_BLE != 0)
    if ((err == CELL_ERR_NONE) && gatt && !cell.priv.ble_client)
    {
        err = cell_quectel_ble_serve();
    }

    cell.priv.ble_ready = gatt && (err == CELL_ERR_NONE);
#else
    (void)gatt;
#endif
#if (CELL_USE_BT != 0)
    cell.priv.bt_ready = spp && (err == CELL_ERR_NONE);
#endif

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Write an address as this module wants it: 001a7dda7110
 *
 * @param[out] out      CELL_BT_ADDRESS_SIZE bytes.
 * @param[in]  address  The address, as cell_bt_address() makes it.
 */
static void cell_quectel_bt_plain(char *out, const char *address)
{
    (void)snprintf(out, CELL_BT_ADDRESS_SIZE, "%02x%02x%02x%02x%02x%02x", cell_hex(&address[0]),
                   cell_hex(&address[3]), cell_hex(&address[6]), cell_hex(&address[9]), cell_hex(&address[12]),
                   cell_hex(&address[15]));
}
#endif

#if (CELL_USE_BT != 0)
/*****************************************************************************************************/
/**
 * @brief Event: a device was found.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTINQUIRY: "001a7dda7110",50,My phone
 */
static void cell_quectel_on_found(atc_t *handle, const atc_message_t *message)
{
    const char *name = cell_value(message->line, 2U);
    char       address[CELL_BT_ADDRESS_SIZE];

    (void)handle;

    if (cell_bt_address(address, cell_value(message->line, 0U)))
    {
        cell_bt_found(address, 0U, name, strlen(name));
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a search has begun, or is over.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with a 0 for the end: +QBTINQSTATE: 0
 */
static void cell_quectel_on_scanned(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    if (cell_int(message->line, 0U) == 0)
    {
        cell_bt_done(CELL_BT_SCAN);
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a connection is there.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTSPPSCON: "001a7dda7110"
 */
static void cell_quectel_on_linked(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_bt_linked(cell_value(message->line, 0U), true);
}

/*****************************************************************************************************/
/**
 * @brief Event: a connection is over.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTSPPSDCON: "001a7dda7110"
 */
static void cell_quectel_on_unlinked(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_bt_unlinked();
}

/*****************************************************************************************************/
/**
 * @brief Event: text has come.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, which does not say how long the text is: +QBTSPPREVDATA: "Hello"
 */
static void cell_quectel_on_text(atc_t *handle, const atc_message_t *message)
{
    const char *text = cell_value(message->line, 0U);
    const char *end;

    (void)handle;

    text = &text[(*text == '"') ? 1 : 0];
    end  = strrchr(text, '"');

    if (end != NULL)
    {
        cell_bt_put(text, (size_t)(end - text));
    }
    else
    {
        /* shortcut: a line end in the text ends the line of the module as well. What came behind it in the
           same packet is lost, until a module says how long the text is. */
        cell_bt_put(text, strlen(text));
        cell_bt_put("\n", 1U);
    }
}
#endif

#if (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief Send a command for the phone that is connected.
 *
 * @param[in] command  Its last letters.
 * @param[in] what     The number in it.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_quectel_bt_phone(const char *command, int what)
{
    char address[CELL_BT_ADDRESS_SIZE];

    cell_quectel_bt_plain(address, cell.data.bt_phone_address);

    return cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTHFP%s=%d,\"%s\"", command, what, address);
}

/*****************************************************************************************************/
/**
 * @brief Say how the phone's call goes, from the three things it has said of it.
 */
static void cell_quectel_bt_call(void)
{
    const uint8_t *says = cell.priv.bt_phone_says;
    cell_call_t   call;

    if (says[0] != 0U)
    {
        /* 2 is one on hold, and nobody to talk to. */
        call = (says[2] == 2U) ? CELL_CALL_HELD : CELL_CALL_ACTIVE;
    }
    else
    {
        switch (says[1])
        {
            case 1U:
                call = CELL_CALL_INCOMING;
                break;

            case 2U:
                call = CELL_CALL_DIALING;
                break;

            case 3U:
                call = CELL_CALL_RINGING;
                break;

            default:
                call = CELL_CALL_NONE;
                break;
        }
    }

    if (cell.data.bt_phone)
    {
        if ((cell.data.bt_call == CELL_CALL_NONE) && (call != CELL_CALL_NONE))
        {
            /* It never says who it is. What is there is from the last one. */
            cell.data.bt_number[0] = '\0';
        }

        cell.data.bt_call = call;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a phone is there, for its calls.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTHFPSCON: "001a7dda7110"
 */
static void cell_quectel_on_phone(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    /* It has said how its call goes before this. */
    cell_bt_phone_linked(cell_value(message->line, 0U));
    cell_quectel_bt_call();
}

/*****************************************************************************************************/
/**
 * @brief Event: it is gone.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTHFPSDCON: "001a7dda7110"
 */
static void cell_quectel_on_phone_gone(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_bt_phone_unlinked();
}

/*****************************************************************************************************/
/**
 * @brief Event: something about its call.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTHFPCALL: 1,"001a7dda7110", or CALS for one that begins, or CALH for
 *                         one on hold.
 */
static void cell_quectel_on_phone_call(atc_t *handle, const atc_message_t *message)
{
    char    letter = message->line[strcspn(message->line, ":") - 1U];
    uint8_t which  = (letter == 'S') ? 1U : 2U;

    (void)handle;

    cell.priv.bt_phone_says[(letter == 'L') ? 0U : which] = (uint8_t)cell_int(message->line, 0U);
    cell_quectel_bt_call();
}
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*****************************************************************************************************/
/**
 * @brief Make the music louder or quieter.
 *
 * @param[in] step  By how much.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_quectel_bt_step(int32_t step)
{
    cell_err_t err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTAVRCPVOL?");
    int32_t    volume;

    if (err == CELL_ERR_NONE)
    {
        volume = cell_int(cell_find("+QBTAVRCPVOL:"), 0U) + step;
        volume = (volume < 0) ? 0 : volume;
        volume = (volume > CELL_QUECTEL_BT_LOUD) ? CELL_QUECTEL_BT_LOUD : volume;

        err = cell_send("OK", CELL_QUECTEL_BT_MS, "AT+QBTAVRCPVOL=%d", (int)volume);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Event: a phone is there for its music, or is not any more.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with a 2 for there and a 0 for gone: +QBTA2DPSCON: 2,"001a7dda7110"
 */
static void cell_quectel_on_music(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    switch (cell_int(message->line, 0U))
    {
        case 0:
            cell_bt_music_unlinked();
            break;

        case 2:
            cell_bt_music_linked(cell_value(message->line, 1U));
            break;

        default:
            /* On its way there, or away. */
            break;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: its music begins or ends.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with a 2 while it plays: +QBTA2DPAUDIOSTART: 2,"001a7dda7110"
 */
static void cell_quectel_on_sound(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell.data.bt_playing = (cell_int(message->line, 0U) == 2);
}
#endif

#if (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief Give the module our services, and let others find it.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_quectel_ble_serve(void)
{
    const cell_ble_row_t *row   = cell.priv.ble_rows;
    size_t               length = strlen(cell.priv.ble_name);
    char                 uuid[CELL_BLE_UUID_SIZE + 8U];
    const char           *kind;
    uint32_t             service;
    uint32_t             number;
    uint32_t             may;
    cell_err_t           err;

    /* Every 80 to 100 ms, on all channels, for everybody. */
    err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATADV=1,128,160,0,0,7,0");

    if (err == CELL_ERR_NONE)
    {
        /* It shows that it is BLE only, and its first service. Its name does not fit in here as well, and is
           for those who ask. */
        (void)cell_ble_uuid(uuid, row->uuid);
        kind = (strlen(uuid) == 4U) ? "0303" : "1107";
        cell_quectel_ble_turn(uuid, row->uuid);
        err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTADVDATA=%u,\"020106%s%s\"",
                        (unsigned int)(5U + (strlen(uuid) / 2U)), kind, uuid);
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_ble_send(cell.priv.ble_name, (uint16_t)length, "\"", "AT+QBTADVRSPDATA=%u,\"%02X09",
                            (unsigned int)(length + 2U), (unsigned int)(length + 1U));
    }

    for (; (row->uuid != NULL) && (err == CELL_ERR_NONE); row++)
    {
        cell_quectel_ble_place(row, &service, &number);
        cell_quectel_ble_uuid(uuid, row->uuid);

        if (row->what == CELL_BLE_SERVICE)
        {
            err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATSS=%lu,%s,1", (unsigned long)service, uuid);
        }
        else
        {
            err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATSC=%lu,%lu,%u,%s", (unsigned long)service,
                            (unsigned long)number, row->what, uuid);

            if (err == CELL_ERR_NONE)
            {
                may = ((row->what & CELL_BLE_READ) != 0U) ? 1U : 0U;
                may = ((row->what & (CELL_BLE_WRITE | CELL_BLE_WRITE_FAST)) != 0U) ? (may | 2U) : may;
                err = cell_ble_send(cell_ble_named(row->uuid)->data, CELL_BLE_VALUE, "\"",
                                    "AT+QBTGATSCV=%lu,%lu,%lu,%s,%u,\"", (unsigned long)service,
                                    (unsigned long)number, (unsigned long)may, uuid, CELL_BLE_VALUE);
            }

            if ((err == CELL_ERR_NONE) && ((row->what & (CELL_BLE_NOTIFY | CELL_BLE_INDICATE)) != 0U))
            {
                /* Where the other end says that it wants to be told. */
                err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATSCD=%lu,%lu,3,1,%d,2,\"0000\"",
                                (unsigned long)service, (unsigned long)number, CELL_QUECTEL_BLE_NOTIFY);
            }
        }
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+QBTGATSSC=1,1");
    }

    return (err == CELL_ERR_NONE) ? cell_send("OK", CELL_ANSWER_MS, "AT+QBTADV=1") : err;
}

/*****************************************************************************************************/
/**
 * @brief Find out which numbers a row of our table has in the module.
 *
 * @param[in]  row      The row.
 * @param[out] service  Its service, counted from 0.
 * @param[out] number   Which characteristic of that it is, counted from 0. Nothing for a service.
 */
static void cell_quectel_ble_place(const cell_ble_row_t *row, uint32_t *service, uint32_t *number)
{
    const cell_ble_row_t *next = &cell.priv.ble_rows[1];

    *service = 0U;
    *number  = 0U;

    /* The first row is always a service. */
    for (; next <= row; next++)
    {
        if (next->what == CELL_BLE_SERVICE)
        {
            (*service)++;
            *number = 0U;
        }
        else if (next < row)
        {
            (*number)++;
        }
        else
        {
            /* This one itself does not count. */
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Turn a UUID around. What goes over the air begins with its last byte, and this module takes and
 *        gives the long ones just like that. The note of Quectel does not say so, but its own examples only
 *        make sense in this order.
 *
 * @param[out] out   CELL_BLE_UUID_SIZE bytes: the digits.
 * @param[in]  uuid  The UUID.
 */
static void cell_quectel_ble_turn(char *out, const char *uuid)
{
    char   text[CELL_BLE_UUID_SIZE];
    size_t len;
    size_t i;

    (void)cell_ble_uuid(text, uuid);
    len = strlen(text);

    for (i = 0U; i < len; i += 2U)
    {
        out[i]      = text[len - i - 2U];
        out[i + 1U] = text[len - i - 1U];
    }

    out[len] = '\0';
}

/*****************************************************************************************************/
/**
 * @brief Write a UUID as this module wants it: 1,6159 for a short one, and 0,"..." for a long one.
 *
 * @param[out] out   CELL_BLE_UUID_SIZE + 8 bytes.
 * @param[in]  uuid  The UUID.
 */
static void cell_quectel_ble_uuid(char *out, const char *uuid)
{
    char text[CELL_BLE_UUID_SIZE];

    (void)cell_ble_uuid(text, uuid);

    if (strlen(text) == 4U)
    {
        (void)snprintf(out, CELL_BLE_UUID_SIZE + 8U, "1,%u",
                       ((unsigned int)cell_hex(text) << 8) | cell_hex(&text[2]));
    }
    else
    {
        cell_quectel_ble_turn(text, uuid);
        (void)snprintf(out, CELL_BLE_UUID_SIZE + 8U, "0,\"%s\"", text);
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a connection is there.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTGATSCON: 0,"3af3f58716f9"
 */
static void cell_quectel_on_ble_link(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_ble_linked(cell_value(message->line, 1U), (uint8_t)cell_int(message->line, 0U), true);
}

/*****************************************************************************************************/
/**
 * @brief Event: a connection is over.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTGATSDCON: 0,"3af3f58716f9"
 */
static void cell_quectel_on_ble_unlink(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    if (cell_int(message->line, 0U) == (int32_t)cell.priv.ble_link)
    {
        cell_ble_unlinked();
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: the number of a characteristic of ours, which it has from the first connection on.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with which one it is and its number last:
 *                         +QBTLESTATE: 0,0,"3af3f58716f9",1,18
 */
static void cell_quectel_on_ble_state(atc_t *handle, const atc_message_t *message)
{
    int32_t which = cell_int(message->line, 0U);

    (void)handle;

    if ((which >= 0) && (which < (int32_t)cell.priv.ble_count) && !cell.priv.ble_client)
    {
        cell.priv.ble_chars[which].handle = (uint16_t)cell_int(message->line, 4U);
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a client has read, and has its answer.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTGATRDDATAIND: 0,18,1,"12"
 */
static void cell_quectel_on_ble_read(atc_t *handle, const atc_message_t *message)
{
    /* Nothing to do. But a command that runs meanwhile must not take it for its own answer, which has no
       room for the longest value. */
    (void)handle;
    (void)message;
}

/*****************************************************************************************************/
/**
 * @brief Event: a client has written.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTLEVALDATA: 0,"3af3f58716f9",1,"12"
 */
static void cell_quectel_on_ble_write(atc_t *handle, const atc_message_t *message)
{
    int32_t which = cell_int(message->line, 0U);

    (void)handle;

    if ((which >= 0) && (which < (int32_t)cell.priv.ble_count))
    {
        cell_ble_came(&cell.priv.ble_chars[which], cell_value(message->line, 3U), true);
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a device was seen.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with its name, which kind of address it has, and at the end all it tells:
 *                         +QBTSCANDATAIND: 8910,0,"112233da8045",19,0,"020106050938393130"
 */
static void cell_quectel_on_ble_seen(atc_t *handle, const atc_message_t *message)
{
    char       address[CELL_BT_ADDRESS_SIZE];
    const char *behind = cell_bt_behind(message->line, 0U, address);
    const char *last   = strrchr(message->line, ',');

    (void)handle;

    if ((address[0] != '\0') && (last != NULL))
    {
        /* The kind is one digit, right in front of the address. */
        cell_ble_seen(address, (uint16_t)(behind[-1] - '0'), &last[1]);
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: characteristics of the other device.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with how many, and of each its UUID, two numbers and what it can:
 *                         +QBTCHARDATA: 1,10777,17,18,58
 */
static void cell_quectel_on_ble_found(atc_t *handle, const atc_message_t *message)
{
    int32_t         left  = cell_int(message->line, 0U);
    uint32_t        index = 1U;
    char            uuid[CELL_BLE_UUID_SIZE];
    cell_ble_char_t *one;

    (void)handle;

    for (; left > 0; left--)
    {
        if (cell_ble_uuid(uuid, cell_value(message->line, index)) && (strlen(uuid) > 4U))
        {
            cell_quectel_ble_turn(uuid, uuid);
        }
        else
        {
            /* A short one is a number, and not in hexadecimal. */
            (void)snprintf(uuid, sizeof(uuid), "%04X", (unsigned int)cell_int(message->line, index) & 0xFFFFU);
        }

        /* The first one, should another service have the same. */
        one = cell_ble_named(uuid);

        if ((one != NULL) && (one->handle == CELL_BLE_NONE))
        {
            one->handle = (uint16_t)cell_int(message->line, index + 2U);
        }

        index += 4U;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: what stands behind the value of cell.priv.ble_handle. All of it is in one line.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with how many, and of each its UUID and its number:
 *                         +QBTDESCDATA: 3,10498,23,10243,24,10498,26
 */
static void cell_quectel_on_ble_descriptor(atc_t *handle, const atc_message_t *message)
{
    cell_ble_char_t *one  = cell_ble_handled(cell.priv.ble_handle);
    int32_t         left  = cell_int(message->line, 0U);
    uint32_t        index = 1U;
    int32_t         kind;

    (void)handle;

    for (; (one != NULL) && (left > 0); left--)
    {
        kind = cell_int(message->line, index);

        if (kind == CELL_QUECTEL_BLE_NOTIFY)
        {
            one->notify = (uint16_t)cell_int(message->line, index + 1U);
        }

        if ((kind == CELL_QUECTEL_BLE_NOTIFY) || (kind == CELL_QUECTEL_BLE_CHAR) ||
            (kind == CELL_QUECTEL_BLE_NEXT))
        {
            /* What comes behind it is of the next characteristic. */
            left = 0;
        }

        index += 2U;
    }

    cell_ble_said(true);
}

/*****************************************************************************************************/
/**
 * @brief Event: the other device refuses, or has no more to tell of.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTATTERR: 0x0A
 */
static void cell_quectel_on_ble_refused(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_ble_said(false);
}

/*****************************************************************************************************/
/**
 * @brief Event: something was written to the other device.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with OK or FAILED: +QBTGATWRCHAR: OK
 */
static void cell_quectel_on_ble_done(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_ble_said(strncmp(cell_value(message->line, 0U), "OK", 2U) == 0);
}

/*****************************************************************************************************/
/**
 * @brief Event: the value we asked for.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTGATRDCHAR: 2,"1234"
 */
static void cell_quectel_on_ble_value(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_ble_came(cell_ble_handled(cell.priv.ble_handle), cell_value(message->line, 1U), false);
    cell_ble_said(true);
}

/*****************************************************************************************************/
/**
 * @brief Event: the other device tells a value.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +QBTGATNOD: 18,4,"00110011"
 */
static void cell_quectel_on_ble_told(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_ble_came(cell_ble_handled((uint16_t)cell_int(message->line, 0U)), cell_value(message->line, 2U), true);
}
#endif

#endif /* CELL_MODULE */
