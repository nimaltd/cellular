/**
 * @file        cell_priv.h
 * @brief       What the files of cellular share. Not for your code: include cell.h.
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

#ifndef CELL_PRIV_H
#define CELL_PRIV_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "cell.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* Times, in milliseconds. */
#define CELL_ANSWER_MS          10000U  /* Any command that asks nobody but the module. */
#define CELL_ASK_MS             300U    /* An AT, to see whether it is there.           */
#define CELL_ALIVE_MS           1500U   /* All of them, for one that is on.             */
#define CELL_SIM_MS             20000U  /* The SIM card, until it can be used.          */
#define CELL_CHECK_MS           10000U  /* From one look at the module to the next.     */
#define CELL_RETRY_MS           30000U  /* From one try to turn it on to the next.      */
#define CELL_SWITCH_MS          2000U   /* Without a supply, until all of it is empty.  */
#define CELL_GONE_MS            65000U  /* Until the network knows that it goes off.    */
#define CELL_OFF_MS             15000U  /* From there until it does not answer.         */
#define CELL_USSD_MS            60000U  /* The network's answer to a code.              */
#define CELL_NTP_MS             125000U /* A time server.                               */
#define CELL_CALL_MS            20000U  /* A call that is answered or ended.            */
#define CELL_NET_MS             160000U /* The internet, on a bad day.                  */
#define CELL_CONNECT_MS         160000U /* A server.                                    */
#define CELL_SEND_MS            60000U  /* Bytes, until the network has taken them.     */
#define CELL_REPLY_MS           30000U  /* What a server says.                          */
#define CELL_FILE_MS            30000U  /* A file in the module's memory.               */

/* Looks at a module that did not answer, until it counts as gone. */
#define CELL_MISSED_MAX         3U

/* What a call waits for, and an event of Bluetooth brings. */
#define CELL_BT_SCAN            1U      /* The end of a search.                         */
#define CELL_BT_PAIR            2U      /* Two devices know each other, or will not.    */
#define CELL_BT_LIST            3U      /* The last of the devices the module knows.    */
#define CELL_BT_FILE            4U      /* The end of a file that goes out.             */
#define CELL_BLE_SEEN           5U      /* The device to connect to.                    */
#define CELL_BLE_LINK           6U      /* A connection, or none.                       */
#define CELL_BLE_DONE           7U      /* What the other device says.                  */

/* And a connection, or that there will be none. These also say what kind it is. */
#define CELL_BT_LINK            8U      /* A serial port.                               */
#define CELL_BT_PHONE           9U      /* A phone, for its calls.                      */
#define CELL_BT_HEADSET         10U     /* A headset, for the module's calls.           */
#define CELL_BT_MUSIC           11U     /* A phone, for its music.                      */

/* The longest search, in milliseconds. Most end by themselves after 10 to 13 seconds. */
#define CELL_BT_SCAN_MS         25000U

/* The folder of the files that came over Bluetooth, in that of the others. */
#define CELL_BT_FOLDER          "BtReceived\\"

/* What the module wants to know, for BLE. */
#define CELL_BLE_ASKS_VALUE     1U      /* The value of a characteristic.               */
#define CELL_BLE_ASKS_WRITTEN   2U      /* Did a value arrive?                          */
#define CELL_BLE_ASKS_AGAIN     3U      /* Nobody is connected. May others come?        */

/* A characteristic without a number. 0 is one. */
#define CELL_BLE_NONE           UINT16_MAX

/* A UUID as the library handles it: 4 or 32 digits, and the end. */
#define CELL_BLE_UUID_SIZE      33U

/* Whether the other kind of Bluetooth is on, for modules that turn both on and off together. */
#if (CELL_USE_BT != 0)
#define CELL_BT_READY           cell.priv.bt_ready
#else
#define CELL_BT_READY           false
#endif
#if (CELL_USE_BLE != 0)
#define CELL_BLE_READY          cell.priv.ble_ready
#else
#define CELL_BLE_READY          false
#endif

/* What an address is made of. */
#define CELL_BT_DIGITS          "0123456789ABCDEFabcdef"

/* The most bytes one command of any module sends or gets. */
#define CELL_TCP_PIECE          1460U

/* Encrypted connections of a module that counts them apart have this and their number. */
#define CELL_TCP_TLS            100U

/* A connection whose number the module has given to another one meanwhile. */
#define CELL_TCP_GONE           99U

/* ,"255.255.255.255",65535 */
#define CELL_PEER_SIZE          25U

/* The longest file that goes into the module's memory at once. */
#define CELL_FILE_MAX           10240U

/* How the modules differ: how long PWRKEY is pressed, how long a start may take, 4G or not,
   the command that ends a call, and the folder of the files. A press is as long as the
   slowest of the family needs. One that needs another time gets it in cell_config.h. */
#if (CELL_MODULE == CELL_MODULE_SIM800)

#define CELL_START_MS           15000U
#define CELL_LTE                0
#define CELL_HANG_UP            "ATH"
#define CELL_FOLDER             "C:\\User\\"
#ifndef CELL_PRESS_ON_MS
#define CELL_PRESS_ON_MS        1500U
#endif
#ifndef CELL_PRESS_OFF_MS
#define CELL_PRESS_OFF_MS       2000U
#endif

#elif (CELL_MODULE == CELL_MODULE_SIM7600)

#define CELL_START_MS           30000U
#define CELL_LTE                1
#define CELL_HANG_UP            "AT+CHUP"
#define CELL_DRIVE              "E:"
#define CELL_FOLDER             "E:/"
#ifndef CELL_PRESS_ON_MS
#define CELL_PRESS_ON_MS        500U
#endif
#ifndef CELL_PRESS_OFF_MS
#define CELL_PRESS_OFF_MS       3000U
#endif

#elif (CELL_MODULE == CELL_MODULE_A7670)

#define CELL_START_MS           30000U
#define CELL_LTE                1
#define CELL_HANG_UP            "AT+CHUP"
#define CELL_DRIVE              "C:"
#define CELL_FOLDER             "C:/"
#ifndef CELL_PRESS_ON_MS
#define CELL_PRESS_ON_MS        500U
#endif
#ifndef CELL_PRESS_OFF_MS
#define CELL_PRESS_OFF_MS       3000U
#endif

#else

#define CELL_START_MS           30000U
#define CELL_LTE                1
#define CELL_HANG_UP            "AT+CHUP"
#define CELL_FOLDER             ""
#ifndef CELL_PRESS_ON_MS
#define CELL_PRESS_ON_MS        2100U
#endif
#ifndef CELL_PRESS_OFF_MS
#define CELL_PRESS_OFF_MS       3200U
#endif

#endif

/* The rows every table of events begins with. */
#define CELL_EVENTS             {"RDY", cell_on_check}, \
                                {"+CREG:", cell_on_check}, \
                                {"+CEREG:", cell_on_check}, \
                                {"+CPIN:", cell_on_check}, \
                                {"SMS DONE", cell_on_check}, \
                                {"PB DONE", cell_on_check}, \
                                {"POWERED DOWN", cell_on_down}, \
                                {"<why> POWER DOWN", cell_on_down}

/* And those of a call. */
#define CELL_CALL_EVENTS        {"RING", cell_on_ring}, \
                                {"VOICE CALL:", cell_on_ring}, \
                                {"NO CARRIER", cell_on_ring}, \
                                {"NO ANSWER", cell_on_ring}, \
                                {"BUSY", cell_on_ring}

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* The UART, which CubeMX has in main.c or usart.c. main.h does not name it. */
extern UART_HandleTypeDef CELL_UART;

/* What the module sends by itself, and who gets it. In the file of each module. */
extern const atc_event_t cell_module_events[];

/*
 * ****************************************************************************************************
 * Private functions, of cell.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See whether a call may use the module now. First thing with the mutex.
 */
cell_err_t cell_begin(bool on);

/*****************************************************************************************************/
/**
 * @brief Send a command written as printf() does, with the answer in cell.priv.answer.
 */
cell_err_t cell_send(const char *expect, uint32_t timeout_ms, const char *format, ...)
    __attribute__((format(printf, 3, 4)));

/*****************************************************************************************************/
/**
 * @brief The same, with bytes that go out once the module asks for them.
 */
cell_err_t cell_send_data(const void *data, uint16_t len, const char *expect, uint32_t timeout_ms,
                          const char *format, ...) __attribute__((format(printf, 5, 6)));

/*****************************************************************************************************/
/**
 * @brief Send a command, and wait for what is expected.
 */
cell_err_t cell_run(const char *command, const void *data, uint16_t len, const char *expect,
                    char *answer, size_t size, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Let others run for a moment.
 */
void cell_rest(void);

/*****************************************************************************************************/
/**
 * @brief Let others run for some time.
 */
void cell_wait(uint32_t ms);

/*****************************************************************************************************/
/**
 * @brief See whether a time is over.
 */
bool cell_over(uint32_t start, uint32_t ms);

/*****************************************************************************************************/
/**
 * @brief See whether a text can stand between the quotes of a command.
 */
bool cell_plain(const char *text);

/*****************************************************************************************************/
/**
 * @brief Find a line of the last answer by its beginning.
 */
const char *cell_find(const char *name);

/*****************************************************************************************************/
/**
 * @brief Find a value in a line: behind the name and its colon, between commas.
 */
const char *cell_value(const char *line, uint32_t index);

/*****************************************************************************************************/
/**
 * @brief Read a number out of a line.
 */
int32_t cell_int(const char *line, uint32_t index);

/*****************************************************************************************************/
/**
 * @brief Copy a value out of a line, without its quotes.
 */
void cell_text(const char *line, uint32_t index, char *out, size_t size);

/*****************************************************************************************************/
/**
 * @brief Read a number, and go behind it.
 */
uint32_t cell_number(const char **text, uint32_t base);

/*****************************************************************************************************/
/**
 * @brief Read two hexadecimal digits.
 */
uint8_t cell_hex(const char *text);

/*****************************************************************************************************/
/**
 * @brief Add a character to a text in UTF-8.
 */
bool cell_utf8(char *out, size_t size, size_t *len, uint32_t code);

/*****************************************************************************************************/
/**
 * @brief Add characters that came as UCS2 in hexadecimal digits.
 */
bool cell_ucs2(char *out, size_t size, size_t *len, const char *hex, size_t count);

/*****************************************************************************************************/
/**
 * @brief See whether a text can be the name of a file.
 */
bool cell_is_name(const char *name);

#if (CELL_USE_CALL != 0) || (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief See how a call goes, and whom it is with, in the list the module has just answered with.
 */
cell_call_t cell_call_read(const char *name, char *number);
#endif

/*****************************************************************************************************/
/**
 * @brief Take what only one call may have at a time, if it is free.
 */
bool cell_claim(bool *taken);

/*****************************************************************************************************/
/**
 * @brief Say where raw bytes go from now on. NULL for nowhere.
 */
void cell_sink(void *data, uint16_t size);

/*****************************************************************************************************/
/**
 * @brief Event: raw bytes.
 */
void cell_on_data(atc_t *handle, const atc_message_t *message);

/*****************************************************************************************************/
/**
 * @brief Event: something changed, and has to be asked for.
 */
void cell_on_check(atc_t *handle, const atc_message_t *message);

/*****************************************************************************************************/
/**
 * @brief Event: the module goes off.
 */
void cell_on_down(atc_t *handle, const atc_message_t *message);

/*****************************************************************************************************/
/**
 * @brief Event: the internet is gone.
 */
void cell_on_offline(atc_t *handle, const atc_message_t *message);

/*****************************************************************************************************/
/**
 * @brief Turn a line with a reason in it into what a call returns.
 */
cell_err_t cell_reason(cell_err_t err, const char *name, uint32_t index);

#if (CELL_USE_SMS != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_sms.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Set the SIM card up for messages, and mark the places that may have some.
 */
cell_err_t cell_sms_setup(void);

/*****************************************************************************************************/
/**
 * @brief Read one message that waits.
 */
void cell_sms_watch(void);

/*****************************************************************************************************/
/**
 * @brief Hand a message to the user.
 */
void cell_sms_tell(void);

/*****************************************************************************************************/
/**
 * @brief Event: a message has come.
 */
void cell_on_sms(atc_t *handle, const atc_message_t *message);
#endif

#if (CELL_USE_CALL != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_call.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See how the call goes.
 */
void cell_call_watch(void);

/*****************************************************************************************************/
/**
 * @brief Tell the user how it goes.
 */
void cell_call_tell(void);

/*****************************************************************************************************/
/**
 * @brief Keep a key that was pressed at the other end.
 */
void cell_call_key(char key);

/*****************************************************************************************************/
/**
 * @brief Event: a call comes in, or one has ended.
 */
void cell_on_ring(atc_t *handle, const atc_message_t *message);
#endif

#if (CELL_USE_TCP != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_tcp.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Mark a connection, by the session it has in the module.
 */
void cell_tcp_mark(int32_t session, bool closed);

/*****************************************************************************************************/
/**
 * @brief A client has connected.
 */
void cell_tcp_came(int32_t number, const char *address);

/*****************************************************************************************************/
/**
 * @brief Read who it is, address and port.
 */
void cell_tcp_caller(cell_caller_t *caller, const char *text);

/*****************************************************************************************************/
/**
 * @brief Take every connection for closed.
 */
void cell_tcp_drop(void);

/*****************************************************************************************************/
/**
 * @brief Let clients come, when the user wants them and the module does not know it.
 */
cell_err_t cell_tcp_serve(void);
#endif

#if (CELL_USE_HTTP != 0) || (CELL_USE_FTP != 0) || (CELL_USE_MQTT != 0)

/*****************************************************************************************************/
/**
 * @brief Begin with a connection, or with the next thing to send on it.
 */
void cell_stream_begin(cell_stream_t *stream, uint8_t id);

/*****************************************************************************************************/
/**
 * @brief Put bytes on their way out. What goes wrong is said by cell_stream_flush().
 */
void cell_stream_put(cell_stream_t *stream, const void *data, size_t len);

/*****************************************************************************************************/
/**
 * @brief Send what is still there, and say how all of it went.
 */
cell_err_t cell_stream_flush(cell_stream_t *stream);
#endif

#if (CELL_USE_HTTP != 0) || (CELL_USE_FTP != 0)

/*****************************************************************************************************/
/**
 * @brief Put a text on its way out.
 */
void cell_stream_print(cell_stream_t *stream, const char *text);

/*****************************************************************************************************/
/**
 * @brief Read some bytes.
 */
cell_err_t cell_stream_read(cell_stream_t *stream, void *data, uint16_t size, uint16_t *len);

/*****************************************************************************************************/
/**
 * @brief Read a line, without its end.
 */
cell_err_t cell_stream_line(cell_stream_t *stream, char *line, size_t size);
#endif

#if (CELL_USE_MQTT != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_mqtt.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Read what the server sent, tell the user, and stay in touch.
 */
void cell_mqtt_watch(void);
#endif

#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_bt_common.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Wait until cell.priv.bt_waits is 0.
 */
cell_err_t cell_bt_until(uint32_t ms);

/*****************************************************************************************************/
/**
 * @brief Say that something has come, for the call that may wait for it.
 */
void cell_bt_done(uint8_t what);

/*****************************************************************************************************/
/**
 * @brief Take note of a device that was found.
 */
void cell_bt_found(const char *address, uint16_t id, const char *name, size_t len);

/*****************************************************************************************************/
/**
 * @brief Read an address, with colons or without, into one such as "00:1A:7D:DA:71:11".
 */
bool cell_bt_address(char *out, const char *text);

/*****************************************************************************************************/
/**
 * @brief Find the address in a line, which stands behind a name that may have anything in it.
 */
const char *cell_bt_behind(const char *line, uint32_t index, char *address);
#endif

#if (CELL_USE_BT != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_bt.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Turn it on again after a restart, and answer what the module asks.
 */
void cell_bt_watch(void);

/*****************************************************************************************************/
/**
 * @brief Take note that the module does not have it on.
 */
void cell_bt_drop(void);

/*****************************************************************************************************/
/**
 * @brief Take note that nobody is connected any more, of any kind.
 */
void cell_bt_alone(void);

/*****************************************************************************************************/
/**
 * @brief See whether Bluetooth can be used now. First thing with the mutex.
 */
cell_err_t cell_bt_begin(void);

/*****************************************************************************************************/
/**
 * @brief Take the device and the PIN that a call was given for it.
 */
cell_err_t cell_bt_aim(const char *address, const char *pin);

/*****************************************************************************************************/
/**
 * @brief Connect to a device, for one of CELL_BT_LINK and those below it.
 */
cell_err_t cell_bt_join(uint8_t kind, const bool *there, const char *address, const char *pin);

/*****************************************************************************************************/
/**
 * @brief Close a connection of that kind.
 */
cell_err_t cell_bt_leave(uint8_t kind, const bool *there);

/*****************************************************************************************************/
/**
 * @brief Read what came, and answer what the module wants to know.
 */
void cell_bt_look(void);

/*****************************************************************************************************/
/**
 * @brief Take note of a connection. One that is not ready cannot be used before its first bytes.
 */
void cell_bt_linked(const char *address, bool ready);

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more, or that there will be none.
 */
void cell_bt_unlinked(void);

/*****************************************************************************************************/
/**
 * @brief Keep bytes that came until the user reads them.
 */
void cell_bt_put(const void *data, size_t len);
#endif

#if (CELL_USE_BT_PHONE != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_bt_phone.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief See how the call of the phone goes.
 */
void cell_bt_phone_watch(void);

/*****************************************************************************************************/
/**
 * @brief Tell the user how it goes.
 */
void cell_bt_phone_tell(void);

/*****************************************************************************************************/
/**
 * @brief Take note of a phone.
 */
void cell_bt_phone_linked(const char *address);

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more.
 */
void cell_bt_phone_unlinked(void);

/*****************************************************************************************************/
/**
 * @brief Take note of a headset.
 */
void cell_bt_headset_linked(const char *address);

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more.
 */
void cell_bt_headset_unlinked(void);

/*****************************************************************************************************/
/**
 * @brief Event: something about the phone's call has changed.
 */
void cell_on_bt_phone(atc_t *handle, const atc_message_t *message);
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_bt_music.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Take note of a phone with music.
 */
void cell_bt_music_linked(const char *address);

/*****************************************************************************************************/
/**
 * @brief Take note that there is none any more.
 */
void cell_bt_music_unlinked(void);
#endif

#if (CELL_USE_BT_FILE != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_bt_file.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Tell the user of a file that came.
 */
void cell_bt_file_tell(void);

/*****************************************************************************************************/
/**
 * @brief Take note that nothing comes any more.
 */
void cell_bt_file_drop(void);
#endif

#if (CELL_USE_BT != 0) && (CELL_MODULE != CELL_MODULE_QUECTEL)
/*****************************************************************************************************/
/**
 * @brief Get the number of cell.priv.bt_target, and pair with it first if it has none.
 */
cell_err_t cell_bt_meet(uint8_t *id);

/*****************************************************************************************************/
/**
 * @brief Event: a device was found.
 */
void cell_on_bt_found(atc_t *handle, const atc_message_t *message);

/*****************************************************************************************************/
/**
 * @brief Event: the search is over.
 */
void cell_on_bt_scanned(atc_t *handle, const atc_message_t *message);

/*****************************************************************************************************/
/**
 * @brief Event: two devices have paired, or will not.
 */
void cell_on_bt_paired(atc_t *handle, const atc_message_t *message);
#endif

#if (CELL_USE_BLE != 0)
/*
 * ****************************************************************************************************
 * Private functions, of cell_ble.c
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Turn it on again after a restart, and answer what the module asks.
 */
void cell_ble_watch(void);

/*****************************************************************************************************/
/**
 * @brief Hand the values that came to the user. Without the mutex.
 */
void cell_ble_tell(void);

/*****************************************************************************************************/
/**
 * @brief Take note that the module does not have it on.
 */
void cell_ble_drop(void);

/*****************************************************************************************************/
/**
 * @brief Read what came, and answer what the module wants to know.
 */
void cell_ble_look(void);

/*****************************************************************************************************/
/**
 * @brief Take note of a device that was seen, with its name out of what it tells of itself.
 */
void cell_ble_seen(const char *address, uint16_t id, const char *raw);

/*****************************************************************************************************/
/**
 * @brief Take note of a connection. A call that waits for it goes on once it is ready.
 */
void cell_ble_linked(const char *address, uint8_t link, bool ready);

/*****************************************************************************************************/
/**
 * @brief Take note that it is over, or that there will be none.
 */
void cell_ble_unlinked(void);

/*****************************************************************************************************/
/**
 * @brief Take note of what the module wants to know.
 */
void cell_ble_asked(uint8_t what, uint16_t handle, uint16_t offset);

/*****************************************************************************************************/
/**
 * @brief Get ready for what the other device will say. Before the command.
 */
void cell_ble_expect(void);

/*****************************************************************************************************/
/**
 * @brief Take note of what it says, for the call that waits for it.
 */
void cell_ble_said(bool yes);

/*****************************************************************************************************/
/**
 * @brief Take note of a value, and of one that came by itself for the user.
 */
void cell_ble_came(cell_ble_char_t *one, const char *hex, bool tell);

/*****************************************************************************************************/
/**
 * @brief Find a characteristic by its UUID.
 */
cell_ble_char_t* cell_ble_named(const char *uuid);

/*****************************************************************************************************/
/**
 * @brief Find a characteristic by its number in the module.
 */
cell_ble_char_t* cell_ble_handled(uint16_t handle);

/*****************************************************************************************************/
/**
 * @brief Read a UUID into its digits: without dashes, in capitals, and as short as it gets.
 */
bool cell_ble_uuid(char *out, const char *text);

/*****************************************************************************************************/
/**
 * @brief Send a command that ends with bytes, two digits for each.
 */
cell_err_t cell_ble_send(const void *data, uint16_t len, const char *end, const char *format, ...);

#if (CELL_MODULE == CELL_MODULE_SIM7600)
/*****************************************************************************************************/
/**
 * @brief See whether a value can stand in a command as it is.
 */
bool cell_ble_is_text(const void *data, uint16_t len);
#endif
#endif

/*
 * ****************************************************************************************************
 * Private functions, of the file of each module
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What it needs after a start, besides what all of them need.
 */
void cell_module_setup(void);

/*****************************************************************************************************/
/**
 * @brief Tell it to go off.
 */
cell_err_t cell_module_off(void);

/*****************************************************************************************************/
/**
 * @brief Go on the internet with cell.priv.apn.
 */
cell_err_t cell_module_net_open(void);

/*****************************************************************************************************/
/**
 * @brief Leave the internet.
 */
cell_err_t cell_module_net_close(void);

/*****************************************************************************************************/
/**
 * @brief Get the address there into cell.data.address. An error says that there is none.
 */
cell_err_t cell_module_net_address(void);

/*****************************************************************************************************/
/**
 * @brief Set the clock from a time server.
 */
cell_err_t cell_module_time_sync(const char *server);

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Connect. Without a host, get ready for packets from anybody at that port of ours.
 */
cell_err_t cell_module_tcp_open(uint8_t id, const char *host, uint16_t port, bool tls);

/*****************************************************************************************************/
/**
 * @brief Send up to CELL_TCP_PIECE bytes, and say how many went. 0 while the module is full.
 */
cell_err_t cell_module_tcp_send(uint8_t id, const cell_peer_t *to, const void *data, uint16_t *len);

/*****************************************************************************************************/
/**
 * @brief Get up to size bytes into the sink.
 */
cell_err_t cell_module_tcp_receive(uint8_t id, uint16_t size);

/*****************************************************************************************************/
/**
 * @brief Close.
 */
cell_err_t cell_module_tcp_close(uint8_t id);

/*****************************************************************************************************/
/**
 * @brief Let clients connect to a port, 0 to stop.
 */
cell_err_t cell_module_tcp_listen(uint16_t port);

/*****************************************************************************************************/
/**
 * @brief Give the module the certificate that servers have to be signed with.
 */
cell_err_t cell_module_trust(const char *certificate, uint16_t len);
#endif

#if (CELL_USE_FILE != 0) || (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Write a file.
 */
cell_err_t cell_module_file_write(const char *name, const void *data, uint16_t len);
#endif

#if (CELL_USE_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Read some of a file into the sink.
 */
cell_err_t cell_module_file_read(const char *name, uint32_t offset, uint16_t size);

/*****************************************************************************************************/
/**
 * @brief Get the size of a file.
 */
cell_err_t cell_module_file_size(const char *name, uint32_t *size);

/*****************************************************************************************************/
/**
 * @brief Delete a file.
 */
cell_err_t cell_module_file_delete(const char *name);
#endif

#if (CELL_USE_AUDIO != 0)
/*****************************************************************************************************/
/**
 * @brief Record into a file.
 */
cell_err_t cell_module_record(const char *name, bool call);

/*****************************************************************************************************/
/**
 * @brief Play a file.
 */
cell_err_t cell_module_play(const char *name, bool call);

/*****************************************************************************************************/
/**
 * @brief Stop to record, or to play.
 */
cell_err_t cell_module_stop(bool recording);

/*****************************************************************************************************/
/**
 * @brief Event: the file has been played.
 */
void cell_on_played(atc_t *handle, const atc_message_t *message);
#endif

#if (CELL_USE_BT != 0)
/*****************************************************************************************************/
/**
 * @brief Turn Bluetooth on with cell.priv.bt_name and cell.priv.bt_pin. Whoever was connected is gone.
 */
cell_err_t cell_module_bt_on(void);

/*****************************************************************************************************/
/**
 * @brief Turn it off.
 */
cell_err_t cell_module_bt_off(void);

/*****************************************************************************************************/
/**
 * @brief Begin to look for devices, or stop. The end is an event.
 */
cell_err_t cell_module_bt_scan(bool on);

/*****************************************************************************************************/
/**
 * @brief Begin to connect to cell.priv.bt_target, for one of CELL_BT_LINK and those below it. How it went
 *        is an event.
 */
cell_err_t cell_module_bt_connect(uint8_t kind);

/*****************************************************************************************************/
/**
 * @brief Close the connection of that kind.
 */
cell_err_t cell_module_bt_disconnect(uint8_t kind);

/*****************************************************************************************************/
/**
 * @brief Send some bytes, and say how many went.
 */
cell_err_t cell_module_bt_send(const void *data, uint16_t *len);

/*****************************************************************************************************/
/**
 * @brief Forget every device that has paired.
 */
cell_err_t cell_module_bt_forget(void);

/*****************************************************************************************************/
/**
 * @brief Answer what the module wants to know, which is in what.
 */
void cell_module_bt_answer(uint8_t what);
#endif

/* Few modules have what comes now. The others go without it: the defaults, in the files that use them, say
   CELL_ERR_UNSUPPORTED. */
#if (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief Call a number with the phone, NULL for the last one.
 */
cell_err_t cell_module_bt_phone_dial(const char *number);

/*****************************************************************************************************/
/**
 * @brief Answer the phone's call.
 */
cell_err_t cell_module_bt_phone_answer(void);

/*****************************************************************************************************/
/**
 * @brief End it, or refuse it.
 */
cell_err_t cell_module_bt_phone_end(void);

/*****************************************************************************************************/
/**
 * @brief Send the tone of a key.
 */
cell_err_t cell_module_bt_phone_key(char key);

/*****************************************************************************************************/
/**
 * @brief Say how loud it is here, 0 to 15.
 */
cell_err_t cell_module_bt_phone_volume(uint8_t volume);

/*****************************************************************************************************/
/**
 * @brief Ask how the phone's call goes, for cell.data.
 */
void cell_module_bt_phone_look(void);

/*****************************************************************************************************/
/**
 * @brief Send the sound of calls to the headset that has just connected.
 */
void cell_module_bt_headset(void);
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*****************************************************************************************************/
/**
 * @brief Let the phone do something with its music.
 */
cell_err_t cell_module_bt_music(cell_bt_music_t what);
#endif

#if (CELL_USE_BT_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Begin to send a file to cell.priv.bt_target. Its end is an event.
 */
cell_err_t cell_module_bt_file(const char *name);
#endif

#if (CELL_USE_BT != 0) && (CELL_MODULE != CELL_MODULE_QUECTEL)
/*****************************************************************************************************/
/**
 * @brief Find cell.priv.bt_target among the devices that have paired.
 */
uint8_t cell_module_bt_known(void);
#endif

#if (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief Turn BLE on with cell.priv.ble_name, and with the services when it is not a client.
 */
cell_err_t cell_module_ble_on(void);

/*****************************************************************************************************/
/**
 * @brief Turn it off.
 */
cell_err_t cell_module_ble_off(void);

/*****************************************************************************************************/
/**
 * @brief Begin to look for devices, or stop.
 */
cell_err_t cell_module_ble_scan(bool on);

/*****************************************************************************************************/
/**
 * @brief Begin to connect to cell.priv.bt_target, which was just seen. How it went is an event.
 */
cell_err_t cell_module_ble_connect(void);

/*****************************************************************************************************/
/**
 * @brief Find the numbers of all characteristics in the device that is connected.
 */
cell_err_t cell_module_ble_find(void);

/*****************************************************************************************************/
/**
 * @brief Ask the other device to tell the values of a characteristic. Its answer ends CELL_BLE_DONE.
 */
cell_err_t cell_module_ble_listen(const cell_ble_char_t *one);

/*****************************************************************************************************/
/**
 * @brief Close the connection, or give up on one that is on its way.
 */
cell_err_t cell_module_ble_disconnect(void);

/*****************************************************************************************************/
/**
 * @brief Take the new value of a characteristic of ours, and tell it to whoever is connected.
 */
cell_err_t cell_module_ble_tell(const cell_ble_char_t *one);

/*****************************************************************************************************/
/**
 * @brief Write a characteristic of the other device. Its answer ends CELL_BLE_DONE.
 */
cell_err_t cell_module_ble_write(const cell_ble_char_t *one, const void *data, uint16_t len);

/*****************************************************************************************************/
/**
 * @brief Ask for the value of one. It ends CELL_BLE_DONE.
 */
cell_err_t cell_module_ble_read(const cell_ble_char_t *one);

/*****************************************************************************************************/
/**
 * @brief Answer what the module wants to know, which is in what.
 */
void cell_module_ble_answer(uint8_t what);
#endif

#endif /* CELL_PRIV_H */
