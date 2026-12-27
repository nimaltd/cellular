/**
 * @file        fake_module.h
 * @brief       An STM32 with its clock, UART and power pin, and a module with its SIM card, its files and
 *              the servers behind it, all played on the PC.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 *
 * @note        The module answers as the makers' manuals say, and not as the library would like it to: a
 *              command it does not know gets an ERROR, and fails the test unless the test asked for it.
 */

#ifndef FAKE_MODULE_H
#define FAKE_MODULE_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cell.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* A line as a module sends it. */
#define LINE(text)              "\r\n" text "\r\n"

#define FAKE_CONNECTIONS        12U     /* The last two are SIM7600's encrypted ones. */
#define FAKE_FILES              4U
#define FAKE_FILE_SIZE          10240U
#define FAKE_PLACES             20U     /* Of the SIM card.                           */
#define FAKE_SENT               8U
#define FAKE_PACKETS            8U
#define FAKE_ADDRESS            "203.0.113.7"   /* Where every name leads to.         */
#define FAKE_NEAR               4U      /* Bluetooth devices around it.              */
#define FAKE_BLE                32U     /* The most characteristics of a device.     */
#define FAKE_WORD               "SIMCOMSPPFORAPP"   /* What SIM800 has to hear first. */

/* What a Bluetooth device can be besides a serial port. */
#define FAKE_PHONE              0U      /* Its calls are heard here.                 */
#define FAKE_HEADSET            1U      /* Our calls are heard there.                */
#define FAKE_MUSIC              2U      /* Its music is heard here.                  */
#define FAKE_BUTTONS            3U      /* And can be controlled.                    */
#define FAKE_KINDS              4U
#define FAKE_NO_CALL            9U

/* Which module it is, for tests of what only some of them do. */
#define IS_SIM800               (CELL_MODULE == CELL_MODULE_SIM800)
#define IS_A7670                (CELL_MODULE == CELL_MODULE_A7670)
#define IS_SIM7600              ((CELL_MODULE == CELL_MODULE_SIM7600) || IS_A7670)
#define IS_QUECTEL              (CELL_MODULE == CELL_MODULE_QUECTEL)
#define HAS_RTOS                (OSAL_RTOS != OSAL_RTOS_NONE)

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/* Where a packet came from, for a port that anybody may send to. */
typedef struct
{
    char     from[16];
    uint32_t port;
    uint32_t len;

} fake_packet_t;

/* One connection, as the module and the server see it. */
typedef struct
{
    bool     open;          /* The module has it.                         */
    bool     tls;           /* Encrypted.                                 */
    bool     udp;           /* Packets.                                   */
    bool     anybody;       /* Packets from everywhere, not one server.   */
    bool     client;        /* It came to us.                             */
    bool     over;          /* The server has closed it.                  */
    bool     told;          /* The module has said that bytes are there.  */
    char     host[64];
    uint32_t port;
    uint32_t local;         /* The port at this end, where it is told.    */
    uint8_t  in[24000];     /* From the server, not read yet.             */
    uint32_t in_len;

    fake_packet_t packets[FAKE_PACKETS]; /* The same, a packet each.      */
    uint32_t      packet_count;

} fake_connection_t;

/* A file in the module's memory. */
typedef struct
{
    char     name[64];      /* Empty for none.                            */
    uint8_t  data[FAKE_FILE_SIZE];
    uint32_t size;

} fake_file_t;

/* A Bluetooth device that is near the module. What stands behind pin is for a test to change. */
typedef struct
{
    const char *name;
    const char *address;    /* "00:1A:7D:DA:71:11".                       */
    const char *pin;        /* What one has to know, or NULL.             */
    bool       away;        /* It has gone.                               */
    bool       shy;         /* It does not pair.                          */
    bool       closed;      /* It has no serial port for others.          */

} fake_near_t;

/* A characteristic, of ours or of a device nearby. */
typedef struct
{
    char     uuid[36];      /* 4 or 32 digits in capitals.                */
    uint32_t service;       /* Which one it is in, from 0.                */
    uint32_t what;          /* What it can, as in cell_ble_row_t.         */
    uint32_t may;           /* 1 to read, 2 to write, or both.            */
    uint32_t handle;        /* Its number for others, 0 for none yet.     */
    uint32_t asked;         /* That of its descriptor, 0 without one.     */
    uint32_t wants;         /* What was written there: 1 notify, 2 indicate. */
    uint8_t  value[300];
    uint32_t len;

} fake_ble_t;

/* All of it. What stands under "set" is for a test to change. */
typedef struct
{
    /* The module: set. */
    bool        on;               /* It runs.                                                  */
    bool        hangs;            /* It runs, and says nothing.                                */
    bool        dead;             /* It cannot be turned on.                                   */
    uint32_t    boot_ms;          /* From the key to the first answer.                         */
    const char  *sim;             /* What it says of the SIM card, or NULL for none.           */
    const char  *pin;             /* The right one.                                            */
    uint32_t    sim_ms;           /* From the start until the card is found.                   */
    uint32_t    creg;             /* 1 at home, 5 roaming, 2 searching, 0 none.                */
    uint32_t    cereg;            /* The same for 4G.                                          */
    uint32_t    csq;              /* 0 to 31, or 99.                                           */
    const char  *clock;           /* What AT+CCLK? says.                                       */
    const char  *calls;           /* The lines of AT+CLCC, each as LINE() makes it.            */
    uint32_t    late_us;          /* Until it answers.                                         */
    uint32_t    net_us;           /* Until the network or a server does.                       */
    uint32_t    full;             /* So many times it takes no bytes.                          */
    uint32_t    takes;            /* The most it takes at once, for one that takes part of it. */
    uint32_t    refuse;           /* The reason a server is not there, 0 when it is.           */
    const char  *send_says;       /* What it says to the next bytes for a server, dropping them. */
    bool        firmware_old;     /* One that knows nothing of TLS.                            */
    bool        front;            /* SIM800 sends a line end in front of a file.               */
    bool        ok_late;          /* SIM7600 says OK in front of a file, and again behind it.  */

    bool        bt_none;          /* It has no Bluetooth.                                      */
    bool        bt_endless;       /* Its search never says that it is over.                    */
    bool        bt_ok_late;       /* SIM7600 says OK behind all the devices it has found.      */
    bool        bt_plain;         /* A SIM800 that wants no word first.                        */
    fake_near_t near[FAKE_NEAR];
    uint32_t    near_count;

    bool        ble_none;         /* It has no BLE.                                            */
    bool        ble_refuses;      /* The other end does not take or give a value.              */
    bool        ble_quiet;        /* It never says that it knows all of the other end.         */
    uint32_t    ble_mtu;          /* The most bytes in one packet, and three more.             */
    const char  *ble_address;     /* A7670's own, or NULL for none.                            */
    fake_ble_t  ble_there[FAKE_BLE]; /* What every device nearby has.                          */
    uint32_t    ble_there_count;

    /* What it was set to. */
    bool        bt_on;
    bool        bt_visible;
    char        bt_name[64];
    char        bt_pin[8];        /* Empty when it says yes to everybody.                      */
    uint32_t    bt_paired[FAKE_NEAR];
    uint32_t    bt_paired_count;
    uint32_t    bt_linked;        /* Who is connected, FAKE_NEAR for nobody.                   */
    uint8_t     bt_got[4000];     /* What came to that one.                                    */
    uint32_t    bt_got_len;

    uint32_t    bt_can;           /* What Quectel was turned on for last: AT+QBTPWR=<this>.    */
    uint32_t    bt_with[FAKE_KINDS]; /* Who is connected as what, FAKE_NEAR for nobody.        */
    uint32_t    bt_lists;         /* SIM800 knows 1 AT+BTCLCC, 2 AT+BTCLCCS, or both.          */
    bool        bt_quiet;         /* And says nothing by itself.                               */
    uint32_t    bt_call;          /* The phone's, as AT+CLCC counts, or FAKE_NO_CALL.          */
    char        bt_number[32];
    bool        bt_second;        /* And one more on hold, on a SIM800C.                       */
    char        bt_keys[32];      /* What it was told during a call.                           */
    uint32_t    bt_volume;
    uint32_t    bt_sound;         /* Where the module's own calls are heard, 5 for a headset.  */
    bool        bt_no_buttons;    /* The music of a phone cannot be controlled.                */
    char        bt_does[32];      /* What it was told to do with it, a digit each.             */
    uint32_t    bt_loud;          /* 0 to 127.                                                 */
    char        bt_pushed[64];    /* The file that went out last.                              */
    bool        bt_breaks;        /* One that comes in does not get through.                   */

    bool        ble_on;
    bool        ble_client;       /* It uses the services of others.                           */
    bool        ble_visible;      /* Others find it, and can connect.                          */
    bool        ble_scans;
    char        ble_name[64];     /* What others see.                                          */
    char        ble_shows[80];    /* And what it shows besides, in hexadecimal.                */
    char        ble_services[FAKE_BLE][36];
    uint32_t    ble_service_count;
    fake_ble_t  ble_ours[FAKE_BLE];
    uint32_t    ble_ours_count;
    uint32_t    ble_linked;       /* Who is connected, FAKE_NEAR for nobody.                   */
    uint8_t     ble_got[600];     /* What that one has read, or was told.                      */
    uint32_t    ble_got_len;
    uint32_t    ble_reads;        /* How many answers it got when it read,                     */
    uint32_t    ble_writes;       /* when it wrote,                                            */
    uint32_t    ble_nos;          /* and how often that was a no.                              */
    uint32_t    ble_tells;        /* How often it was told something.                          */

    bool        echo;
    uint32_t    creg_mode;
    uint32_t    cereg_mode;
    bool        saved_clts;
    bool        saved_creg;
    bool        online;
    bool        tls_on;
    bool        tls_checks;
    bool        gives;            /* Bytes that come are kept until asked for.                 */
    bool        recording;
    bool        playing;
    uint32_t    starts;           /* How often it came on.                                     */
    uint32_t    presses;          /* And how often its key was pressed.                        */
    uint32_t    pins_wrong;
    uint32_t    unknown;          /* Commands that no manual has.                              */
    uint32_t    listens;          /* The port for clients, 0 for none.                         */
    uint32_t    udp_mode[6];      /* SIM800's, 1 for packets from and to anybody.              */
    uint32_t    udp_port[6];      /* And the port at this end.                                 */
    bool        says_sender;

    /* The SIM card: a message in each place, as the network carries it. NULL for none. */
    bool        sms_as_text;      /* It was told to show them so, as others want it.           */
    bool        sms_told;         /* It says when one comes.                                   */
    const char  *sms[FAKE_PLACES];
    uint32_t    sms_stat[FAKE_PLACES];
    char        sent[FAKE_SENT][400];
    uint32_t    sent_count;

    fake_connection_t connections[FAKE_CONNECTIONS];
    fake_file_t       files[FAKE_FILES];

    /* The STM32: set. */
    uint32_t    uart_refuses;     /* So many times the HAL does not send.                      */
    bool        early;            /* A byte comes the moment that it listens.                  */
    osal_err_t  mutex_answer;     /* When a mutex is created.                                  */
    osal_err_t  lock_answer;      /* When one is taken.                                        */
    void        (*on_pause)(void);

    /* And what happened to it. */
    uint32_t    pauses;
    uint32_t    lost;             /* Bytes that came while nobody received.                    */
    bool        pin_on;
    uint32_t    pin_writes;

} fake_t;

/* What a server does with bytes, and with a new connection. */
typedef void (*fake_server_t)(uint32_t id, const uint8_t *data, size_t len);

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

extern fake_t             fake;
extern UART_HandleTypeDef CELL_UART;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/* Start all over: a module that is on, with a good SIM card, at home in its network. */
void fake_begin(void);

/* Let time go on. */
void fake_spend(uint32_t ms);

/* The clock, in milliseconds since the test began. */
uint32_t fake_now(void);

/* Send something without being asked. */
void fake_say(const char *text);

/* Answer the next command that is this one with a text, or not at all with NULL. A * at the end of
   the command stands for anything. */
void fake_rule(const char *command, const char *reply);

/* The same so many times. */
void fake_rules(const char *command, const char *reply, uint32_t times);

/* All commands since fake_forget(), a line each. */
const char *fake_heard(void);

/* How often one of them came. A * at the end stands for anything. */
uint32_t fake_count(const char *command);

/* Forget them. */
void fake_forget(void);

/* Turn it off or on at once, as when somebody pulls the battery. */
void fake_cut(void);
void fake_boot(void);

/* The server at the other end of every connection. NULL for one that only listens. */
void fake_set_server(fake_server_t server);

/* All bytes the servers got, over every connection. */
const uint8_t *fake_got(size_t *len);

/* The server sends bytes, or closes. */
void fake_send(uint32_t id, const void *data, size_t len);
void fake_close(uint32_t id);

/* A client connects to the port that is listened at. Its number in the module. */
uint32_t fake_client(const char *address, uint32_t port);

/* Somebody sends a packet to a port of ours. */
void fake_packet(uint32_t to, const char *address, uint32_t port, const void *data, size_t len);

/* The connection to a port, or FAKE_CONNECTIONS when there is none. */
uint32_t fake_find(uint32_t port);

/* A file, made if there is none, and NULL without room for it. */
fake_file_t* fake_file(const char *name, bool make);

/* Put a message on the SIM card, and say so. */
void fake_sms(uint32_t place, const char *pdu);

/* A Bluetooth device comes near. Its number. */
uint32_t fake_near(const char *name, const char *address, const char *pin);

/* It pairs with the module if it has not, its owner typing a PIN if asked for one, and connects. */
void fake_bt_connect(uint32_t near, const char *pin);

/* The one that is connected sends something, or goes. */
void fake_bt_send(const void *data, size_t len);
void fake_bt_close(void);

/* A device connects as a phone, a headset or for its music, or goes. */
void fake_bt_join(uint32_t near, uint32_t what);
void fake_bt_leave(uint32_t what);

/* The phone's call goes another way, and its music begins or ends. */
void fake_bt_call(uint32_t state, const char *number);
void fake_bt_play(bool on);

/* The phone sends a file. */
void fake_bt_push(uint32_t near, const char *name, const char *text);

/* Every device nearby has this characteristic from now on. */
fake_ble_t* fake_ble_offer(const char *uuid, uint32_t service, uint32_t what, const char *value);

/* A device connects over BLE to use what the module offers, or goes. */
void fake_ble_connect(uint32_t near);
void fake_ble_close(void);

/* It asks to be told a value, 1 by notifications and 2 by indications. */
void fake_ble_listen(const char *uuid, uint32_t how);

/* It reads one into fake.ble_got, or writes one, for sure or without an answer. */
void fake_ble_read(const char *uuid);
void fake_ble_write(const char *uuid, const void *data, size_t len, bool sure);

/* The device the module is connected to tells a new value. */
void fake_ble_tell(const char *uuid, const void *data, size_t len);

/* No mutex is held, nothing was lost, and every command was a real one. For the end of a test. */
void fake_end(void);

#endif /* FAKE_MODULE_H */
