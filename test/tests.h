/**
 * @file        tests.h
 * @brief       What the files of the tests share.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 */

#ifndef TESTS_H
#define TESTS_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <setjmp.h>
#include <stdio.h>
#include <string.h>

#include "fake_module.h"
#include "unity.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define MEMORY                      ((CELL_USE_BLE != 0) ? 1280U : 1024U)

#define ASSERT_ERR(expected, err)   TEST_ASSERT_EQUAL_INT((expected), (err))
#define ASSERT_OK(err)              ASSERT_ERR(CELL_ERR_NONE, (err))

/* It works, and not only because the wait for it is over. */
#define ASSERT_SOON(call)                                   \
    do                                                      \
    {                                                       \
        uint32_t since = fake_now();                        \
        ASSERT_OK(call);                                    \
        TEST_ASSERT_LESS_THAN_UINT32(10000U, fake_now() - since); \
    }                                                       \
    while (0)

/* What Quectel turns on with the serial port. */
#define QBT                         (4U + ((CELL_USE_BT_PHONE != 0) ? 8U : 0U) + ((CELL_USE_BT_MUSIC != 0) ? 16U : 0U))

/* An assert_param() has to stop this one. */
#define ASSERT_STOPS(call)                                  \
    do                                                      \
    {                                                       \
        assert_expected = true;                             \
        if (setjmp(assert_jump) == 0)                       \
        {                                                   \
            (void)(call);                                   \
            assert_expected = false;                        \
            TEST_FAIL_MESSAGE("it went on with a NULL");    \
        }                                                   \
        assert_expected = false;                            \
    }                                                       \
    while (0)

/* How often a command came. */
#define ASSERT_HEARD(times, command) \
    TEST_ASSERT_EQUAL_UINT32_MESSAGE((times), fake_count(command), command)

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

extern uint8_t memory[MEMORY];

/* Where assert_failed() goes when it was expected. */
extern jmp_buf       assert_jump;
extern volatile bool assert_expected;

/* What cell_event_cb() was told: "ON REGISTERED ONLINE ". */
extern char events[1000];

/* What the callback does besides, and what cell_idle_cb() does. */
extern void (*in_event)(cell_event_t event);
extern void (*in_idle)(void);

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/* The loop of an application, for some time. */
void process(uint32_t ms);

/* The loop until a time has come at most. */
void process_until(const bool *done, uint32_t ms);

/* Every one of these commands came. The list ends with NULL. */
void assert_told(const char *const *commands);

/* Turn it on, and wait for the network. Every command until then is forgotten. */
void start(void);

/* The same, and go on the internet. */
void start_online(void);

/* The files of the tests. */
void run_core(void);
void run_sms(void);
void run_call(void);
void run_tcp(void);
void run_udp(void);
void run_listen(void);
void run_http(void);
void run_ftp(void);
void run_mqtt(void);
void run_file(void);
void run_bt(void);
void run_bt_phone(void);
void run_bt_music(void);
void run_bt_file(void);
void run_ble(void);

#endif /* TESTS_H */
