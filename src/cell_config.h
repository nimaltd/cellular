/**
 * @file        cell_config.h
 * @brief       Settings of cellular.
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
 *
 * @note        Your settings go between the USER CODE markers. The installer
 *              replaces the rest of this file on every update and keeps what
 *              is between them, so a setting you changed is never lost.
 */

#ifndef CELL_CONFIG_H
#define CELL_CONFIG_H

/*
 * ****************************************************************************************************
 * Configuration
 * ****************************************************************************************************
*/

/* USER CODE BEGIN CELL_CONFIGURATION */

/* The module on your board:
     CELL_MODULE_SIM800    SIM800, SIM800L, SIM800C and their kind. 2G only.
     CELL_MODULE_SIM7600   SIM7500, SIM7600.
     CELL_MODULE_A7670     A7600, A7608, A7670, A7672.
     CELL_MODULE_QUECTEL   EC20, EC21, EC25, EG91, EG95, EC200, EG915. */
#define CELL_MODULE             CELL_MODULE_SIM800

/* The UART it is on, by the name of its handle in CubeMX: huart1 is USART1. The
   module has it for itself. */
#define CELL_UART               huart1

/* Room for what the module sends until the library reads it, in bytes, up to 32768.
   Half of it holds one line. 256 at least, 800 with SMS or Bluetooth, and 1200 with
   BLE, where 1280 is a good size. The more there is, the longer your loop may stay
   away. */
#define CELL_MEMORY_SIZE        1024U

/* How the module gets its power:
     CELL_POWER_SELF       It comes on by itself or by a button of its own, and may
                           even hold the power of the whole device. The library
                           touches no pin. It waits for the module, and tells you
                           when it goes off.
     CELL_POWER_KEY        A pin of the STM32 presses the module's PWRKEY.
     CELL_POWER_SWITCH     A pin of the STM32 switches the module's supply. */
#define CELL_POWER              CELL_POWER_SELF

/* That pin, an output, and its level while the key is pressed or the supply is on.
   With a transistor on PWRKEY that is GPIO_PIN_SET. The names are those CubeMX
   makes from the User Label CELL_PWR. Not used with CELL_POWER_SELF. */
#define CELL_POWER_PORT         CELL_PWR_GPIO_Port
#define CELL_POWER_PIN          CELL_PWR_Pin
#define CELL_POWER_LEVEL        GPIO_PIN_SET

/* 1: when the module went off, hangs or lost the internet, cell_process() turns it
   on and goes back on the internet by itself. 0: it only tells you. */
#define CELL_AUTO_ON            1

/* What you need, 1 or 0. What is 0 is not compiled, and takes no flash and no RAM.
   UDP, HTTP, FTP and MQTT use the connections of TCP and need it. Bluetooth only
   where your module has it: the README says which ones do. */
#define CELL_USE_SMS            1
#define CELL_USE_CALL           1
#define CELL_USE_TCP            1
#define CELL_USE_UDP            1
#define CELL_USE_HTTP           1
#define CELL_USE_FTP            1
#define CELL_USE_MQTT           1
#define CELL_USE_FILE           1
#define CELL_USE_AUDIO          1
#define CELL_USE_BT             0
#define CELL_USE_BLE            0

/* More of Bluetooth, each with CELL_USE_BT: the calls of a phone, and a headset for
   your own. The music of a phone. Sending files, and getting them. */
#define CELL_USE_BT_PHONE       0
#define CELL_USE_BT_MUSIC       0
#define CELL_USE_BT_FILE        0

/* Room for the text of one message that comes in, in bytes, 32 or more. A plain
   message has up to 160 characters, and a long one is put together from its parts.
   Most letters take 1 byte, a Persian or Russian one 2. */
#define CELL_SMS_SIZE           512U

/* Room for one MQTT message that comes in, in bytes with its topic, 64 or more. A
   longer one reaches your cell_mqtt_cb() in pieces. */
#define CELL_MQTT_SIZE          512U

/* Room for what comes over Bluetooth until you read it, in bytes, 64 to 32768. */
#define CELL_BT_SIZE            256U

/* For BLE: how many characteristics your table has at most, 1 to 32, the longest
   value of one, 20 to 244 bytes, and room for the values that come until
   cell_process() gives them to you, in bytes. Each has 2 more there. */
#define CELL_BLE_COUNT          8U
#define CELL_BLE_VALUE          20U
#define CELL_BLE_SIZE           256U

/* USER CODE END CELL_CONFIGURATION */

#endif /* CELL_CONFIG_H */
