/**
 * @file        test_main.c
 * @brief       The application that the tests play: its loop and its callbacks.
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

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "tests.h"

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

char events[1000];
void (*in_event)(cell_event_t event);
void (*in_idle)(void);

jmp_buf       assert_jump;
volatile bool assert_expected;

/*
 * ****************************************************************************************************
 * The application
 * ****************************************************************************************************
*/

void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;

    if (!assert_expected)
    {
        TEST_FAIL_MESSAGE("assert_param failed");
    }

    longjmp(assert_jump, 1);
}

void cell_event_cb(cell_event_t event)
{
    static const char *const names[] = {"?", "ON ", "OFF ", "REGISTERED ", "UNREGISTERED ", "ONLINE ", "OFFLINE ",
                                        "MQTT_CLOSED ", "PLAYED ", "BT_CONNECTED ", "BT_CLOSED ",
                                        "BLE_CONNECTED ", "BLE_CLOSED ", "PHONE_CONNECTED ",
                                        "PHONE_CLOSED ", "HEADSET_CONNECTED ", "HEADSET_CLOSED ",
                                        "MUSIC_CONNECTED ", "MUSIC_CLOSED "};

    TEST_ASSERT_TRUE((event >= CELL_EVENT_ON) && (event <= CELL_EVENT_MUSIC_CLOSED));
    strcat(events, names[event]);

    if (in_event != NULL)
    {
        in_event(event);
    }
}

void cell_idle_cb(void)
{
    if (in_idle != NULL)
    {
        in_idle();
    }
}

void process(uint32_t ms)
{
    uint32_t began = fake_now();

    do
    {
        cell_process();
        osal_pause();
    }
    while ((fake_now() - began) < ms);

    cell_process();
}

void process_until(const bool *done, uint32_t ms)
{
    uint32_t began = fake_now();

    while (!*done && ((fake_now() - began) < ms))
    {
        cell_process();
        osal_pause();
    }

    TEST_ASSERT_TRUE_MESSAGE(*done, "it did not come");
}

void assert_told(const char *const *commands)
{
    for (uint32_t i = 0U; commands[i] != NULL; i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(fake_count(commands[i]) > 0U, commands[i]);
    }
}

void start(void)
{
    ASSERT_OK(cell_on(NULL));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("ON REGISTERED ", events);
    events[0] = '\0';
    fake_forget();
}

void start_online(void)
{
    start();
    ASSERT_OK(cell_net_open("internet", NULL, NULL));
    process(1U);
    TEST_ASSERT_EQUAL_STRING("ONLINE ", events);
    events[0] = '\0';
    fake_forget();
}

/*
 * ****************************************************************************************************
 * Unity
 * ****************************************************************************************************
*/

void setUp(void)
{
    events[0]       = '\0';
    in_event        = NULL;
    in_idle         = NULL;
    assert_expected = false;
    fake_begin();

    /* A linker script may put the memory where nobody clears it. */
    if (cell.priv.atc.priv.ring != NULL)
    {
        memset(cell.priv.atc.priv.ring, 0xA5, CELL_MEMORY_SIZE);
    }

    ASSERT_OK(cell_init());
}

void tearDown(void)
{
    fake_end();
}

int main(void)
{
    /* So that a crash shows after which test. */
    (void)setvbuf(stdout, NULL, _IONBF, 0U);
    UNITY_BEGIN();
    run_core();
#if (CELL_USE_SMS != 0)
    run_sms();
#endif
#if (CELL_USE_CALL != 0)
    run_call();
#endif
#if (CELL_USE_TCP != 0)
    run_tcp();
#endif
#if (CELL_USE_UDP != 0)
    run_udp();
#endif
#if (CELL_USE_TCP != 0)
    run_listen();
#endif
#if (CELL_USE_HTTP != 0)
    run_http();
#endif
#if (CELL_USE_FTP != 0)
    run_ftp();
#endif
#if (CELL_USE_MQTT != 0)
    run_mqtt();
#endif
#if (CELL_USE_FILE != 0) || (CELL_USE_AUDIO != 0)
    run_file();
#endif
#if (CELL_USE_BT != 0)
    run_bt();
#endif
#if (CELL_USE_BT_PHONE != 0)
    run_bt_phone();
#endif
#if (CELL_USE_BT_MUSIC != 0)
    run_bt_music();
#endif
#if (CELL_USE_BT_FILE != 0)
    run_bt_file();
#endif
#if (CELL_USE_BLE != 0)
    run_ble();
#endif

    return UNITY_END();
}
