/**
 * @file        cell_sim800.c
 * @brief       What SIM800, SIM800L, SIM800C and their kind do in their own way.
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

#if (CELL_MODULE == CELL_MODULE_SIM800)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The end of what AT+FSREAD gives, a line with OK, and the line end that may be in front of it. */
#define CELL_SIM800_END         6U
#define CELL_SIM800_FRONT       2U

/* The file of cell_tls_trust(). The module takes no other ending. */
#define CELL_SIM800_TRUST       "cell_ca.crt"

/* It has to be told of a server, also for packets from and to anybody. This one is nobody's: the address
   is one for examples, and nothing is ever sent there. */
#define CELL_SIM800_NOBODY      "192.0.2.1"

/* The volume to play with, 0 to 100. */
#define CELL_SIM800_VOLUME      90

/* What its Bluetooth is doing: off, or on with nothing to do. It takes a moment to get there. */
#define CELL_SIM800_BT_OFF      0
#define CELL_SIM800_BT_IDLE     5
#define CELL_SIM800_BT_MS       10000U

/* What a device can be, by the number of its kind in the library, and how the module numbers that. */
#define CELL_SIM800_PLACE(kind) ((kind) - CELL_BT_LINK)
#define CELL_SIM800_BT_PROFILES {4U, 2U, 6U, 1U}

/* The buttons for music, which connect behind the sound. */
#define CELL_SIM800_BT_BUTTONS  "\"AVRCP"

/* The most bytes at a time. */
#define CELL_SIM800_BT_PIECE    1024U

/* The first thing a phone has to send. Without it the module takes what comes for AT commands, and sends
   nothing. */
#define CELL_SIM800_BT_WORD     "SIMCOMSPPFORAPP"

/* What it can ask. */
#define CELL_SIM800_ASKS_CODE   1U      /* Both ends show the same number. Is it so?      */
#define CELL_SIM800_ASKS_PIN    2U      /* The PIN of the other device.                   */
#define CELL_SIM800_ASKS_IN     3U      /* Somebody wants to connect.                     */
#define CELL_SIM800_ASKS_OTHER  4U      /* To something that is not wanted, or taken.     */
#define CELL_SIM800_ASKS_FILE   5U      /* A file wants to come.                          */
#define CELL_SIM800_ASKS_NOT    6U      /* One that has to stay out.                      */

/* Where the sound of a call goes for a headset. */
#define CELL_SIM800_BT_SOUND    5

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

#if (CELL_USE_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief What came of a file so far.
 */
typedef struct
{
    uint32_t size;                     /**< Bytes of the file that are to come.                      */
    uint32_t count;                    /**< Bytes that came, with the OK and what is in front.       */
    uint8_t  first[CELL_SIM800_FRONT]; /**< The first two: a line end, or part of the file.          */
    uint32_t front;                    /**< 2 when they are a line end, known at the end of the file. */

} cell_sim800_file_t;
#endif

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

#if (CELL_USE_FILE != 0)
static cell_sim800_file_t cell_sim800_file;
#endif

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

#if (CELL_USE_UDP != 0)
static cell_err_t cell_sim800_udp(uint8_t number, uint16_t port);
#endif
#if (CELL_USE_TCP != 0)
static void       cell_sim800_on_bytes(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_data(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_closed(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_client(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_CALL != 0)
static void       cell_sim800_on_key(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_FILE != 0)
static void       cell_sim800_on_file(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_BT != 0)
static cell_err_t cell_sim800_bt_until(int32_t state);
static uint8_t    cell_sim800_bt_kind(const char *line);
#if (CELL_USE_BT_PHONE != 0)
static cell_call_t cell_sim800_bt_call(char *number);
#endif
static void       cell_sim800_bt_linked(uint8_t kind, const char *address);
static void       cell_sim800_on_known(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_pairing(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_connecting(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_connected(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_disconnected(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_text(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_BT_MUSIC != 0)
static void       cell_sim800_on_sound(atc_t *handle, const atc_message_t *message);
#endif
#if (CELL_USE_BT_FILE != 0)
static void       cell_sim800_on_push(atc_t *handle, const atc_message_t *message);
static void       cell_sim800_on_pushed(atc_t *handle, const atc_message_t *message);
#endif

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

const atc_event_t cell_module_events[] =
{
    CELL_EVENTS,
    {"Call Ready", cell_on_check},
    {"SMS Ready", cell_on_check},
    {"*PSNWID:", cell_on_check},
    {"*PSUTTZ:", cell_on_check},
    {"+CTZV:", cell_on_check},
    {"DST:", cell_on_check},
    {"+PDP: DEACT", cell_on_offline},
#if (CELL_USE_SMS != 0)
    {"+CMTI:", cell_on_sms},
#endif
#if (CELL_USE_CALL != 0)
    CELL_CALL_EVENTS,
    {"+DTMF:", cell_sim800_on_key},
#endif
#if (CELL_USE_TCP != 0)
    {"+CIPRXGET: 1,<id>", cell_sim800_on_bytes},
    {"+CIPRXGET: 2,<id>,<len>,<rest>", cell_sim800_on_data},
    {"<id>CLOSED", cell_sim800_on_closed},
    {"<id>REMOTE IP:", cell_sim800_on_client},
#endif
#if (CELL_USE_AUDIO != 0)
    {"+CREC: 0", cell_on_played},
#endif
#if (CELL_USE_BT != 0)
    {"P: ", cell_sim800_on_known},
    {"+BTSCAN: 0,", cell_on_bt_found},
    {"+BTSCAN:", cell_on_bt_scanned},
    {"+BTPAIRING:", cell_sim800_on_pairing},
    {"+BTPAIR:", cell_on_bt_paired},
    {"+BTCONNECTING:", cell_sim800_on_connecting},
    {"+BTCONNECT:", cell_sim800_on_connected},
    {"+BTDISCONN:", cell_sim800_on_disconnected},
    {"+BTSPPDATA: <id>,<len>,", cell_sim800_on_text},
#endif
#if (CELL_USE_BT_PHONE != 0)
    {"BTRING", cell_on_bt_phone},
    {"+BTCIND:", cell_on_bt_phone},
    {"+BTCLCCS:", cell_on_bt_phone},
#endif
#if (CELL_USE_BT_MUSIC != 0)
    {"+BTACI:", cell_sim800_on_sound},
#endif
#if (CELL_USE_BT_FILE != 0)
    {"+BTOPPPUSHING:", cell_sim800_on_push},
    {"+BTOPPPUSH:", cell_sim800_on_pushed},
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
    /* The clock from the network. The module does so from its next start on, if that is saved. */
    if ((cell_send("OK", CELL_ANSWER_MS, "AT+CLTS?") == CELL_ERR_NONE) &&
        (cell_int(cell_find("+CLTS:"), 0U) == 0))
    {
        /* Everything is saved, but this one must not be: it is how a restart shows. */
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CREG=0");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CLTS=1");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT&W");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CREG=1");
    }

#if (CELL_USE_CALL != 0)
    /* The keys pressed at the other end of a call. */
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+DDET=1");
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
    return cell_send("NORMAL POWER DOWN", CELL_GONE_MS, "AT+CPOWD=1");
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

    /* From the start, whatever is left of the last time. Bytes that come are kept until asked for. */
    (void)cell_module_net_close();
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+CIPMUX=1");
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+CIPRXGET=1");

    err = cell_send("OK", CELL_NET_MS, "AT+CGATT=1");

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CSTT=\"%s\",\"%s\",\"%s\"", cell.priv.apn,
                        cell.priv.user, cell.priv.password);
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_NET_MS, "AT+CIICR");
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
    return cell_send("SHUT OK", CELL_GONE_MS, "AT+CIPSHUT");
}

/*****************************************************************************************************/
/**
 * @brief Get the address there into cell.data.address.
 *
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when there is none, or another CELL_ERR_ value.
 */
cell_err_t cell_module_net_address(void)
{
    /* It has no name and no OK. */
    cell_err_t err = cell_send("<a>.<b>.<c>.<d>", CELL_ANSWER_MS, "AT+CIFSR");

    if (err == CELL_ERR_NONE)
    {
        cell_text(cell.priv.answer, 0U, cell.data.address, sizeof(cell.data.address));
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
    cell_err_t err;
    int32_t    result;

    /* It goes there by a way of its own, which may be open already. */
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+SAPBR=3,1,\"APN\",\"%s\"", cell.priv.apn);
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+SAPBR=3,1,\"USER\",\"%s\"", cell.priv.user);
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+SAPBR=3,1,\"PWD\",\"%s\"", cell.priv.password);
    (void)cell_send("OK", CELL_NET_MS, "AT+SAPBR=1,1");
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+CNTPCID=1");

    err = cell_send("OK", CELL_ANSWER_MS, "AT+CNTP=\"%s\",0", server);

    if (err == CELL_ERR_NONE)
    {
        err    = cell_send("+CNTP:", CELL_NTP_MS, "AT+CNTP");
        result = cell_int(cell_find("+CNTP:"), 0U);

        if ((err == CELL_ERR_NONE) && (result != 1))
        {
            /* 1 is a good one here. */
            cell.data.error = (uint16_t)result;
            err             = CELL_ERR_REFUSED;
        }
    }

    (void)cell_send("OK", CELL_NET_MS, "AT+SAPBR=0,1");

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
 * @param[in] tls   true for an encrypted one.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server is not there, or another CELL_ERR_ value.
 */
cell_err_t cell_module_tcp_open(uint8_t id, const char *host, uint16_t port, bool tls)
{
    /* For the next one to connect. Older firmware cannot do it, and does not know the command. */
    cell_err_t err    = cell_send("OK", CELL_ANSWER_MS, "AT+CIPSSL=%d", tls ? 1 : 0);
    uint8_t    number = cell.priv.tcp[id].session;
    char       expect[64];

    if (!tls)
    {
        err = CELL_ERR_NONE;
    }
    else if (err == CELL_ERR_NONE)
    {
        /* 0,1 is to take any certificate. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+SSLOPT=0,%d", cell.priv.tls_check ? 0 : 1);
    }
    else
    {
        err = (err == CELL_ERR_ERROR) ? CELL_ERR_UNSUPPORTED : err;
    }

#if (CELL_USE_UDP != 0)
    if (cell.priv.tcp[id].udp)
    {
        err = cell_sim800_udp(number, (host == NULL) ? port : 0U);
    }
#endif

    if (err == CELL_ERR_NONE)
    {
        /* 0, CONNECT OK. With its number, as another one may be closed meanwhile. */
        (void)snprintf(expect, sizeof(expect), "%u<,>CONNECT OK|%u<,>CONNECT FAIL|%u<,>CLOSED", number,
                       number, number);

        err = cell_send(expect, CELL_CONNECT_MS, "AT+CIPSTART=%u,\"%s\",\"%s\",%u", number,
                        cell.priv.tcp[id].udp ? "UDP" : "TCP",
                        (host != NULL) ? host : CELL_SIM800_NOBODY, port);

        if ((err == CELL_ERR_ERROR) && (strstr(cell.priv.answer, "ERROR") == NULL))
        {
            err = CELL_ERR_REFUSED;
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send up to CELL_TCP_PIECE bytes. The server has them by the time it returns.
 *
 * @param[in]     id    The connection.
 * @param[in]     to    Who gets them, NULL for the server it was opened for.
 * @param[in]     data  The bytes.
 * @param[in,out] len   How many, then how many went. It is all of them here.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_tcp_send(uint8_t id, const cell_peer_t *to, const void *data, uint16_t *len)
{
    uint8_t    number = cell.priv.tcp[id].session;
    cell_err_t err    = CELL_ERR_NONE;

    if (to != NULL)
    {
        /* From here on packets go there. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CIPUDPMODE=%u,2,\"%s\",%u", number, to->address,
                        to->port);
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_send_data(data, *len, "<id>SEND OK|<id>SEND FAIL", CELL_SEND_MS, "AT+CIPSEND=%u,%u",
                             number, *len);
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
    return cell_send("OK", CELL_ANSWER_MS, "AT+CIPRXGET=2,%u,%u", cell.priv.tcp[id].session, size);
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
    return cell_send("<id>CLOSE OK", CELL_ANSWER_MS, "AT+CIPCLOSE=%u,1", cell.priv.tcp[id].session);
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
    return (port != 0U) ? cell_send("SERVER OK", CELL_ANSWER_MS, "AT+CIPSERVER=1,%u", port)
                        : cell_send("SERVER CLOSE", CELL_ANSWER_MS, "AT+CIPSERVER=0");
}

/*****************************************************************************************************/
/**
 * @brief Give the module the certificate that servers have to be signed with.
 *
 * @param[in] certificate  The certificate, as text.
 * @param[in] len          Its length.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when it is not a good one, or another CELL_ERR_ value.
 */
cell_err_t cell_module_trust(const char *certificate, uint16_t len)
{
    cell_err_t err = cell_module_file_write(CELL_SIM800_TRUST, certificate, len);

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("+SSLSETCERT:", CELL_FILE_MS, "AT+SSLSETCERT=\"%s\"",
                        CELL_FOLDER CELL_SIM800_TRUST);
        err = cell_reason(err, "+SSLSETCERT:", 0U);
    }

    return err;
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
    cell_err_t err;

    /* An old one goes first, or what it had more of would stay. */
    (void)cell_send("OK", CELL_FILE_MS, "AT+FSDEL=%s%s", CELL_FOLDER, name);

    err = cell_send("OK", CELL_FILE_MS, "AT+FSCREATE=%s%s", CELL_FOLDER, name);

    if (err == CELL_ERR_NONE)
    {
        /* From the beginning, and with 10 seconds for the bytes to come. */
        err = cell_send_data(data, len, "OK", CELL_FILE_MS, "AT+FSWRITE=%s%s,0,%u,10", CELL_FOLDER, name,
                             len);
    }

    return err;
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
    cell_sim800_file_t *file = &cell_sim800_file;
    uint32_t           start = HAL_GetTick();
    uint32_t           count = 0U;
    cell_err_t         err;

    memset(file, 0, sizeof(*file));
    file->size = size;

    (void)snprintf(cell.priv.command, sizeof(cell.priv.command), "AT+FSREAD=%s%s,1,%u,%lu\r\n",
                   CELL_FOLDER, name, size, (unsigned long)offset);

    /* The bytes come without a word of how many there are, so everything is taken as it comes. */
    err = (cell_err_t)atc_raw(&cell.priv.atc, cell_sim800_on_file);

    if (err == CELL_ERR_NONE)
    {
        err = (cell_err_t)atc_write(&cell.priv.atc, cell.priv.command);

        while ((err == CELL_ERR_NONE) && (file->count < (file->size + CELL_SIM800_END + file->front)))
        {
            cell_rest();
            (void)atc_process(&cell.priv.atc);

            if (cell_over(start, CELL_FILE_MS))
            {
                err = CELL_ERR_TIMEOUT;
            }
        }

        (void)atc_raw(&cell.priv.atc, NULL);
    }

    if (err == CELL_ERR_NONE)
    {
        if (file->front == 0U)
        {
            /* The first two are of the file, and the others lie where they do with a line end. */
            count = (size < CELL_SIM800_FRONT) ? size : CELL_SIM800_FRONT;
            memmove(&cell.priv.sink[count], cell.priv.sink, (size_t)size - count);
            memcpy(cell.priv.sink, file->first, count);
        }

        cell.priv.sink_len = size;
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
    cell_err_t err = cell_send("+FSFLSIZE:", CELL_FILE_MS, "AT+FSFLSIZE=%s%s", CELL_FOLDER, name);

    *size = (uint32_t)cell_int(cell_find("+FSFLSIZE:"), 0U);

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
    return cell_send("OK", CELL_FILE_MS, "AT+FSDEL=%s%s", CELL_FOLDER, name);
}
#endif

#if (CELL_USE_AUDIO != 0)
/*****************************************************************************************************/
/**
 * @brief Record into a file. The module takes the microphone, or the call while there is one.
 *
 * @param[in] name  The file.
 * @param[in] call  true for the call.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_record(const char *name, bool call)
{
    if (call)
    {
        /* It cannot listen for keys and record at the same time. */
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+DDET=0");
    }

    /* What kind it is comes from the name. */
    return cell_send("OK", CELL_ANSWER_MS, "AT+CREC=1,\"%s%s\",0", CELL_FOLDER, name);
}

/*****************************************************************************************************/
/**
 * @brief Play a file. The module plays it into the call while there is one.
 *
 * @param[in] name  The file.
 * @param[in] call  true for the call.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_play(const char *name, bool call)
{
    (void)call;

    return cell_send("OK", CELL_ANSWER_MS, "AT+CREC=4,\"%s%s\",0,%d", CELL_FOLDER, name,
                     CELL_SIM800_VOLUME);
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
    cell_err_t err;

    if (recording)
    {
        /* The file is good once the module says how long it is. */
        err = cell_send("+CREC: 2,", CELL_FILE_MS, "AT+CREC=2");
#if (CELL_USE_CALL != 0)
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+DDET=1");
#endif
    }
    else
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CREC=5");
    }

    return err;
}
#endif

#if (CELL_USE_BT != 0)
/*****************************************************************************************************/
/**
 * @brief Turn Bluetooth on with cell.priv.bt_name and cell.priv.bt_pin.
 *
 * @return CELL_ERR_NONE, CELL_ERR_UNSUPPORTED for a module without it, or another CELL_ERR_ value.
 */
cell_err_t cell_module_bt_on(void)
{
    /* SIM800L and the ordinary firmware of the others do not know the command. */
    cell_err_t err = cell_send("OK", CELL_ANSWER_MS, "AT+BTSTATUS?");
    bool       pin = (cell.priv.bt_pin[0] != '\0');

    if (err == CELL_ERR_ERROR)
    {
        err = CELL_ERR_UNSUPPORTED;
    }
    else if ((err == CELL_ERR_NONE) && (cell_int(cell_find("+BTSTATUS:"), 0U) == CELL_SIM800_BT_OFF))
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+BTPOWER=1");
        err = (err == CELL_ERR_NONE) ? cell_sim800_bt_until(CELL_SIM800_BT_IDLE) : err;
    }
    else
    {
        /* On already. */
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+BTHOST=%s", cell.priv.bt_name);
    }

    if (err == CELL_ERR_NONE)
    {
        /* 1 is a PIN of ours. With 0 it asks each time, and cell_module_bt_answer() says yes. */
        err = cell_send("OK", CELL_ANSWER_MS, pin ? "AT+BTPAIRCFG=1,%s" : "AT+BTPAIRCFG=0%s",
                        cell.priv.bt_pin);

        if (err == CELL_ERR_ERROR)
        {
            /* Older firmware always asks. */
            err = pin ? CELL_ERR_UNSUPPORTED : CELL_ERR_NONE;
        }
    }

    if (err == CELL_ERR_NONE)
    {
        /* How it pairs counts from the next start of Bluetooth on. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+BTPOWER=0");
        err = (err == CELL_ERR_NONE) ? cell_sim800_bt_until(CELL_SIM800_BT_OFF) : err;
        err = (err == CELL_ERR_NONE) ? cell_send("OK", CELL_ANSWER_MS, "AT+BTPOWER=1") : err;
        err = (err == CELL_ERR_NONE) ? cell_sim800_bt_until(CELL_SIM800_BT_IDLE) : err;
    }

    if (err == CELL_ERR_NONE)
    {
        /* What comes is told at once, and others can see it. It is so already, if nobody changed it. */
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTSPPGET=0");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTVIS=1");
#if (CELL_USE_BT_MUSIC != 0)
        /* It says when music begins and ends. */
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTACI=1");
#endif
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn it off.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_off(void)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+BTPOWER=0");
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
    /* 10 seconds are the least it takes. */
    return cell_send("OK", CELL_ANSWER_MS, on ? "AT+BTSCAN=1,10" : "AT+BTSCAN=0");
}

/*****************************************************************************************************/
/**
 * @brief Begin to connect to cell.priv.bt_target.
 *
 * @param[in] kind  One of CELL_BT_LINK and those below it.
 * @return CELL_ERR_NONE when it is on its way, CELL_ERR_REFUSED when it did not pair, or another
 *         CELL_ERR_ value.
 */
cell_err_t cell_module_bt_connect(uint8_t kind)
{
    static const uint8_t profiles[] = CELL_SIM800_BT_PROFILES;
    uint8_t              id;
    cell_err_t           err = cell_bt_meet(&id);

    if (err == CELL_ERR_NONE)
    {
        /* It is we who connect, so nobody has to say the word. */
        cell.priv.bt_first = false;
        cell.priv.bt_waits = kind;

        err = cell_send("OK", CELL_ANSWER_MS, "AT+BTCONNECT=%u,%u", id, profiles[CELL_SIM800_PLACE(kind)]);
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
    return cell_send("+BTDISCONN:", CELL_ANSWER_MS, "AT+BTDISCONN=%u",
                     cell.priv.bt_links[CELL_SIM800_PLACE(kind)]);
}

/*****************************************************************************************************/
/**
 * @brief Send some bytes.
 *
 * @param[in]     data  The bytes.
 * @param[in,out] len   How many, then how many went.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_send(const void *data, uint16_t *len)
{
    *len = (*len < CELL_SIM800_BT_PIECE) ? *len : (uint16_t)CELL_SIM800_BT_PIECE;

    return cell_send_data(data, *len, "SEND OK|SEND FAIL", CELL_SEND_MS, "AT+BTSPPSEND=%u", *len);
}

/*****************************************************************************************************/
/**
 * @brief Forget every device that has paired.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_forget(void)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+BTUNPAIR=0");
}

/*****************************************************************************************************/
/**
 * @brief Answer what the module wants to know.
 *
 * @param[in] what  One of CELL_SIM800_ASKS_CODE and those below it.
 */
void cell_module_bt_answer(uint8_t what)
{
    switch (what)
    {
        case CELL_SIM800_ASKS_CODE:
            /* Nobody is here to compare the numbers. */
            (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTPAIR=1,1");
            break;

        case CELL_SIM800_ASKS_PIN:
            if (cell.priv.bt_key[0] != '\0')
            {
                (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTPAIR=2,%s", cell.priv.bt_key);
            }
            else
            {
                (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTPAIR=1,0");
            }
            break;

        case CELL_SIM800_ASKS_IN:
            (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTACPT=1");
            break;

        case CELL_SIM800_ASKS_FILE:
            (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTOPPACPT=1");
            break;

        case CELL_SIM800_ASKS_NOT:
            (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTOPPACPT=0");
            break;

        default:
            (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTACPT=0");
            break;
    }
}

/*****************************************************************************************************/
/**
 * @brief Find cell.priv.bt_target among the devices that have paired.
 *
 * @return Its number, 0 when it is not one of them.
 */
uint8_t cell_module_bt_known(void)
{
    /* The lines come as events, so it does not matter how many there are. */
    cell.priv.bt_id = 0U;
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTSTATUS?");

    return (uint8_t)cell.priv.bt_id;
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
    return (number != NULL) ? cell_send("OK", CELL_ANSWER_MS, "AT+BTATD=%s", number)
                            : cell_send("OK", CELL_ANSWER_MS, "AT+BTATDL");
}

/*****************************************************************************************************/
/**
 * @brief Answer the phone's call.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_answer(void)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+BTATA");
}

/*****************************************************************************************************/
/**
 * @brief End it, or refuse it.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_end(void)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+BTATH");
}

/*****************************************************************************************************/
/**
 * @brief Send the tone of a key.
 *
 * @param[in] key  The key.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_key(char key)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+BTVTS=%c", key);
}

/*****************************************************************************************************/
/**
 * @brief Say how loud it is here.
 *
 * @param[in] volume  0 to 15.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_phone_volume(uint8_t volume)
{
    return cell_send("OK", CELL_ANSWER_MS, "AT+BTVGS=%u", volume);
}

/*****************************************************************************************************/
/**
 * @brief Ask how the phone's call goes, for cell.data.
 */
void cell_module_bt_phone_look(void)
{
    if (cell.priv.bt_phone_new)
    {
        /* From now on it says when something changes. SIM800C has the second of these, and the others have
           the first. */
        cell.priv.bt_phone_new = false;
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTCIND=1");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+BTCLCCS=1");
    }

    /* The same goes for the list of its calls. */
    if (cell_send("OK", CELL_ANSWER_MS, "AT+BTCLCC?") == CELL_ERR_NONE)
    {
        if (cell.data.bt_phone)
        {
            cell.data.bt_call = cell_call_read("+BTCLCC:", cell.data.bt_number);
        }
    }
    else if (cell_send("OK", CELL_ANSWER_MS, "AT+BTCLCCS") == CELL_ERR_NONE)
    {
        if (cell.data.bt_phone)
        {
            cell.data.bt_call = cell_sim800_bt_call(cell.data.bt_number);
        }
    }
    else
    {
        /* It goes as it did. */
    }
}

/*****************************************************************************************************/
/**
 * @brief Send the sound of calls to the headset that has just connected. It comes back by itself.
 */
void cell_module_bt_headset(void)
{
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+CHFA=%d", CELL_SIM800_BT_SOUND);
}
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*****************************************************************************************************/
/**
 * @brief Let the phone do something with its music.
 *
 * @param[in] what  What.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_module_bt_music(cell_bt_music_t what)
{
    /* The library has the numbers of this module. */
    return cell_send("OK", CELL_ANSWER_MS, "AT+BTAVRCOP=%d", (int)what);
}
#endif

#if (CELL_USE_BT_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Begin to send a file to cell.priv.bt_target.
 *
 * @param[in] name  The file.
 * @return CELL_ERR_NONE when it is on its way, CELL_ERR_REFUSED when the device did not pair, or another
 *         CELL_ERR_ value.
 */
cell_err_t cell_module_bt_file(const char *name)
{
    uint8_t    id;
    cell_err_t err = cell_bt_meet(&id);

    if (err == CELL_ERR_NONE)
    {
        cell.priv.bt_waits = CELL_BT_FILE;
        err                = cell_send("OK", CELL_FILE_MS, "AT+BTOPPPUSH=%u,%s%s", id, CELL_FOLDER, name);
    }

    return err;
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
 * @brief Say whom packets of a connection come from and go to.
 *
 * @param[in] number  The connection, as the module counts them.
 * @param[in] port    The port of ours that anybody may send to, 0 for one server only.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_sim800_udp(uint8_t number, uint16_t port)
{
    /* Each number keeps this until it is told otherwise. */
    cell_err_t err = cell_send("OK", CELL_ANSWER_MS, "AT+CIPUDPMODE=%u,%d", number, (port != 0U) ? 1 : 0);

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CLPORT=%u,\"UDP\",%u", number, port);
    }

    if (port == 0U)
    {
        /* As it is without them, so firmware that does not know them does as well. */
        err = CELL_ERR_NONE;
    }
    else if (err == CELL_ERR_NONE)
    {
        /* With the sender in front of the bytes. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CIPSRIP=1");
    }
    else
    {
        /* It cannot do it. */
    }

    return err;
}
#endif

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Event: bytes have come for a connection.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +CIPRXGET: 1,0
 */
static void cell_sim800_on_bytes(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark(cell_int(message->line, 1U), false);
}

/*****************************************************************************************************/
/**
 * @brief Event: the bytes themselves.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The bytes, after +CIPRXGET: 2,0,5,0 or +CIPRXGET: 2,0,5,0,10.7.76.34:7687
 */
static void cell_sim800_on_data(atc_t *handle, const atc_message_t *message)
{
    cell_tcp_caller(&cell.priv.from, cell_value(message->line, 4U));
    cell_on_data(handle, message);
}

/*****************************************************************************************************/
/**
 * @brief Event: the other end has closed a connection.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: 0, CLOSED
 */
static void cell_sim800_on_closed(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_tcp_mark(cell_int(message->line, 0U), true);
}

/*****************************************************************************************************/
/**
 * @brief Event: a client has connected.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: 0, REMOTE IP: 10.7.76.34
 */
static void cell_sim800_on_client(atc_t *handle, const atc_message_t *message)
{
    const char *number = message->line;

    (void)handle;

    cell_tcp_came((int32_t)cell_number(&number, 10U), cell_value(message->line, 0U));
}
#endif

#if (CELL_USE_CALL != 0)
/*****************************************************************************************************/
/**
 * @brief Event: a key was pressed at the other end of a call.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +DTMF: 5
 */
static void cell_sim800_on_key(atc_t *handle, const atc_message_t *message)
{
    char key[2];

    (void)handle;

    cell_text(message->line, 0U, key, sizeof(key));
    cell_call_key(key[0]);
}
#endif

#if (CELL_USE_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Event: something came while a file is read. All of it does.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The bytes.
 */
static void cell_sim800_on_file(atc_t *handle, const atc_message_t *message)
{
    cell_sim800_file_t *file = &cell_sim800_file;
    uint32_t           i;

    (void)handle;

    for (i = 0U; i < message->len; i++)
    {
        if (file->count < CELL_SIM800_FRONT)
        {
            file->first[file->count] = message->data[i];
        }
        else if ((file->count - CELL_SIM800_FRONT) < file->size)
        {
            cell.priv.sink[file->count - CELL_SIM800_FRONT] = message->data[i];
        }
        else
        {
            /* The line with OK. */
        }

        file->count++;

        if (file->count == (file->size + CELL_SIM800_END))
        {
            /* The line is over here, unless two bytes more came in front of the file. */
            file->front = (message->data[i] == (uint8_t)'\n') ? 0U : CELL_SIM800_FRONT;
        }
    }
}
#endif

#if (CELL_USE_BT != 0)
/*****************************************************************************************************/
/**
 * @brief Wait until Bluetooth has done what it was told.
 *
 * @param[in] state  CELL_SIM800_BT_OFF or CELL_SIM800_BT_IDLE.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT, or another CELL_ERR_ value.
 */
static cell_err_t cell_sim800_bt_until(int32_t state)
{
    uint32_t   start = HAL_GetTick();
    cell_err_t err;

    do
    {
        cell_wait(CELL_ASK_MS);
        err = cell_send("OK", CELL_ANSWER_MS, "AT+BTSTATUS?");

        if ((err == CELL_ERR_NONE) && (cell_int(cell_find("+BTSTATUS:"), 0U) != state))
        {
            err = CELL_ERR_TIMEOUT;
        }
    }
    while ((err == CELL_ERR_TIMEOUT) && !cell_over(start, CELL_SIM800_BT_MS));

    return err;
}

/*****************************************************************************************************/
/**
 * @brief See what a connection is, by the last value of its line.
 *
 * @param[in] line  The line: +BTCONNECT: 1,"My phone",00:1a:7d:da:71:10,"SPP"
 * @return One of CELL_BT_LINK and those below it, 0 for one that is not wanted.
 */
static uint8_t cell_sim800_bt_kind(const char *line)
{
    const char *name = strrchr(line, ',');
    uint8_t    kind  = 0U;

    /* A name may have anything in it, so only what stands behind it counts. */
    name = (name != NULL) ? name : "";

    if (strstr(name, "\"SPP\"") != NULL)
    {
        kind = CELL_BT_LINK;
    }
#if (CELL_USE_BT_PHONE != 0)
    else if (strstr(name, "(AG)") != NULL)
    {
        /* The end that has the calls. */
        kind = CELL_BT_PHONE;
    }
    else if ((strstr(name, "\"HFP\"") != NULL) || (strstr(name, "\"HSP\"") != NULL))
    {
        kind = CELL_BT_HEADSET;
    }
#endif
#if (CELL_USE_BT_MUSIC != 0)
    else if ((strstr(name, "\"A2DP") != NULL) || (strstr(name, CELL_SIM800_BT_BUTTONS) != NULL))
    {
        kind = CELL_BT_MUSIC;
    }
#endif
    else
    {
        /* Not wanted. */
    }

    return kind;
}

#if (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief See how the phone's call goes, in the answer to AT+BTCLCCS.
 *
 * @param[in,out] number  Whom it is with, CELL_NUMBER_SIZE bytes. As it was when there is no call.
 * @return How it goes, CELL_CALL_NONE for none.
 */
static cell_call_t cell_sim800_bt_call(char *number)
{
    const char  *line = cell_find("+BTCLCCS:");
    cell_call_t call  = CELL_CALL_NONE;
    cell_call_t next;

    /* +BTCLCCS: 1,2,"+10000000000",1 has how it goes second. */
    while (*line != '\0')
    {
        switch (cell_int(line, 1U))
        {
            case 1:
                next = CELL_CALL_DIALING;
                break;

            case 2:
                next = CELL_CALL_INCOMING;
                break;

            case 4:
                next = CELL_CALL_ACTIVE;
                break;

            case 8:
                next = CELL_CALL_HELD;
                break;

            default:
                next = CELL_CALL_NONE;
                break;
        }

        if ((next == CELL_CALL_ACTIVE) || (call == CELL_CALL_NONE))
        {
            /* The one being talked to comes before one that waits. */
            call = next;

            if (next != CELL_CALL_NONE)
            {
                cell_text(line, 2U, number, CELL_NUMBER_SIZE);
            }
        }

        line = &line[strcspn(line, "\n")];
        line = &line[strspn(line, "\n")];
    }

    return call;
}
#endif

/*****************************************************************************************************/
/**
 * @brief Take note of a connection.
 *
 * @param[in] kind     One of CELL_BT_LINK and those below it.
 * @param[in] address  Whom it is with.
 */
static void cell_sim800_bt_linked(uint8_t kind, const char *address)
{
    switch (kind)
    {
#if (CELL_USE_BT_PHONE != 0)
        case CELL_BT_PHONE:
            cell_bt_phone_linked(address);
            break;

        case CELL_BT_HEADSET:
            cell_bt_headset_linked(address);
            break;
#endif

#if (CELL_USE_BT_MUSIC != 0)
        case CELL_BT_MUSIC:
            cell_bt_music_linked(address);
            break;
#endif

        default:
            /* One that came to us has a word to say first. */
            cell_bt_linked(address, !cell.priv.bt_first);
            break;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a device that has paired, one line of the answer to AT+BTSTATUS?
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: P: 1,"My phone",00:1a:7d:da:71:10
 */
static void cell_sim800_on_known(atc_t *handle, const atc_message_t *message)
{
    char address[CELL_BT_ADDRESS_SIZE];

    (void)handle;

    (void)cell_bt_behind(message->line, 1U, address);

    if (strcmp(address, cell.priv.bt_target) == 0)
    {
        cell.priv.bt_id = (uint8_t)cell_int(message->line, 0U);
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: another device wants to pair, or answers that we want to.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTPAIRING: "My phone",00:1a:7d:da:71:10,263153
 */
static void cell_sim800_on_pairing(atc_t *handle, const atc_message_t *message)
{
    char       address[CELL_BT_ADDRESS_SIZE];
    const char *behind = cell_bt_behind(message->line, 0U, address);

    (void)handle;

    /* Without a number behind the address it is for us to give one. */
    behind             = (*behind == ',') ? &behind[1] : behind;
    cell.priv.bt_asks  = (strchr(behind, ',') != NULL) ? CELL_SIM800_ASKS_CODE : CELL_SIM800_ASKS_PIN;
}

/*****************************************************************************************************/
/**
 * @brief Event: a device wants to connect.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTCONNECTING: "00:1a:7d:da:71:10","SPP"
 */
static void cell_sim800_on_connecting(atc_t *handle, const atc_message_t *message)
{
    bool take = false;

    (void)handle;

    /* One of each at a time. */
    switch (cell_sim800_bt_kind(message->line))
    {
        case CELL_BT_LINK:
            take               = !cell.data.bt;
            cell.priv.bt_first = cell.priv.bt_first || take;
            break;

#if (CELL_USE_BT_PHONE != 0)
        case CELL_BT_PHONE:
            take = !cell.data.bt_phone;
            break;

        case CELL_BT_HEADSET:
            take = !cell.data.bt_headset;
            break;
#endif

#if (CELL_USE_BT_MUSIC != 0)
        case CELL_BT_MUSIC:
            /* The sound comes first, and then the buttons. */
            take = true;
            break;
#endif

        default:
            /* A phone takes the module for a headset as well, and asks for that too. */
            break;
    }

    cell.priv.bt_asks = take ? CELL_SIM800_ASKS_IN : CELL_SIM800_ASKS_OTHER;
}

/*****************************************************************************************************/
/**
 * @brief Event: a connection is there, or could not be made.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTCONNECT: 1,"My phone",00:1a:7d:da:71:10,"SPP", or a 0 alone
 */
static void cell_sim800_on_connected(atc_t *handle, const atc_message_t *message)
{
    uint8_t id   = (uint8_t)cell_int(message->line, 0U);
    uint8_t kind = cell_sim800_bt_kind(message->line);
    char    address[CELL_BT_ADDRESS_SIZE];

    (void)handle;

    (void)cell_bt_behind(message->line, 1U, address);

    if (id == 0U)
    {
        /* It does not say what it was, but there is only one that we wait for. */
        cell.priv.bt_waits = (cell.priv.bt_waits >= CELL_BT_LINK) ? 0U : cell.priv.bt_waits;
    }
#if (CELL_USE_BT_MUSIC != 0)
    else if (strstr(message->line, CELL_SIM800_BT_BUTTONS) != NULL)
    {
        /* Now it can be controlled too. The sound has the number that closes both. */
        cell_bt_done(CELL_BT_MUSIC);
    }
#endif
    else if (kind != 0U)
    {
        cell.priv.bt_links[CELL_SIM800_PLACE(kind)] = id;
        cell_sim800_bt_linked(kind, address);
    }
    else
    {
        /* Not wanted. A phone brings it along. */
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a connection is over.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTDISCONN: "My phone",00:1a:7d:da:71:10,"SPP"
 */
static void cell_sim800_on_disconnected(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    switch (cell_sim800_bt_kind(message->line))
    {
        case CELL_BT_LINK:
            cell_bt_unlinked();
            break;

#if (CELL_USE_BT_PHONE != 0)
        case CELL_BT_PHONE:
            cell_bt_phone_unlinked();
            break;

        case CELL_BT_HEADSET:
            cell_bt_headset_unlinked();
            break;
#endif

#if (CELL_USE_BT_MUSIC != 0)
        case CELL_BT_MUSIC:
            /* The buttons go together with the sound, or for a moment without it. */
            if (strstr(message->line, CELL_SIM800_BT_BUTTONS) == NULL)
            {
                cell_bt_music_unlinked();
            }
            break;
#endif

        default:
            /* It was not wanted. */
            break;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: bytes have come.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The bytes, after +BTSPPDATA: 1,15,
 */
static void cell_sim800_on_text(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_bt_put(message->data, message->len);

    if (cell.priv.bt_first && (message->left == 0U))
    {
        /* Whatever it was, it is all this connection will ever say about it. The word is not for the user,
           and lies at the front, where cell_bt_linked() began. */
        cell.priv.bt_first = false;
        cell.data.bt       = true;

        if ((cell.priv.bt_len == strlen(CELL_SIM800_BT_WORD)) &&
            (memcmp(cell.priv.bt_data, CELL_SIM800_BT_WORD, cell.priv.bt_len) == 0))
        {
            cell.priv.bt_len = 0U;
        }
    }
}
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*****************************************************************************************************/
/**
 * @brief Event: the sound of another device begins or ends.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with a 0 for none, a 1 for a call and a 2 for music: +BTACI: 2
 */
static void cell_sim800_on_sound(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell.data.bt_playing = (cell_int(message->line, 0U) == 2);
}
#endif

#if (CELL_USE_BT_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Event: a file wants to come.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +BTOPPPUSHING: "My phone","photo.jpg"
 */
static void cell_sim800_on_push(atc_t *handle, const atc_message_t *message)
{
    const char *name = strrchr(message->line, ',');
    bool       take  = (cell.priv.bt_waits != CELL_BT_FILE) && !cell.priv.bt_file_comes &&
                       !cell.priv.bt_file_here && (name != NULL) && (name[1] == '"');

    (void)handle;

    if (take)
    {
        /* One whose name does not fit, or that no command could read, is of no use here. */
        name = &name[2];
        take = (size_t)snprintf(cell.priv.bt_file, sizeof(cell.priv.bt_file), "%s%.*s", CELL_BT_FOLDER,
                                (int)strcspn(name, "\""), name) < sizeof(cell.priv.bt_file);
        take = take && cell_is_name(cell.priv.bt_file);

        cell.priv.bt_file_comes = take;
    }

    cell.priv.bt_asks = take ? CELL_SIM800_ASKS_FILE : CELL_SIM800_ASKS_NOT;
}

/*****************************************************************************************************/
/**
 * @brief Event: a file has come or gone, or did not get through.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line, with a 1 when it worked: +BTOPPPUSH: 1
 */
static void cell_sim800_on_pushed(atc_t *handle, const atc_message_t *message)
{
    bool good = (cell_int(message->line, 0U) == 1);

    (void)handle;

    if (cell.priv.bt_file_comes)
    {
        cell.priv.bt_file_comes = false;
        cell.priv.bt_file_here  = good;
    }
    else
    {
        cell.priv.bt_file_sent = good;
        cell_bt_done(CELL_BT_FILE);
    }
}
#endif

#endif /* CELL_MODULE */
