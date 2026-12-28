/**
 * @file        cell.h
 * @brief       SMS, calls, TCP, HTTP, MQTT, Bluetooth and more over 2G and 4G modules, on the STM32 HAL.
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

#ifndef CELL_H
#define CELL_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "atc.h"
#include "cell_config.h"
#include "cell_version.h"
#include "main.h"
#include "osal.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/** The modules CELL_MODULE can name. */
#define CELL_MODULE_SIM800      1
#define CELL_MODULE_SIM7600     2
#define CELL_MODULE_A7670       3
#define CELL_MODULE_QUECTEL     4

/** The ways CELL_POWER can name. */
#define CELL_POWER_SELF         1
#define CELL_POWER_KEY          2
#define CELL_POWER_SWITCH       3

/*
 * ****************************************************************************************************
 * Configuration checks
 * ****************************************************************************************************
*/

/* Checked here and never in cell_config.h. The part of that file between its USER
   CODE markers is the user's and survives every update, so a check in it could be
   edited away, and one added later would never reach it. */

#ifndef CELL_MODULE
#error "CELL_MODULE is not defined. Add it to cell_config.h"
#elif (CELL_MODULE != CELL_MODULE_SIM800) && (CELL_MODULE != CELL_MODULE_SIM7600) && \
      (CELL_MODULE != CELL_MODULE_A7670) && (CELL_MODULE != CELL_MODULE_QUECTEL)
#error "CELL_MODULE must be one of the CELL_MODULE_ values listed in cell_config.h"
#endif

#ifndef CELL_UART
#error "CELL_UART is not defined. Add it to cell_config.h"
#endif

#ifndef CELL_POWER
#error "CELL_POWER is not defined. Add it to cell_config.h"
#elif (CELL_POWER != CELL_POWER_SELF) && (CELL_POWER != CELL_POWER_KEY) && \
      (CELL_POWER != CELL_POWER_SWITCH)
#error "CELL_POWER must be one of the CELL_POWER_ values listed in cell_config.h"
#elif (CELL_POWER != CELL_POWER_SELF) && \
      (!defined(CELL_POWER_PORT) || !defined(CELL_POWER_PIN) || !defined(CELL_POWER_LEVEL))
#error "CELL_POWER_PORT, CELL_POWER_PIN or CELL_POWER_LEVEL is not defined. Add it to cell_config.h"
#endif

#ifndef CELL_AUTO_ON
#error "CELL_AUTO_ON is not defined. Add it to cell_config.h"
#elif (CELL_AUTO_ON != 0) && (CELL_AUTO_ON != 1)
#error "CELL_AUTO_ON must be 0 or 1"
#endif

#if !defined(CELL_USE_SMS) || !defined(CELL_USE_CALL) || !defined(CELL_USE_TCP) || \
    !defined(CELL_USE_HTTP) || !defined(CELL_USE_FTP) || !defined(CELL_USE_MQTT) || \
    !defined(CELL_USE_FILE) || !defined(CELL_USE_AUDIO)
#error "One of the CELL_USE_ settings is not defined. Add it to cell_config.h"
#elif ((CELL_USE_HTTP != 0) || (CELL_USE_FTP != 0) || (CELL_USE_MQTT != 0)) && (CELL_USE_TCP == 0)
#error "CELL_USE_HTTP, CELL_USE_FTP and CELL_USE_MQTT need CELL_USE_TCP"
#endif

/* Newer than the others. A cell_config.h from before it has none, and goes on without. */
#ifndef CELL_USE_UDP
#define CELL_USE_UDP            0
#elif (CELL_USE_UDP != 0) && (CELL_USE_TCP == 0)
#error "CELL_USE_UDP needs CELL_USE_TCP"
#endif

#ifndef CELL_USE_BT
#define CELL_USE_BT             0
#endif

#if (CELL_USE_BT != 0)
#ifndef CELL_BT_SIZE
#define CELL_BT_SIZE            256U
#elif (CELL_BT_SIZE < 64U) || (CELL_BT_SIZE > 32768U)
#error "CELL_BT_SIZE must be 64 to 32768"
#endif
#endif

/* What else a Bluetooth device can be, besides a serial port. */
#ifndef CELL_USE_BT_PHONE
#define CELL_USE_BT_PHONE       0
#endif
#ifndef CELL_USE_BT_MUSIC
#define CELL_USE_BT_MUSIC       0
#endif
#ifndef CELL_USE_BT_FILE
#define CELL_USE_BT_FILE        0
#endif

#if ((CELL_USE_BT_PHONE != 0) || (CELL_USE_BT_MUSIC != 0) || (CELL_USE_BT_FILE != 0)) && (CELL_USE_BT == 0)
#error "CELL_USE_BT_PHONE, CELL_USE_BT_MUSIC and CELL_USE_BT_FILE need CELL_USE_BT"
#endif

#ifndef CELL_USE_BLE
#define CELL_USE_BLE            0
#endif

#if (CELL_USE_BLE != 0)
#ifndef CELL_BLE_COUNT
#define CELL_BLE_COUNT          8U
#elif (CELL_BLE_COUNT < 1U) || (CELL_BLE_COUNT > 32U)
#error "CELL_BLE_COUNT must be 1 to 32"
#endif

#ifndef CELL_BLE_VALUE
#define CELL_BLE_VALUE          20U
#elif (CELL_BLE_VALUE < 20U) || (CELL_BLE_VALUE > 244U)
#error "CELL_BLE_VALUE must be 20 to 244"
#endif

#ifndef CELL_BLE_SIZE
#define CELL_BLE_SIZE           256U
#elif (CELL_BLE_SIZE < (CELL_BLE_VALUE + 2U)) || (CELL_BLE_SIZE > 32768U)
#error "CELL_BLE_SIZE must be CELL_BLE_VALUE + 2 to 32768"
#endif
#endif

#if (CELL_USE_SMS != 0)
#ifndef CELL_SMS_SIZE
#error "CELL_SMS_SIZE is not defined. Add it to cell_config.h"
#elif CELL_SMS_SIZE < 32U
#error "CELL_SMS_SIZE must be at least 32"
#endif
#endif

#if (CELL_USE_MQTT != 0)
#ifndef CELL_MQTT_SIZE
#error "CELL_MQTT_SIZE is not defined. Add it to cell_config.h"
#elif (CELL_MQTT_SIZE < 64U) || (CELL_MQTT_SIZE > 32768U)
#error "CELL_MQTT_SIZE must be 64 to 32768"
#endif
#endif

/* Everything that depends on the settings is below them. */

/** The smallest CELL_MEMORY_SIZE. Half of it holds one line, and that of a message has 380. One of
    Bluetooth may have about as many, and one of BLE 570. */
#if (CELL_USE_BLE != 0)
#define CELL_MEMORY_MIN         1200U
#elif (CELL_USE_SMS != 0) || (CELL_USE_BT != 0)
#define CELL_MEMORY_MIN         800U
#else
#define CELL_MEMORY_MIN         256U
#endif

#ifndef CELL_MEMORY_SIZE
#error "CELL_MEMORY_SIZE is not defined. Add it to cell_config.h"
#elif (CELL_MEMORY_SIZE < CELL_MEMORY_MIN) || (CELL_MEMORY_SIZE > 32768U)
#error "CELL_MEMORY_SIZE must be 256 to 32768, from 800 with SMS or Bluetooth, and from 1200 with BLE"
#endif

/** Connections at a time, TCP and UDP together. FTP takes two, HTTP and MQTT one each. */
#define CELL_TCP_COUNT          6U

/** Numbers the module has for connections, those of clients included. One of Quectel's twelve listens. */
#if (CELL_MODULE == CELL_MODULE_SIM800)
#define CELL_LINK_COUNT         6U
#elif (CELL_MODULE == CELL_MODULE_QUECTEL)
#define CELL_LINK_COUNT         11U
#else
#define CELL_LINK_COUNT         10U
#endif

/** Room for a phone number, or a name in its place, with its end. */
#define CELL_NUMBER_SIZE        24U

/** Parts of long messages that can wait for the rest of theirs. */
#define CELL_SMS_PARTS          12U

/** Room for the address of a Bluetooth device, and for its name, each with its end. */
#define CELL_BT_ADDRESS_SIZE    18U
#define CELL_BT_NAME_SIZE       32U

/** Room for the name of a file that came over Bluetooth, with its folder and its end. */
#define CELL_BT_FILE_SIZE       64U

#if (CELL_USE_BLE != 0)
/** What a row of services is: a service, or what one may do with a characteristic. These can be added up,
    and are those of the Bluetooth standard. */
#define CELL_BLE_SERVICE        0x01U /**< A service. The rows below it are its characteristics.    */
#define CELL_BLE_READ           0x02U /**< Its value can be read.                                   */
#define CELL_BLE_WRITE_FAST     0x04U /**< It can be written, and nobody says that it arrived.      */
#define CELL_BLE_WRITE          0x08U /**< It can be written, and the other end says so.            */
#define CELL_BLE_NOTIFY         0x10U /**< A new value goes to the client by itself.                */
#define CELL_BLE_INDICATE       0x20U /**< The same, and the client says that it arrived.           */
#endif

/** What the library itself has room for: a command, an answer, and a piece of HTTP or FTP. */
#if (CELL_USE_BLE != 0) && (CELL_BLE_VALUE > 72U)
#define CELL_COMMAND_SIZE       ((2U * CELL_BLE_VALUE) + 80U)
#else
#define CELL_COMMAND_SIZE       224U
#endif
#define CELL_ANSWER_SIZE        ((CELL_USE_SMS != 0) ? 400U : 160U)
#define CELL_STREAM_SIZE        128U

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief What a call returns. The first nine are those of atc.
 */
typedef enum
{
    CELL_ERR_NONE        = 0,  /**< Done.                                                          */
    CELL_ERR_INVALID     = 1,  /**< An argument out of range, or no cell_init() without an RTOS.   */
    CELL_ERR_BUSY        = 2,  /**< Called from cell_idle_cb(), or what it needs is in use.        */
    CELL_ERR_UART        = 3,  /**< The command did not go out.                                    */
    CELL_ERR_TIMEOUT     = 4,  /**< No answer in time, or nothing came in the time you gave.       */
    CELL_ERR_ERROR       = 5,  /**< The module refused. cell.data.error has the reason it gave.    */
    CELL_ERR_SIZE        = 6,  /**< It worked, but the answer is longer than its room, and cut.    */
    CELL_ERR_LOST        = 7,  /**< Bytes were lost on the way in: a slow loop, or it hangs.       */
    CELL_ERR_MUTEX       = 8,  /**< The RTOS could not make or take the mutex, or no cell_init().  */
    CELL_ERR_OFF         = 9,  /**< The module is off, or does not answer.                         */
    CELL_ERR_SIM         = 10, /**< No SIM card, or it does not work.                              */
    CELL_ERR_PIN         = 11, /**< The SIM card wants a PIN or a PUK, or refused the PIN.         */
    CELL_ERR_NETWORK     = 12, /**< Not registered, or not on the internet.                        */
    CELL_ERR_CLOSED      = 13, /**< The connection is over.                                        */
    CELL_ERR_REFUSED     = 14, /**< The server or the network said no. The reason is there too.    */
    CELL_ERR_UNSUPPORTED = 15, /**< This module cannot do it.                                      */

} cell_err_t;

/*****************************************************************************************************/
/**
 * @brief What cell_event_cb() is told.
 */
typedef enum
{
    CELL_EVENT_ON                = 1,  /**< The module is on and set up.                             */
    CELL_EVENT_OFF               = 2,  /**< It goes off, hangs or has restarted. If it holds the power
                                            of your device, save now what has to stay.               */
    CELL_EVENT_REGISTERED        = 3,  /**< A network has it: calls and messages work.               */
    CELL_EVENT_UNREGISTERED      = 4,  /**< No network has it any more.                              */
    CELL_EVENT_ONLINE            = 5,  /**< It is on the internet.                                   */
    CELL_EVENT_OFFLINE           = 6,  /**< It is not any more.                                      */
    CELL_EVENT_MQTT_CLOSED       = 7,  /**< The MQTT server is gone. Connect again when online.      */
    CELL_EVENT_PLAYED            = 8,  /**< The file of cell_audio_play() has ended.                 */
    CELL_EVENT_BT_CONNECTED      = 9,  /**< A Bluetooth device is connected.                         */
    CELL_EVENT_BT_CLOSED         = 10, /**< It is not any more.                                      */
    CELL_EVENT_BLE_CONNECTED     = 11, /**< A device is connected over BLE.                          */
    CELL_EVENT_BLE_CLOSED        = 12, /**< It is not any more.                                      */
    CELL_EVENT_PHONE_CONNECTED   = 13, /**< A phone is connected over Bluetooth, for its calls.      */
    CELL_EVENT_PHONE_CLOSED      = 14, /**< It is not any more.                                      */
    CELL_EVENT_HEADSET_CONNECTED = 15, /**< A Bluetooth headset has the sound of the module's calls. */
    CELL_EVENT_HEADSET_CLOSED    = 16, /**< It has it no more.                                       */
    CELL_EVENT_MUSIC_CONNECTED   = 17, /**< A phone is connected over Bluetooth, for its music.      */
    CELL_EVENT_MUSIC_CLOSED      = 18, /**< It is not any more.                                      */

} cell_event_t;

/*****************************************************************************************************/
/**
 * @brief A date and a time.
 */
typedef struct
{
    uint16_t year;   /**< Such as 2026.                                                            */
    uint8_t  month;  /**< 1 to 12.                                                                 */
    uint8_t  day;    /**< 1 to 31.                                                                 */
    uint8_t  hour;   /**< 0 to 23.                                                                 */
    uint8_t  minute; /**< 0 to 59.                                                                 */
    uint8_t  second; /**< 0 to 59.                                                                 */
    int8_t   zone;   /**< Quarters of an hour from UTC: 14 is +3:30. The time has it in already.   */

} cell_time_t;

#if (CELL_USE_SMS != 0)
/*****************************************************************************************************/
/**
 * @brief A message that came in.
 */
typedef struct
{
    char        number[CELL_NUMBER_SIZE]; /**< Who sent it: "+10000000000", or a name.             */
    cell_time_t time;                     /**< When the network got it.                            */
    bool        complete;                 /**< false when a part never came, or the text was cut.  */
    char        text[CELL_SMS_SIZE];      /**< The text, in UTF-8.                                 */

} cell_sms_t;
#endif

#if (CELL_USE_CALL != 0) || (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief How a call goes.
 */
typedef enum
{
    CELL_CALL_NONE     = 0, /**< There is none, or it is over.              */
    CELL_CALL_INCOMING = 1, /**< Somebody calls. Answer it, or end it.      */
    CELL_CALL_DIALING  = 2, /**< Yours is on its way.                       */
    CELL_CALL_RINGING  = 3, /**< It rings at the other end.                 */
    CELL_CALL_ACTIVE   = 4, /**< You can talk.                              */
    CELL_CALL_HELD     = 5, /**< On hold.                                   */

} cell_call_t;
#endif

#if (CELL_USE_HTTP != 0)
/*****************************************************************************************************/
/**
 * @brief What an HTTP server said before the content.
 */
typedef struct
{
    uint16_t status; /**< 200 for a page that is there, 404 for none.               */
    uint32_t length; /**< Bytes of content, UINT32_MAX when the server did not say. */

} cell_http_t;
#endif

#if (CELL_USE_MQTT != 0)
/*****************************************************************************************************/
/**
 * @brief How to connect to an MQTT server. Set what you do not need to 0 or NULL.
 */
typedef struct
{
    const char *host;        /**< The server's name or address.                                    */
    uint16_t   port;         /**< Its port. 1883 as a rule, 8883 with TLS.                         */
    bool       tls;          /**< Encrypted.                                                       */
    const char *id;          /**< Your device's name, one no other client of the server has.       */
    const char *user;        /**< The user, NULL for none.                                         */
    const char *password;    /**< The password, NULL for none.                                     */
    uint16_t   keep_alive;   /**< Seconds without a word until the server takes you for gone, 60 for
                                  example. 0 for never.                                            */
    bool       keep_session; /**< The server keeps your topics, and what came while you were gone. */
    const char *will_topic;  /**< Where the server tells the others that you are gone, or NULL.    */
    const char *will_text;   /**< What it tells them.                                              */
    uint8_t    will_qos;     /**< 0 or 1.                                                          */
    bool       will_retain;  /**< It keeps that for those who come later.                          */

} cell_mqtt_config_t;

/*****************************************************************************************************/
/**
 * @brief An MQTT message that came in, or a piece of one longer than CELL_MQTT_SIZE.
 */
typedef struct
{
    const char    *topic; /**< Its topic.                                                          */
    const uint8_t *data;  /**< The bytes, with a '\0' behind them that is not counted.             */
    uint16_t      len;    /**< How many are here.                                                  */
    uint32_t      offset; /**< How many came before these. 0 with the first ones.                  */
    uint32_t      left;   /**< How many more come after these. 0 with the last ones.               */
    bool          retain; /**< The server had kept it.                                             */

} cell_mqtt_message_t;
#endif

#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief A Bluetooth device that cell_bt_scan() or cell_ble_scan() has found.
 */
typedef struct
{
    char address[CELL_BT_ADDRESS_SIZE]; /**< Its address: "00:1A:7D:DA:71:11".                     */
    char name[CELL_BT_NAME_SIZE];       /**< Its name, in UTF-8. Cut when long, empty for unknown. */

} cell_bt_device_t;
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*****************************************************************************************************/
/**
 * @brief What cell_bt_music_control() can ask of a phone.
 */
typedef enum
{
    CELL_BT_MUSIC_STOP    = 0, /**< Stop.                                     */
    CELL_BT_MUSIC_PLAY    = 1, /**< Play, or go on.                           */
    CELL_BT_MUSIC_PAUSE   = 2, /**< Pause.                                    */
    CELL_BT_MUSIC_NEXT    = 3, /**< The next song.                            */
    CELL_BT_MUSIC_BACK    = 4, /**< The last one, or this one from the start. */
    CELL_BT_MUSIC_LOUDER  = 5, /**< One step louder.                          */
    CELL_BT_MUSIC_QUIETER = 6, /**< One step quieter.                         */

} cell_bt_music_t;
#endif

#if (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief A row of your table of services: a service, or a characteristic of the one above it.
 */
typedef struct
{
    const char *uuid; /**< "180F", or "6E400001-B5A3-F393-E0A9-E50E24DCCA9E". NULL ends the table. */
    uint8_t    what;  /**< CELL_BLE_SERVICE, or CELL_BLE_READ and those below it, added up.        */

} cell_ble_row_t;

/*****************************************************************************************************/
/**
 * @brief A value that came over BLE by itself.
 */
typedef struct
{
    const char    *uuid; /**< The characteristic, as your table has it.                            */
    const uint8_t *data; /**< The bytes, with a '\0' behind them that is not counted.              */
    uint16_t      len;   /**< How many.                                                            */
    bool          lost;  /**< Something before it did not fit into CELL_BLE_SIZE, or it is cut to
                              CELL_BLE_VALUE.                                                      */

} cell_ble_message_t;

/*****************************************************************************************************/
/**
 * @brief The library's: a characteristic.
 */
typedef struct
{
    const cell_ble_row_t *row;                 /**< Its row in the table.                             */
    uint16_t             handle;               /**< Its number in the module.                         */
    uint16_t             notify;               /**< The number that has to do with telling its value. */
    bool                 cut;                  /**< The value was longer than its room.               */
    uint8_t              len;                  /**< How long the value is.                            */
    uint8_t              data[CELL_BLE_VALUE]; /**< The value, with zeros behind it.                  */

} cell_ble_char_t;
#endif

/*****************************************************************************************************/
/**
 * @brief What you may read at any time.
 */
typedef struct
{
    bool        on;                       /**< The module answers and is set up.                   */
    bool        registered;               /**< A network has it.                                   */
    bool        roaming;                  /**< One that is not its own.                            */
    bool        online;                   /**< It is on the internet.                              */
    uint8_t     signal;                   /**< How strong the network is, 0 to 100.                */
    uint16_t    error;                    /**< The number of the last refusal, or 0.               */
    char        network[24];              /**< The network's name.                                 */
    char        address[16];              /**< Its IP address on the internet.                     */
#if (CELL_USE_CALL != 0)
    cell_call_t call;                     /**< How the call goes.                                  */
    char        number[CELL_NUMBER_SIZE]; /**< Whom it is with.                                    */
#endif
#if (CELL_USE_MQTT != 0)
    bool        mqtt;                     /**< The MQTT server is connected.                       */
#endif
#if (CELL_USE_BT != 0)
    bool        bt;                       /**< A Bluetooth device is connected.                    */
    char        bt_address[CELL_BT_ADDRESS_SIZE]; /**< Which one.                                  */
#endif
#if (CELL_USE_BT_PHONE != 0)
    bool        bt_phone;                 /**< A phone is connected, for its calls.                */
    char        bt_phone_address[CELL_BT_ADDRESS_SIZE]; /**< Which one.                            */
    cell_call_t bt_call;                  /**< How its call goes.                                  */
    char        bt_number[CELL_NUMBER_SIZE]; /**< Whom that is with, empty when nobody says.       */
    bool        bt_headset;               /**< A headset is connected, for the module's calls.     */
    char        bt_headset_address[CELL_BT_ADDRESS_SIZE]; /**< Which one.                          */
#endif
#if (CELL_USE_BT_MUSIC != 0)
    bool        bt_music;                 /**< A phone is connected, for its music.                */
    char        bt_music_address[CELL_BT_ADDRESS_SIZE]; /**< Which one.                            */
    bool        bt_playing;               /**< Its music plays.                                    */
#endif
#if (CELL_USE_BLE != 0)
    bool        ble;                      /**< A device is connected over BLE.                     */
    char        ble_address[CELL_BT_ADDRESS_SIZE]; /**< Which one.                                 */
#endif

} cell_data_t;

/*****************************************************************************************************/
/**
 * @brief What the module and the SIM card are. Filled by cell_on().
 */
typedef struct
{
    char model[24];   /**< Such as "SIMCOM_SIM800C".                   */
    char version[40]; /**< Its firmware.                               */
    char imei[16];    /**< The module's own number.                    */
    char imsi[16];    /**< The SIM card's own number, not the phone's. */

} cell_info_t;

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief The other end, where it came to you: a client, or whoever sent a packet.
 */
typedef struct
{
    char     address[16]; /**< Its IP address. Empty when the module does not say. */
    uint16_t port;        /**< Its port, and 0 when the module does not say.       */

} cell_peer_t;

/*****************************************************************************************************/
/**
 * @brief The library's: the same, as short as it gets.
 */
typedef struct
{
    uint8_t  address[4]; /**< The four numbers of it.             */
    uint16_t port;       /**< Its port.                           */
    bool     here;       /**< There is one.                       */
    bool     closed;     /**< A client that has closed already.   */

} cell_caller_t;

/*****************************************************************************************************/
/**
 * @brief The library's: one connection.
 */
typedef struct
{
    bool     open;    /**< It is somebody's.                                      */
    bool     tls;     /**< Encrypted.                                             */
    bool     udp;     /**< Packets, not TCP.                                      */
    bool     anybody; /**< Packets from and to anybody, not one server.           */
    bool     waiting; /**< The module has bytes for it, or may have.              */
    bool     closed;  /**< The other end closed it.                               */
    uint8_t  session; /**< Its number in the module, when that is another.        */
    uint32_t asked;   /**< HAL_GetTick() when the module was asked for bytes.     */

} cell_tcp_t;
#endif

#if (CELL_USE_HTTP != 0) || (CELL_USE_FTP != 0) || (CELL_USE_MQTT != 0)
/*****************************************************************************************************/
/**
 * @brief The library's: a connection with some bytes of it, on their way out or in.
 */
typedef struct
{
    uint8_t    id;                     /**< The connection.                        */
    cell_err_t err;                    /**< What went wrong on the way out.        */
    uint16_t   len;                    /**< Bytes in data.                         */
    uint16_t   pos;                    /**< The next one to read.                  */
    uint8_t    data[CELL_STREAM_SIZE]; /**< The bytes.                             */

} cell_stream_t;
#endif

#if (CELL_USE_SMS != 0)
/*****************************************************************************************************/
/**
 * @brief The library's: a part of a long message that lies on the SIM card.
 */
typedef struct
{
    uint8_t  total;  /**< Parts the message has. 0 for a free row.     */
    uint8_t  part;   /**< Which one this is, 1 for the first.          */
    uint8_t  index;  /**< Where it lies.                               */
    uint16_t ref;    /**< The number all parts of one message have.    */
    uint32_t sender; /**< Made from the number of the sender.          */
    uint32_t start;  /**< HAL_GetTick() when it was found.             */

} cell_sms_part_t;
#endif

/*****************************************************************************************************/
/**
 * @brief What the library keeps for itself. Not yours to read or to change.
 */
typedef struct
{
    atc_t              atc;                        /**< The commands.                              */
    osal_mutex_t       mutex;                      /**< Lets one call have the module at a time.   */

    /* cell_init() begins with zeros from here on. */
    bool               ready;                      /**< false until cell_init() works.             */
    bool               idle;                       /**< cell_idle_cb() runs.                       */

    char               command[CELL_COMMAND_SIZE]; /**< The command that goes out.                 */
    char               answer[CELL_ANSWER_SIZE];   /**< What came back.                            */
    uint8_t            *sink;                      /**< Where raw bytes go, NULL for nowhere.      */
    uint16_t           sink_size;                  /**< The room there.                            */
    uint16_t           sink_len;                   /**< How many came.                             */

    bool               wanted;                     /**< The user wants it on.                      */
    bool               down;                       /**< It said that it goes off.                  */
    bool               gone;                       /**< And did so while this call used it.        */
    bool               check;                      /**< Something changed. Ask now.                */
    uint8_t            missed;                     /**< Times in a row that it did not answer.     */
    uint32_t           checked;                    /**< HAL_GetTick() of the last look at it.      */
    uint32_t           tried;                      /**< And of the last try to turn it on.         */
    char               pin[9];                     /**< The PIN, for when it restarts.             */
    bool               pin_refused;                /**< Never try that one again.                  */

    bool               net;                        /**< The user wants the internet.               */
    uint32_t           net_tried;                  /**< HAL_GetTick() of the last try to get it.   */
    char               apn[64];                    /**< The way there.                             */
    char               user[32];                   /**< The user for it.                           */
    char               password[32];               /**< The password for it.                       */

    bool               told_on;                    /**< What cell_event_cb() was told last.        */
    bool               told_registered;            /**< And of the network.                        */
    bool               told_online;                /**< And of the internet.                       */

#if (CELL_USE_SMS != 0)
    cell_sms_t         sms;                        /**< The message being read.                    */
    bool               sms_ready;                  /**< It is to be handed to the user.            */
    bool               sms_telling;                /**< cell_sms_cb() runs.                        */
    uint8_t            sms_waiting[32];            /**< A bit for each place that may have one.    */
    cell_sms_part_t    sms_parts[CELL_SMS_PARTS];  /**< Parts that wait for the others.            */
    uint8_t            sms_ref;                    /**< The number of the last long one sent.      */
#endif

#if (CELL_USE_CALL != 0)
    bool               ring;                       /**< There is a call, or was one just now.      */
    uint32_t           ring_asked;                 /**< HAL_GetTick() when it was looked at.       */
    cell_call_t        told_call;                  /**< What cell_call_cb() was told last.         */
    char               keys[8];                    /**< Keys pressed at the other end.             */
    uint8_t            key_in;                     /**< Where the next one goes.                   */
    uint8_t            key_out;                    /**< The next one to tell of.                   */
#endif

#if (CELL_USE_TCP != 0)
    cell_tcp_t         tcp[CELL_TCP_COUNT];        /**< The connections.                           */
    cell_caller_t      callers[CELL_LINK_COUNT];   /**< Clients nobody took yet, by their number.  */
    cell_caller_t      from;                       /**< Who sent the packet that was read last.    */
    uint16_t           listen;                     /**< The port the user wants clients at, or 0.  */
    bool               listens;                    /**< And the module lets them come.             */
    bool               tls_check;                  /**< Check the server with the certificate.     */
#endif

#if (CELL_USE_HTTP != 0)
    bool               http_open;                  /**< An exchange is under way.                  */
    bool               http_chunked;               /**< The content comes in pieces.               */
    bool               http_first;                 /**< And this will be the first one.            */
    uint32_t           http_left;                  /**< Bytes still to come, of it or of a piece.  */
    cell_stream_t      http;                       /**< Its connection.                            */
#endif

#if (CELL_USE_FTP != 0)
    bool               ftp_open;                   /**< A server is there.                         */
    bool               ftp_moving;                 /**< A file is on its way.                      */
    uint8_t            ftp_data;                   /**< The connection of the file.                */
    char               ftp_host[64];               /**< The server.                                */
    cell_stream_t      ftp;                        /**< The connection of the commands.            */
#endif

#if (CELL_USE_MQTT != 0)
    uint8_t             mqtt_id;                   /**< The connection.                            */
    bool                mqtt_open;                 /**< It is there.                               */
    bool                mqtt_reading;              /**< Somebody reads it.                         */
    bool                mqtt_telling;              /**< cell_mqtt_cb() runs.                       */
    uint8_t             mqtt_data[CELL_MQTT_SIZE + 1U]; /**< What came in, from the start of a packet. */
    uint16_t            mqtt_len;                  /**< How many bytes.                            */
    uint16_t            mqtt_body;                 /**< Where the content of a message begins, 0 while
                                                        there is none.                             */
    uint32_t            mqtt_skip;                 /**< Bytes to drop: too long to keep.           */
    cell_mqtt_message_t mqtt_message;              /**< The message.                               */
    uint16_t            mqtt_receipt;              /**< The number to confirm it with, or 0.       */
    bool                mqtt_asking;               /**< Somebody waits for an answer.              */
    uint8_t             mqtt_answer;               /**< Its kind, 0 once it is there.              */
    uint8_t             mqtt_code;                 /**< What it says.                              */
    uint16_t            mqtt_request;              /**< The number of the request.                 */
    uint32_t            mqtt_keep;                 /**< Milliseconds until a sign of life, or 0.   */
    uint32_t            mqtt_sent;                 /**< HAL_GetTick() of the last packet out.      */
    bool                mqtt_pinged;               /**< A sign of life has no answer yet.          */
    uint32_t            mqtt_ping;                 /**< HAL_GetTick() when it went out.            */
    bool                told_mqtt;                 /**< What cell_event_cb() was told last.        */
#endif

#if (CELL_USE_AUDIO != 0)
    bool               recording;                  /**< cell_audio_record() runs.                  */
    bool               playing;                    /**< cell_audio_play() runs.                    */
    bool               played;                     /**< It has ended, and nobody was told.         */
#endif

#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)
    uint8_t            bt_waits;                   /**< What a call waits for, 0 once it is there. */
    char               bt_target[CELL_BT_ADDRESS_SIZE]; /**< The device that is looked for.        */
    uint16_t           bt_id;                      /**< Its number in the module.                  */
    cell_bt_device_t   *bt_list;                   /**< Where the devices go that are found.       */
    uint8_t            bt_size;                    /**< The room there.                            */
    uint8_t            bt_count;                   /**< How many are in it.                        */
#endif

#if (CELL_USE_BT != 0)
    bool               bt_wanted;                  /**< The user wants Bluetooth.                  */
    bool               bt_ready;                   /**< And the module has it on.                  */
    uint32_t           bt_tried;                   /**< HAL_GetTick() when that was tried last.    */
    char               bt_name[19];                /**< The name others see.                       */
    char               bt_pin[5];                  /**< The PIN they need, or empty.               */
    char               bt_key[17];                 /**< That of the device to connect to, or empty. */
    uint8_t            bt_links[4];                /**< Those of the connections, of each kind.    */
    uint8_t            bt_known;                   /**< How many devices have paired.              */
    uint8_t            bt_asks;                    /**< What the module wants to know, or 0.       */
    bool               bt_first;                   /**< The first bytes have yet to come.          */
    uint8_t            bt_data[CELL_BT_SIZE];      /**< Bytes that came, round and round.          */
    uint16_t           bt_out;                     /**< The next one to read.                      */
    uint16_t           bt_len;                     /**< How many there are.                        */
    bool               bt_lost;                    /**< Some did not fit.                          */
    bool               told_bt;                    /**< What cell_event_cb() was told last.        */
#endif

#if (CELL_USE_BT_PHONE != 0)
    bool               bt_phone_new;               /**< It was not asked for anything yet.         */
    bool               bt_headset_new;             /**< It has to get the sound of calls.          */
    bool               bt_phone_look;              /**< It has a call, or had one just now.        */
    uint32_t           bt_phone_asked;             /**< HAL_GetTick() when that was looked at.     */
    uint8_t            bt_phone_says[3];           /**< A call, one that begins, one on hold.      */
    cell_call_t        told_bt_call;               /**< What cell_bt_phone_cb() was told last.     */
    bool               told_bt_phone;              /**< And cell_event_cb() of the phone.          */
    bool               told_bt_headset;            /**< And of the headset.                        */
#endif

#if (CELL_USE_BT_MUSIC != 0)
    bool               told_bt_music;              /**< What cell_event_cb() was told last.        */
#endif

#if (CELL_USE_BT_FILE != 0)
    char               bt_file[CELL_BT_FILE_SIZE]; /**< The file that comes, or has come.          */
    bool               bt_file_comes;              /**< It is on its way.                          */
    bool               bt_file_here;               /**< It is here, and nobody was told.           */
    bool               bt_file_sent;               /**< The one that went out has arrived.         */
#endif

#if (CELL_USE_BLE != 0)
    bool                 ble_wanted;               /**< The user wants BLE.                        */
    bool                 ble_ready;                /**< And the module has it on.                  */
    uint32_t             ble_tried;                /**< HAL_GetTick() when that was tried last.    */
    char                 ble_name[19];             /**< The name others see.                       */
    bool                 ble_client;               /**< It uses the services of others.            */
    const cell_ble_row_t *ble_rows;                /**< The user's table, NULL for none yet.       */
    cell_ble_char_t      ble_chars[CELL_BLE_COUNT]; /**< The characteristics in it.                */
    uint8_t              ble_count;                /**< How many.                                  */
    uint8_t              ble_link;                 /**< The module's number of the connection.     */
    bool                 ble_refused;              /**< The other device has said no.              */
    uint8_t              ble_asks;                 /**< What the module wants to know, or 0.       */
    uint16_t             ble_handle;               /**< And about which characteristic.            */
    uint16_t             ble_offset;               /**< From which byte on.                        */
    uint8_t              ble_data[CELL_BLE_SIZE];  /**< Values that came: which, how long, bytes.  */
    uint16_t             ble_len;                  /**< Bytes in there.                            */
    bool                 ble_lost;                 /**< One did not fit, or not all of it.         */
    bool                 told_ble;                 /**< What cell_event_cb() was told last.        */
#endif

} cell_priv_t;

/*****************************************************************************************************/
/**
 * @brief The module. There is one, the global cell, and it is the library's to fill.
 */
typedef struct
{
    cell_data_t data; /**< What you may read at any time. */
    cell_info_t info; /**< What the module is.            */
    cell_priv_t priv; /**< The library's own.             */

} cell_t;

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/** The module: cell.data.signal, cell.info.imei and the like. */
extern cell_t cell;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Take the UART of the module, and start to receive. Once, before anything else.
 */
cell_err_t cell_init(void);

/*****************************************************************************************************/
/**
 * @brief Keep the receiver going. Call it from HAL_UARTEx_RxEventCallback().
 */
void cell_irq(uint16_t size);

/*****************************************************************************************************/
/**
 * @brief Look after the module and call your callbacks. In every pass of the loop, or in one task.
 */
void cell_process(void);

/*****************************************************************************************************/
/**
 * @brief Turn the module on, and set it and the SIM card up.
 */
cell_err_t cell_on(const char *pin);

/*****************************************************************************************************/
/**
 * @brief Turn the module off.
 */
cell_err_t cell_off(void);

/*****************************************************************************************************/
/**
 * @brief Wait until a network has the module.
 */
cell_err_t cell_register(uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Go on the internet.
 */
cell_err_t cell_net_open(const char *apn, const char *user, const char *password);

/*****************************************************************************************************/
/**
 * @brief Leave the internet.
 */
cell_err_t cell_net_close(void);

/*****************************************************************************************************/
/**
 * @brief Read the module's clock, which the network sets.
 */
cell_err_t cell_time_get(cell_time_t *time);

/*****************************************************************************************************/
/**
 * @brief Set the module's clock to UTC from a time server, for a network that does not set it.
 */
cell_err_t cell_time_sync(const char *server);

/*****************************************************************************************************/
/**
 * @brief Send a code such as *100# to the network, and get its text in UTF-8.
 */
cell_err_t cell_ussd(const char *code, char *answer, size_t size);

/*****************************************************************************************************/
/**
 * @brief Send any AT command, and get its answer.
 */
cell_err_t cell_command(const char *command, const char *expect, char *answer, size_t size,
                        uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Send any AT command, bytes once the module asks for them, and get the answer.
 */
cell_err_t cell_command_data(const char *command, const void *data, uint16_t len, const char *expect,
                             char *answer, size_t size, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Something changed. Does nothing until you write your own.
 */
void cell_event_cb(cell_event_t event);

/*****************************************************************************************************/
/**
 * @brief A call of the library waits, without an RTOS. Does nothing until you write your own.
 */
void cell_idle_cb(void);

#if (CELL_USE_SMS != 0)
/*****************************************************************************************************/
/**
 * @brief Send a message of any length, in UTF-8.
 */
cell_err_t cell_sms_send(const char *number, const char *text);

/*****************************************************************************************************/
/**
 * @brief A message came in. Does nothing until you write your own.
 */
void cell_sms_cb(const cell_sms_t *sms);
#endif

#if (CELL_USE_CALL != 0)
/*****************************************************************************************************/
/**
 * @brief Call a number.
 */
cell_err_t cell_call_dial(const char *number);

/*****************************************************************************************************/
/**
 * @brief Answer the call that comes in.
 */
cell_err_t cell_call_answer(void);

/*****************************************************************************************************/
/**
 * @brief End the call, or refuse the one that comes in.
 */
cell_err_t cell_call_end(void);

/*****************************************************************************************************/
/**
 * @brief Send the tones of keys during a call.
 */
cell_err_t cell_call_keys(const char *keys);

/*****************************************************************************************************/
/**
 * @brief A call goes another way. Does nothing until you write your own.
 */
void cell_call_cb(cell_call_t call, const char *number);

/*****************************************************************************************************/
/**
 * @brief A key was pressed at the other end. Does nothing until you write your own.
 */
void cell_call_key_cb(char key);
#endif

#if (CELL_USE_TCP != 0)
/*****************************************************************************************************/
/**
 * @brief Connect to a server.
 */
cell_err_t cell_tcp_open(uint8_t *id, const char *host, uint16_t port, bool tls);

/*****************************************************************************************************/
/**
 * @brief Send bytes.
 */
cell_err_t cell_tcp_send(uint8_t id, const void *data, size_t len);

/*****************************************************************************************************/
/**
 * @brief Get the bytes there are, or wait for some.
 */
cell_err_t cell_tcp_receive(uint8_t id, void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Close a connection.
 */
cell_err_t cell_tcp_close(uint8_t id);

/*****************************************************************************************************/
/**
 * @brief Be a server: let clients connect to a port, 0 to stop.
 */
cell_err_t cell_tcp_listen(uint16_t port);

/*****************************************************************************************************/
/**
 * @brief Take the next client, or wait for one.
 */
cell_err_t cell_tcp_accept(uint8_t *id, cell_peer_t *from, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Say who has to have signed the certificate of a server, for TLS from here on.
 */
cell_err_t cell_tls_trust(const char *certificate);
#endif

#if (CELL_USE_UDP != 0)
/*****************************************************************************************************/
/**
 * @brief Get ready to exchange packets with a server.
 */
cell_err_t cell_udp_open(uint8_t *id, const char *host, uint16_t port);

/*****************************************************************************************************/
/**
 * @brief Send one packet.
 */
cell_err_t cell_udp_send(uint8_t id, const void *data, uint16_t len);

/*****************************************************************************************************/
/**
 * @brief Get a packet, or wait for one.
 */
cell_err_t cell_udp_receive(uint8_t id, void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Be done with it.
 */
cell_err_t cell_udp_close(uint8_t id);

/*****************************************************************************************************/
/**
 * @brief Get ready for packets from anybody, at a port of yours.
 */
cell_err_t cell_udp_listen(uint8_t *id, uint16_t port);

/*****************************************************************************************************/
/**
 * @brief Send one packet to somebody.
 */
cell_err_t cell_udp_send_to(uint8_t id, const cell_peer_t *to, const void *data, uint16_t len);

/*****************************************************************************************************/
/**
 * @brief Get a packet, or wait for one, and see who sent it.
 */
cell_err_t cell_udp_receive_from(uint8_t id, cell_peer_t *from, void *data, uint16_t size, uint16_t *len,
                                 uint32_t timeout_ms);
#endif

#if (CELL_USE_HTTP != 0)
/*****************************************************************************************************/
/**
 * @brief Get a page as text.
 */
cell_err_t cell_http_get(const char *url, char *answer, size_t size, uint16_t *status);

/*****************************************************************************************************/
/**
 * @brief Send content to a page, and get what it says as text.
 */
cell_err_t cell_http_post(const char *url, const char *type, const void *content, size_t len,
                          char *answer, size_t size, uint16_t *status);

/*****************************************************************************************************/
/**
 * @brief Begin an exchange of any kind, for content of any length.
 */
cell_err_t cell_http_open(const char *method, const char *url, const char *headers, const void *content,
                          size_t len, cell_http_t *answer);

/*****************************************************************************************************/
/**
 * @brief Get the next piece of the content.
 */
cell_err_t cell_http_read(void *data, uint16_t size, uint16_t *len);

/*****************************************************************************************************/
/**
 * @brief End the exchange.
 */
cell_err_t cell_http_close(void);
#endif

#if (CELL_USE_FTP != 0)
/*****************************************************************************************************/
/**
 * @brief Connect to an FTP server.
 */
cell_err_t cell_ftp_open(const char *host, uint16_t port, const char *user, const char *password);

/*****************************************************************************************************/
/**
 * @brief Send a command of FTP: DELE, MKD, RMD or CWD, and its path.
 */
cell_err_t cell_ftp_command(const char *command, const char *path);

/*****************************************************************************************************/
/**
 * @brief Get the size of a file.
 */
cell_err_t cell_ftp_size(const char *path, uint32_t *size);

/*****************************************************************************************************/
/**
 * @brief Begin to get a file.
 */
cell_err_t cell_ftp_get(const char *path);

/*****************************************************************************************************/
/**
 * @brief Get the next piece of it.
 */
cell_err_t cell_ftp_read(void *data, uint16_t size, uint16_t *len);

/*****************************************************************************************************/
/**
 * @brief Begin to send a file, a new one or more of one that is there.
 */
cell_err_t cell_ftp_put(const char *path, bool append);

/*****************************************************************************************************/
/**
 * @brief Send the next piece of it.
 */
cell_err_t cell_ftp_write(const void *data, size_t len);

/*****************************************************************************************************/
/**
 * @brief End the file, and learn whether the server has it.
 */
cell_err_t cell_ftp_end(void);

/*****************************************************************************************************/
/**
 * @brief Leave the server.
 */
cell_err_t cell_ftp_close(void);
#endif

#if (CELL_USE_MQTT != 0)
/*****************************************************************************************************/
/**
 * @brief Connect to an MQTT server.
 */
cell_err_t cell_mqtt_connect(const cell_mqtt_config_t *config);

/*****************************************************************************************************/
/**
 * @brief Send a message to a topic.
 */
cell_err_t cell_mqtt_publish(const char *topic, const void *data, size_t len, uint8_t qos, bool retain);

/*****************************************************************************************************/
/**
 * @brief Ask for the messages of a topic.
 */
cell_err_t cell_mqtt_subscribe(const char *topic, uint8_t qos);

/*****************************************************************************************************/
/**
 * @brief Ask for no more messages of a topic.
 */
cell_err_t cell_mqtt_unsubscribe(const char *topic);

/*****************************************************************************************************/
/**
 * @brief Leave the MQTT server.
 */
cell_err_t cell_mqtt_disconnect(void);

/*****************************************************************************************************/
/**
 * @brief A message came in. Does nothing until you write your own.
 */
void cell_mqtt_cb(const cell_mqtt_message_t *message);
#endif

#if (CELL_USE_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Write a file in the module's memory, in place of one with that name.
 */
cell_err_t cell_file_write(const char *name, const void *data, uint16_t len);

/*****************************************************************************************************/
/**
 * @brief Read some of a file in the module's memory.
 */
cell_err_t cell_file_read(const char *name, uint32_t offset, void *data, uint16_t size, uint16_t *len);

/*****************************************************************************************************/
/**
 * @brief Get the size of a file in the module's memory.
 */
cell_err_t cell_file_size(const char *name, uint32_t *size);

/*****************************************************************************************************/
/**
 * @brief Delete a file in the module's memory.
 */
cell_err_t cell_file_delete(const char *name);
#endif

#if (CELL_USE_AUDIO != 0)
/*****************************************************************************************************/
/**
 * @brief Record the microphone or the call into a file in the module's memory.
 */
cell_err_t cell_audio_record(const char *name, bool call);

/*****************************************************************************************************/
/**
 * @brief Play a file of the module's memory, to the speaker or into the call.
 */
cell_err_t cell_audio_play(const char *name, bool call);

/*****************************************************************************************************/
/**
 * @brief Stop to record or to play.
 */
cell_err_t cell_audio_stop(void);
#endif

#if (CELL_USE_BT != 0)
/*****************************************************************************************************/
/**
 * @brief Turn Bluetooth on, so that others see the module by a name and can connect.
 */
cell_err_t cell_bt_on(const char *name, const char *pin);

/*****************************************************************************************************/
/**
 * @brief Turn Bluetooth off.
 */
cell_err_t cell_bt_off(void);

/*****************************************************************************************************/
/**
 * @brief Look for devices nearby, which takes 10 to 15 seconds.
 */
cell_err_t cell_bt_scan(cell_bt_device_t *devices, uint8_t size, uint8_t *count);

/*****************************************************************************************************/
/**
 * @brief Connect to a device, and pair with it before that if need be.
 */
cell_err_t cell_bt_connect(const char *address, const char *pin);

/*****************************************************************************************************/
/**
 * @brief Close the connection.
 */
cell_err_t cell_bt_disconnect(void);

/*****************************************************************************************************/
/**
 * @brief Send bytes to the device that is connected.
 */
cell_err_t cell_bt_send(const void *data, size_t len);

/*****************************************************************************************************/
/**
 * @brief Get the bytes there are, or wait for some.
 */
cell_err_t cell_bt_receive(void *data, uint16_t size, uint16_t *len, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Forget every device that has paired.
 */
cell_err_t cell_bt_forget(void);
#endif

#if (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief Connect to a phone, to be its hands-free set.
 */
cell_err_t cell_bt_phone_connect(const char *address, const char *pin);

/*****************************************************************************************************/
/**
 * @brief Close that connection.
 */
cell_err_t cell_bt_phone_disconnect(void);

/*****************************************************************************************************/
/**
 * @brief Call a number with the phone, or once more the one it called last.
 */
cell_err_t cell_bt_phone_dial(const char *number);

/*****************************************************************************************************/
/**
 * @brief Answer the call that comes in on the phone.
 */
cell_err_t cell_bt_phone_answer(void);

/*****************************************************************************************************/
/**
 * @brief End the phone's call, or refuse the one that comes in.
 */
cell_err_t cell_bt_phone_end(void);

/*****************************************************************************************************/
/**
 * @brief Send the tones of keys during the phone's call.
 */
cell_err_t cell_bt_phone_keys(const char *keys);

/*****************************************************************************************************/
/**
 * @brief Say how loud the phone's calls are here.
 */
cell_err_t cell_bt_phone_volume(uint8_t percent);

/*****************************************************************************************************/
/**
 * @brief The phone's call goes another way. Does nothing until you write your own.
 */
void cell_bt_phone_cb(cell_call_t call, const char *number);

/*****************************************************************************************************/
/**
 * @brief Connect to a headset, which gets the sound of the module's own calls.
 */
cell_err_t cell_bt_headset_connect(const char *address, const char *pin);

/*****************************************************************************************************/
/**
 * @brief Close that connection. The sound comes back to the module.
 */
cell_err_t cell_bt_headset_disconnect(void);
#endif

#if (CELL_USE_BT_MUSIC != 0)
/*****************************************************************************************************/
/**
 * @brief Connect to a phone, to be its speaker.
 */
cell_err_t cell_bt_music_connect(const char *address, const char *pin);

/*****************************************************************************************************/
/**
 * @brief Close that connection.
 */
cell_err_t cell_bt_music_disconnect(void);

/*****************************************************************************************************/
/**
 * @brief Let the phone play, stop or go on to another song.
 */
cell_err_t cell_bt_music_control(cell_bt_music_t what);
#endif

#if (CELL_USE_BT_FILE != 0)
/*****************************************************************************************************/
/**
 * @brief Send a file of the module's memory to a device.
 */
cell_err_t cell_bt_file_send(const char *address, const char *pin, const char *name);

/*****************************************************************************************************/
/**
 * @brief A file came. Does nothing until you write your own.
 */
void cell_bt_file_cb(const char *name);
#endif

#if (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief Turn BLE on, to offer services to others or to use theirs.
 */
cell_err_t cell_ble_on(const char *name, const cell_ble_row_t *services);

/*****************************************************************************************************/
/**
 * @brief Turn BLE off.
 */
cell_err_t cell_ble_off(void);

/*****************************************************************************************************/
/**
 * @brief Look for devices nearby, which takes 10 seconds.
 */
cell_err_t cell_ble_scan(cell_bt_device_t *devices, uint8_t size, uint8_t *count);

/*****************************************************************************************************/
/**
 * @brief Connect to a device, to use its services.
 */
cell_err_t cell_ble_connect(const char *address, const cell_ble_row_t *services);

/*****************************************************************************************************/
/**
 * @brief Close the connection.
 */
cell_err_t cell_ble_disconnect(void);

/*****************************************************************************************************/
/**
 * @brief Give a characteristic a value: one of yours, or one of the device you are connected to.
 */
cell_err_t cell_ble_write(const char *uuid, const void *data, uint16_t len);

/*****************************************************************************************************/
/**
 * @brief Get the value of a characteristic: one of yours, or one of the device you are connected to.
 */
cell_err_t cell_ble_read(const char *uuid, void *data, uint16_t size, uint16_t *len);

/*****************************************************************************************************/
/**
 * @brief A value came over BLE. Does nothing until you write your own.
 */
void cell_ble_cb(const cell_ble_message_t *message);
#endif

#ifdef __cplusplus
}
#endif

#endif /* CELL_H */
