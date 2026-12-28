/**
 * @file        test_core.c
 * @brief       Tests of the power, the SIM card, the network and the internet.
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
 * Macros
 * ****************************************************************************************************
*/

/* How long a module may take to come on, and the loop until it is asked again. */
#define START_MS            (IS_SIM800 ? 15000U : 30000U)
#define RETRY_MS            30000U

/* The line of a module whose internet is gone, and of one that goes off by itself. */
#define NET_GONE            (IS_SIM800 ? LINE("+PDP: DEACT") : IS_QUECTEL ? LINE("+QIURC: \"pdpdeact\",1") \
                                       : LINE("+CIPEVENT: NETWORK CLOSED UNEXPECTEDLY"))
#define GOES_OFF            (IS_SIM800 ? LINE("UNDER-VOLTAGE POWER DOWN") : IS_QUECTEL ? LINE("POWERED DOWN") \
                                       : LINE("NORMAL POWER DOWN"))

/* Each family has a command of its own that takes bytes, and asks for them in its own way. */
#if IS_SIM800
#define TAKES_BYTES     "AT+FSWRITE=C:\\User\\mine,0,5,10"
#define TOOK_THEM       "OK"
#elif IS_QUECTEL
#define TAKES_BYTES     "AT+QFUPL=\"mine\",5,10"
#define TOOK_THEM       "+QFUPL:"
#else
#define TAKES_BYTES     "AT+CCERTDOWN=\"mine\",5"
#define TOOK_THEM       "OK"
#endif

/*
 * ****************************************************************************************************
 * cell_init()
 * ****************************************************************************************************
*/

static void test_init_refuses_a_uart_that_is_not_set_up(void)
{
    CELL_UART.Init.BaudRate = 0U;
    ASSERT_ERR(CELL_ERR_INVALID, cell_init());
    CELL_UART.Init.BaudRate = 115200U;
    ASSERT_ERR(CELL_ERR_INVALID, cell_on(NULL));
}

/* The module may be on already, and say something while cell_init() still runs. */
static void test_a_byte_that_comes_at_once(void)
{
    fake.early = true;
    ASSERT_OK(cell_init());
    TEST_ASSERT_FALSE(fake.early);
    TEST_ASSERT_EQUAL_HEX32(HAL_UART_STATE_BUSY_RX, CELL_UART.RxState);
}

static void test_null_arguments(void)
{
    char answer[10];

    ASSERT_STOPS(cell_net_open(NULL, NULL, NULL));
    ASSERT_STOPS(cell_time_get(NULL));
    ASSERT_STOPS(cell_time_sync(NULL));
    ASSERT_STOPS(cell_ussd(NULL, answer, sizeof(answer)));
    ASSERT_STOPS(cell_ussd("*100#", NULL, sizeof(answer)));
    ASSERT_STOPS(cell_command(NULL, "OK", answer, sizeof(answer), 100U));
    ASSERT_STOPS(cell_command("AT", NULL, answer, sizeof(answer), 100U));
    ASSERT_STOPS(cell_command_data(NULL, "a", 1U, "OK", answer, sizeof(answer), 100U));
    ASSERT_STOPS(cell_command_data("AT", NULL, 1U, "OK", answer, sizeof(answer), 100U));
    ASSERT_STOPS(cell_command_data("AT", "a", 1U, NULL, answer, sizeof(answer), 100U));
}

/* Those that need a module that is on. */
static void calls_for_on(cell_err_t expected)
{
    cell_time_t time;
    char        text[32];

    ASSERT_ERR(expected, cell_register(0U));
    ASSERT_ERR(expected, cell_net_open("internet", NULL, NULL));
    ASSERT_ERR(expected, cell_time_get(&time));
    ASSERT_ERR(expected, cell_time_sync("pool.ntp.org"));
    ASSERT_ERR(expected, cell_ussd("*100#", text, sizeof(text)));
    ASSERT_ERR(expected, cell_command("AT", "OK", NULL, 0U, 100U));
    ASSERT_ERR(expected, cell_command_data("AT", "a", 1U, "OK", NULL, 0U, 100U));
#if (CELL_USE_SMS != 0)
    ASSERT_ERR(expected, cell_sms_send("+10000000000", "hello"));
#endif
#if (CELL_USE_CALL != 0)
    ASSERT_ERR(expected, cell_call_dial("+10000000000"));
    ASSERT_ERR(expected, cell_call_answer());
    ASSERT_ERR(expected, cell_call_end());
    ASSERT_ERR(expected, cell_call_keys("1"));
#endif
#if (CELL_USE_TCP != 0)
    uint8_t  id;
    uint16_t len;

    ASSERT_ERR(expected, cell_tcp_open(&id, "example.com", 80U, false));
    ASSERT_ERR(expected, cell_tls_trust("-----BEGIN"));

    /* There is no such connection. */
    expected = (expected == CELL_ERR_OFF) ? CELL_ERR_INVALID : expected;
    ASSERT_ERR(expected, cell_tcp_send(0U, "a", 1U));
    ASSERT_ERR(expected, cell_tcp_receive(0U, text, sizeof(text), &len, 0U));
    ASSERT_ERR(expected, cell_tcp_close(0U));
    expected = (expected == CELL_ERR_INVALID) && cell.priv.ready ? CELL_ERR_OFF : expected;
#endif
#if (CELL_USE_FILE != 0)
    uint32_t size;
    uint16_t got;

    ASSERT_ERR(expected, cell_file_write("a.txt", "a", 1U));
    ASSERT_ERR(expected, cell_file_read("a.txt", 0U, text, sizeof(text), &got));
    ASSERT_ERR(expected, cell_file_size("a.txt", &size));
    ASSERT_ERR(expected, cell_file_delete("a.txt"));
#endif
#if (CELL_USE_AUDIO != 0)
    ASSERT_ERR(expected, cell_audio_record("a.wav", false));
    ASSERT_ERR(expected, cell_audio_play("a.wav", false));
    ASSERT_ERR(expected, cell_audio_stop());
#endif
#if (CELL_USE_BT != 0)
    cell_bt_device_t device;
    uint8_t          devices;
    uint16_t         came;

    ASSERT_ERR(expected, cell_bt_on("My device", NULL));
    ASSERT_ERR(expected, cell_bt_scan(&device, 1U, &devices));
    ASSERT_ERR(expected, cell_bt_connect("00:1A:7D:DA:71:11", NULL));
    ASSERT_ERR(expected, cell_bt_disconnect());
    ASSERT_ERR(expected, cell_bt_send("a", 1U));
    ASSERT_ERR(expected, cell_bt_forget());

    /* What came before can still be read, and here is nothing. */
    ASSERT_ERR((expected == CELL_ERR_OFF) ? CELL_ERR_CLOSED : expected,
               cell_bt_receive(text, sizeof(text), &came, 0U));
#endif
#if (CELL_USE_BT_PHONE != 0)
    ASSERT_ERR(expected, cell_bt_phone_connect("00:1A:7D:DA:71:11", NULL));
    ASSERT_ERR(expected, cell_bt_phone_disconnect());
    ASSERT_ERR(expected, cell_bt_phone_dial("+10000000000"));
    ASSERT_ERR(expected, cell_bt_phone_answer());
    ASSERT_ERR(expected, cell_bt_phone_end());
    ASSERT_ERR(expected, cell_bt_phone_keys("1"));
    ASSERT_ERR(expected, cell_bt_phone_volume(50U));
    ASSERT_ERR(expected, cell_bt_headset_connect("00:1A:7D:DA:71:11", NULL));
    ASSERT_ERR(expected, cell_bt_headset_disconnect());
#endif
#if (CELL_USE_BT_MUSIC != 0)
    ASSERT_ERR(expected, cell_bt_music_connect("00:1A:7D:DA:71:11", NULL));
    ASSERT_ERR(expected, cell_bt_music_disconnect());
    ASSERT_ERR(expected, cell_bt_music_control(CELL_BT_MUSIC_PLAY));
#endif
#if (CELL_USE_BT_FILE != 0)
    ASSERT_ERR(expected, cell_bt_file_send("00:1A:7D:DA:71:11", NULL, "a.txt"));
#endif
#if (CELL_USE_BLE != 0)
    static const cell_ble_row_t services[] = {{"180F", CELL_BLE_SERVICE}, {"2A19", CELL_BLE_READ}, {NULL, 0U}};
    cell_bt_device_t            seen;
    uint8_t                     count;
    uint16_t                    read;

    ASSERT_ERR(expected, cell_ble_on("My device", NULL));
    ASSERT_ERR(expected, cell_ble_scan(&seen, 1U, &count));
    ASSERT_ERR(expected, cell_ble_connect("00:1A:7D:DA:71:11", services));
    ASSERT_ERR(expected, cell_ble_disconnect());
    ASSERT_ERR(expected, cell_ble_write("2A19", "a", 1U));
    ASSERT_ERR(expected, cell_ble_read("2A19", text, sizeof(text), &read));
#endif
}

static void every_call(cell_err_t expected)
{
    calls_for_on(expected);
#if (CELL_USE_BT != 0)
    ASSERT_ERR(expected, cell_bt_off());
#endif
#if (CELL_USE_BLE != 0)
    ASSERT_ERR(expected, cell_ble_off());
#endif
    ASSERT_ERR(expected, cell_on(NULL));
    ASSERT_ERR(expected, cell_off());
    ASSERT_ERR(expected, cell_net_close());
}

static void test_nothing_works_without_init(void)
{
    fake_begin();
    memset(&cell, 0, sizeof(cell));
    every_call(HAS_RTOS ? CELL_ERR_MUTEX : CELL_ERR_INVALID);
    cell_process();
    cell_irq(5U);
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_a_mutex_that_cannot_be_taken(void)
{
    start();
    fake.lock_answer = OSAL_ERR_MUTEX;
    every_call(CELL_ERR_MUTEX);
    cell_process();
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

#if HAS_RTOS
static void test_a_mutex_that_cannot_be_made(void)
{
    fake.mutex_answer = OSAL_ERR_MUTEX;
    ASSERT_ERR(CELL_ERR_MUTEX, cell_init());
    fake.mutex_answer = OSAL_ERR_NONE;
    ASSERT_OK(cell_init());
}

/* cell_process() in a thread of its own, while another one waits for an answer. */
static void process_elsewhere(void)
{
    fake.lock_answer = OSAL_ERR_TIMEOUT;
    cell_process();
    fake.lock_answer = OSAL_ERR_NONE;
}

static void test_process_in_another_thread(void)
{
    fake.on_pause = process_elsewhere;
    ASSERT_OK(cell_on(NULL));
    TEST_ASSERT_EQUAL_STRING("ON ", events);
    ASSERT_HEARD(1U, "ATE0");
}

static void test_no_idle_callback_with_an_rtos(void)
{
    in_idle = start; /* It would never end. */
    ASSERT_OK(cell_on(NULL));
    TEST_ASSERT_TRUE(fake.pauses > 0U);
}
#else
static uint32_t idles;

static void idle_calls_everything(void)
{
    /* The assert_param()s and the mutex come first, then this. */
    idles++;
    every_call(CELL_ERR_BUSY);
    cell_process();
}

static void test_idle_callback_while_waiting(void)
{
    idles   = 0U;
    in_idle = idle_calls_everything;
    ASSERT_OK(cell_on(NULL));
    TEST_ASSERT_TRUE(idles > 10U);
    ASSERT_HEARD(1U, "ATE0");
}
#endif

/*
 * ****************************************************************************************************
 * The power
 * ****************************************************************************************************
*/

static void test_on_with_one_that_is_on(void)
{
    ASSERT_OK(cell_on(NULL));
    TEST_ASSERT_TRUE(cell.data.on);

    /* Its key would turn it off. */
    TEST_ASSERT_EQUAL_UINT32(0U, fake.pin_writes);
    TEST_ASSERT_EQUAL_UINT32(0U, fake.starts);

    TEST_ASSERT_EQUAL_STRING(IS_SIM800 ? "SIMCOM_SIM800C" : IS_A7670 ? "A7670E"
                             : IS_SIM7600 ? "SIMCOM_SIM7600E" : "EC25", cell.info.model);
    TEST_ASSERT_EQUAL_STRING(IS_SIM7600 ? "LE20B04SIM7600M22" : "EC25EFAR02A09M4G", cell.info.version);
    TEST_ASSERT_EQUAL_STRING("861234567890123", cell.info.imei);
    TEST_ASSERT_EQUAL_STRING("432113456789012", cell.info.imsi);

    TEST_ASSERT_FALSE(fake.echo);
    ASSERT_HEARD(1U, "AT+CMEE=1");
    ASSERT_HEARD(1U, "AT+CSCS=\"IRA\"");
    TEST_ASSERT_EQUAL_UINT32(1U, fake.creg_mode);
    TEST_ASSERT_EQUAL_UINT32(IS_SIM800 ? 0U : 1U, fake.cereg_mode);

    process(10U);
    TEST_ASSERT_EQUAL_STRING("ON REGISTERED ", events);
}

static void test_on_sets_it_up(void)
{
    static const char *const commands[] =
    {
#if IS_SIM800
        "AT+CLTS=1", "AT&W",
#if (CELL_USE_CALL != 0)
        "AT+DDET=1",
#endif
#elif IS_SIM7600
        "AT+CTZU=1",
#else
        "AT+QURCCFG=\"urcport\",\"uart1\"", "AT+CTZU=3",
#if (CELL_USE_CALL != 0)
        "AT+QTONEDET=1",
#endif
#endif
        NULL,
    };

    ASSERT_OK(cell_on(NULL));
    assert_told(commands);

#if IS_SIM800
    /* Saved once, as the memory for it wears out. */
    TEST_ASSERT_TRUE(fake.saved_clts);
    TEST_ASSERT_FALSE(fake.saved_creg);
    ASSERT_OK(cell_on(NULL));
    ASSERT_HEARD(1U, "AT&W");
#endif
}

/* What does not fit is cut, and what is not there is empty. */
static void test_on_with_long_names(void)
{
    fake_rule("AT+CGMM", LINE("0123456789012345678901234567890123456789") LINE("OK"));
    fake_rule("AT+CGMR", LINE("+CGMR: 0123456789012345678901234567890123456789") LINE("OK"));
    fake_rule("AT+COPS?", LINE("+COPS: 0,0,\"The network, of somebody\",7") LINE("OK"));
    ASSERT_OK(cell_on(NULL));
    process(10U);
    TEST_ASSERT_EQUAL_STRING("01234567890123456789012", cell.info.model);
    TEST_ASSERT_EQUAL_STRING("012345678901234567890123456789012345678", cell.info.version);
    TEST_ASSERT_EQUAL_STRING("861234567890123", cell.info.imei);
    TEST_ASSERT_EQUAL_STRING("The network, of somebod", cell.data.network);

    fake_rule("AT+CIMI", LINE("ERROR"));
    fake_rule("AT+COPS?", LINE("ERROR"));
    ASSERT_OK(cell_on(NULL));
    process(10U);
    TEST_ASSERT_EQUAL_STRING("", cell.info.imsi);
    TEST_ASSERT_EQUAL_STRING("", cell.data.network);
}

static void test_on_with_one_that_is_off(void)
{
    uint32_t began;

    fake_cut();
    began = fake_now();

#if (CELL_POWER == CELL_POWER_SELF)
    /* There is nothing to press, so it is waited for. */
    ASSERT_ERR(CELL_ERR_OFF, cell_on(NULL));
    TEST_ASSERT_UINT32_WITHIN(1500U, START_MS + 1500U, fake_now() - began);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", events);
#else
    ASSERT_OK(cell_on(NULL));
    TEST_ASSERT_EQUAL_UINT32(1U, fake.starts);
    TEST_ASSERT_TRUE((fake_now() - began) < 12000U);

    /* The supply is off long enough for a module that hangs to forget all of it. */
    TEST_ASSERT_TRUE((CELL_POWER == CELL_POWER_KEY) || ((fake_now() - began) > (2000U + fake.boot_ms)));
    TEST_ASSERT_EQUAL_UINT32((CELL_POWER == CELL_POWER_KEY) ? 1U : 0U, fake.presses);
    TEST_ASSERT_EQUAL((CELL_POWER == CELL_POWER_SWITCH), fake.pin_on);
#endif
}

static void test_on_with_a_dead_one(void)
{
    fake_cut();
    fake.dead = true;
    ASSERT_ERR(CELL_ERR_OFF, cell_on(NULL));
    TEST_ASSERT_FALSE(cell.data.on);
    ASSERT_HEARD(0U, "*");
    TEST_ASSERT_EQUAL((CELL_POWER == CELL_POWER_SWITCH), fake.pin_on);

    /* And with one that was on before. */
    fake_boot();
    start();
    fake_cut();
    ASSERT_ERR(CELL_ERR_OFF, cell_on(NULL));
    TEST_ASSERT_FALSE(cell.data.on);
}

static void test_on_again_keeps_it_on(void)
{
    start();
    ASSERT_OK(cell_on(NULL));
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(0U, fake.starts);
    TEST_ASSERT_TRUE(cell.data.on && cell.data.registered);

    /* Off and on again between two looks is nothing to tell of. */
    TEST_ASSERT_EQUAL_STRING("", events);
}

static void test_off(void)
{
    fake.creg = 5U;
    start();
    TEST_ASSERT_TRUE(cell.data.roaming);
    ASSERT_OK(cell_off());
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CPOWD=1" : IS_QUECTEL ? "AT+QPOWD=1" : "AT+CPOF");
    process(100U);
    TEST_ASSERT_FALSE(fake.on);
    TEST_ASSERT_FALSE(cell.data.on);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ", events);
    TEST_ASSERT_EQUAL_UINT32(0U, fake.presses);
    TEST_ASSERT_FALSE(fake.pin_on);
    TEST_ASSERT_FALSE(cell.data.roaming);
    TEST_ASSERT_EQUAL_UINT8(0U, cell.data.signal);
    TEST_ASSERT_EQUAL_STRING("", cell.data.network);

    /* It stays off, whatever CELL_AUTO_ON says. */
    process(100000U);
    TEST_ASSERT_FALSE(fake.on);
    TEST_ASSERT_EQUAL_UINT32(0U, fake.presses);
    calls_for_on(CELL_ERR_OFF);
}

#if (CELL_POWER != CELL_POWER_SELF)
/* It goes on for a while after it has said that it goes off. */
static void test_on_right_after_off(void)
{
    start();
    ASSERT_OK(cell_off());
    ASSERT_OK(cell_on(NULL));
    TEST_ASSERT_EQUAL_UINT32(1U, fake.starts);
    ASSERT_OK(cell_off());
    ASSERT_OK(cell_on(NULL));
    TEST_ASSERT_EQUAL_UINT32(2U, fake.starts);
    TEST_ASSERT_TRUE(fake.on);
}
#endif

/* Nobody has asked for the internet since. */
static void test_off_ends_the_internet_too(void)
{
    start_online();
    ASSERT_OK(cell_off());
    fake_cut();
    fake_boot();
    ASSERT_OK(cell_on(NULL));
    process(70000U);
    TEST_ASSERT_TRUE(cell.data.registered);
    TEST_ASSERT_FALSE(cell.data.online);
}

/* The answer to a command that was given up comes in the middle of the next one. */
static void test_an_answer_that_comes_late(void)
{
    start();
    fake.csq = 31U;
    fake_rules("AT+CREG?", LINE("OK") LINE("+CREG: 1,1") LINE("OK"), 1U);
    process(12000U);
    ASSERT_HEARD(2U, "AT+CREG?");
    TEST_ASSERT_EQUAL_STRING("", events);
    TEST_ASSERT_EQUAL_UINT8(100U, cell.data.signal);
}

static void test_off_with_one_that_is_off(void)
{
    fake_cut();
    ASSERT_ERR((CELL_POWER == CELL_POWER_SWITCH) ? CELL_ERR_NONE : CELL_ERR_OFF, cell_off());

    /* The key would turn it on. */
    TEST_ASSERT_EQUAL_UINT32(0U, fake.presses);
    TEST_ASSERT_FALSE(fake.on);
}

static void test_off_with_one_that_hangs(void)
{
    start();
    fake.hangs = true;
    ASSERT_ERR((CELL_POWER == CELL_POWER_SELF) ? CELL_ERR_OFF : CELL_ERR_NONE, cell_off());
    process(100U);
    TEST_ASSERT_EQUAL((CELL_POWER == CELL_POWER_SELF), fake.on);
    TEST_ASSERT_EQUAL_UINT32((CELL_POWER == CELL_POWER_KEY) ? 1U : 0U, fake.presses);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ", events);
}

static void test_it_goes_off_by_itself(void)
{
    start();
    fake_say(GOES_OFF);
    process(20U);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ", events);
}

/* It says so in the middle of a command. A device whose power it holds has no time to wait. */
static void test_it_goes_off_during_a_command(void)
{
    uint32_t began;
    char     answer[20] = "";

    start();
    fake_rule("AT+CUSD=*", GOES_OFF);
    began = fake_now();
    ASSERT_ERR(CELL_ERR_OFF, cell_command("AT+CUSD=1", "OK", answer, sizeof(answer), 60000U));
    TEST_ASSERT_TRUE((fake_now() - began) < 100U);
    TEST_ASSERT_FALSE(cell.data.on);

    /* The answer is the user's again. What still comes does not go there. */
    memset(answer, 'x', sizeof(answer));
    fake_say(LINE("+CUSD: 4"));
    process(1U);
    TEST_ASSERT_EQUAL_STRING_LEN("xxxxxxxxxxxxxxxxxxxx", answer, sizeof(answer));
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ", events);

    /* That was then. */
    ASSERT_OK(cell_on(NULL));
    ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 100U));
}

/* The same in a call that sends many: none of the others waits for its answer. */
static void test_it_goes_off_during_a_long_call(void)
{
    uint32_t began;

    start();
    fake_rule("AT*", GOES_OFF);
    fake_rules("AT*", NULL, 100U);
    began = fake_now();
    ASSERT_ERR(CELL_ERR_OFF, cell_net_open("internet", NULL, NULL));
    TEST_ASSERT_TRUE((fake_now() - began) < 100U);
    process(1U);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ", events);
}

static void test_it_goes_off_during_the_start(void)
{
    uint32_t began = fake_now();

    fake_rule("AT+CGMR", GOES_OFF);
    ASSERT_ERR(CELL_ERR_OFF, cell_on(NULL));
    TEST_ASSERT_TRUE((fake_now() - began) < 3000U);
    TEST_ASSERT_FALSE(cell.data.on);
}

static void test_it_restarts_by_itself(void)
{
    start_online();
    fake_cut();
    fake_boot();
    process(20000U);
    TEST_ASSERT_TRUE(fake.starts >= 1U);

#if (CELL_AUTO_ON != 0)
    /* All of it is back: the settings, the network and the internet. */
    TEST_ASSERT_EQUAL_STRING("OFFLINE UNREGISTERED OFF ON REGISTERED ONLINE ", events);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.creg_mode);
    TEST_ASSERT_TRUE(fake.online);
    TEST_ASSERT_EQUAL_UINT32(0U, fake.presses);
#else
    TEST_ASSERT_EQUAL_STRING("OFFLINE UNREGISTERED OFF ", events);
    TEST_ASSERT_FALSE(cell.data.on);
#endif
}

/* The same, when the lines that say so are lost: the settings tell it. */
static void test_a_restart_nobody_saw(void)
{
    start();
    fake.creg_mode = 0U;
    process(12000U);
#if (CELL_AUTO_ON != 0)
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ON REGISTERED ", events);
#else
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ", events);
#endif
}

static void test_one_look_without_an_answer(void)
{
    start();

    for (uint32_t i = 0U; i < 3U; i++)
    {
        fake_rules("AT+CREG?", NULL, 2U);
        process(30000U);
        TEST_ASSERT_TRUE(cell.data.on);
        TEST_ASSERT_EQUAL_STRING("", events);
    }
}

static void test_it_hangs(void)
{
    /* It is asked three times, two seconds each. */
    start();
    fake.hangs = true;
    process(15500U);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ", events);

    /* A restart is all it needs. */
#if (CELL_AUTO_ON != 0) && (CELL_POWER != CELL_POWER_SELF)
    process(120000U);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.starts);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED OFF ON REGISTERED ", events);

    /* What it missed before does not count any more. */
    fake_rules("AT+CREG?", NULL, 2U);
    process(30000U);
    TEST_ASSERT_TRUE(cell.data.on);
#endif
}

#if (CELL_AUTO_ON != 0)
static void test_it_comes_on_later(void)
{
    uint32_t longest = 0U;
    uint32_t began;

    fake_cut();
    fake.dead = true;
    ASSERT_ERR(CELL_ERR_OFF, cell_on(NULL));

    /* Meanwhile the loop goes on. Without a pin there is nothing to wait for. */
    for (uint32_t i = 0U; i < 2000U; i++)
    {
        began = fake_now();
        cell_process();
        longest = ((fake_now() - began) > longest) ? (fake_now() - began) : longest;
        fake_spend(20U);
    }

#if (CELL_POWER == CELL_POWER_SELF)
    TEST_ASSERT_TRUE(longest < 2500U);
    fake_boot();
    process(4000U);
#else
    TEST_ASSERT_TRUE(longest < (START_MS + 8000U));
    fake.dead = false;
    process(80000U);
#endif

    TEST_ASSERT_EQUAL_STRING("ON REGISTERED ", events);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.starts);
}

/* It restarts, and does not find its card. Once it does, all of it is set up. */
static void test_a_card_that_comes_back(void)
{
    start();
    fake_cut();
    fake.sim = NULL;
    fake_boot();
    process(40000U);
    TEST_ASSERT_FALSE(cell.data.on);
    fake.sim = "READY";
    process(60000U);
    TEST_ASSERT_TRUE(cell.data.on && cell.data.registered);
    TEST_ASSERT_EQUAL_STRING("432113456789012", cell.info.imsi);
}
#else
static void test_it_is_left_off(void)
{
    start();
    fake_say(GOES_OFF);
    process(20U);
    fake_cut();
    fake_forget();
    process(100000U);
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    TEST_ASSERT_EQUAL_UINT32(0U, fake.pin_writes);
}
#endif

static void test_the_uart_does_not_send(void)
{
    start();
    fake.uart_refuses = 1U;
    ASSERT_ERR(CELL_ERR_UART, cell_command("AT", "OK", NULL, 0U, 100U));
    ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 100U));
}

/*
 * ****************************************************************************************************
 * The SIM card
 * ****************************************************************************************************
*/

static void test_pin(void)
{
    fake.sim = "SIM PIN";
    ASSERT_OK(cell_on("1234"));
    ASSERT_HEARD(1U, "AT+CPIN=\"1234\"");
    process(10U);
    TEST_ASSERT_EQUAL_STRING("ON REGISTERED ", events);
}

/* The card thinks about it for a while, and still says that it wants one. */
static void test_pin_that_takes_time(void)
{
    fake_rules("AT+CPIN?", LINE("+CPIN: SIM PIN") LINE("OK"), 3U);
    fake_rule("AT+CPIN=*", LINE("OK"));
    ASSERT_OK(cell_on("1234"));
    ASSERT_HEARD(1U, "AT+CPIN=*");
    ASSERT_HEARD(4U, "AT+CPIN?");
}

/* The one of the last time is not used for a card that needs none. */
static void test_pin_that_was_given_before(void)
{
    ASSERT_OK(cell_on("1234"));
    fake.sim = "SIM PIN";
    ASSERT_ERR(CELL_ERR_PIN, cell_on(NULL));
    ASSERT_HEARD(0U, "AT+CPIN=*");
}

static void test_pin_that_is_not_needed(void)
{
    ASSERT_OK(cell_on("9999"));
    ASSERT_HEARD(0U, "AT+CPIN=*");
}

static void test_pin_that_is_missing(void)
{
    fake.sim = "SIM PIN";
    ASSERT_ERR(CELL_ERR_PIN, cell_on(NULL));
    TEST_ASSERT_TRUE(cell.data.on);
    ASSERT_HEARD(0U, "AT+CPIN=*");
}

/* Three wrong ones lock the card. */
static void test_wrong_pin_is_tried_once(void)
{
    fake.sim = "SIM PIN";
    ASSERT_ERR(CELL_ERR_PIN, cell_on("1111"));
    TEST_ASSERT_EQUAL_UINT32(16U, cell.data.error);

    for (uint32_t i = 0U; i < 4U; i++)
    {
        process(35000U);
        fake_cut();
        fake_boot();
        process(35000U);
    }

    TEST_ASSERT_EQUAL_UINT32(1U, fake.pins_wrong);

    /* Another one is a try of its own. */
    ASSERT_OK(cell_on("1234"));
    TEST_ASSERT_EQUAL_UINT32(1U, fake.pins_wrong);
}

static void test_puk(void)
{
    fake.sim = "SIM PUK";
    ASSERT_ERR(CELL_ERR_PIN, cell_on("1234"));
    ASSERT_HEARD(0U, "AT+CPIN=*");
}

static void test_no_sim(void)
{
    uint32_t began = fake_now();

    fake.sim = NULL;
    ASSERT_ERR(CELL_ERR_SIM, cell_on(NULL));
    TEST_ASSERT_UINT32_WITHIN(1500U, 21000U, fake_now() - began);
    TEST_ASSERT_TRUE(fake_count("AT+CPIN?") < 70U);

    /* The module is on all the same, and the card may come. */
    process(100U);
    TEST_ASSERT_TRUE(cell.data.on);
    fake.sim = "READY";
    ASSERT_OK(cell_on(NULL));
}

static void test_sim_that_is_found_late(void)
{
    fake.sim_ms = 5000U;
    ASSERT_OK(cell_on(NULL));
}

static void test_pin_that_is_none(void)
{
    ASSERT_ERR(CELL_ERR_INVALID, cell_on("123456789"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_on("12\"4"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_on("12\r4"));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

/*
 * ****************************************************************************************************
 * The network
 * ****************************************************************************************************
*/

static void test_registered(void)
{
    ASSERT_OK(cell_on(NULL));
    process(10U);
    TEST_ASSERT_TRUE(cell.data.registered);
    TEST_ASSERT_FALSE(cell.data.roaming);
    TEST_ASSERT_EQUAL_STRING("IR-MCI", cell.data.network);
    TEST_ASSERT_EQUAL_UINT8(100U, cell.data.signal);
}

static void test_roaming(void)
{
    fake.creg = 5U;
    fake.csq  = 15U;
    ASSERT_OK(cell_on(NULL));
    process(10U);
    TEST_ASSERT_TRUE(cell.data.registered);
    TEST_ASSERT_TRUE(cell.data.roaming);
    TEST_ASSERT_EQUAL_UINT8(48U, cell.data.signal);
}

static void test_no_signal(void)
{
    fake.csq = 99U;
    ASSERT_OK(cell_on(NULL));
    process(10U);
    TEST_ASSERT_EQUAL_UINT8(0U, cell.data.signal);
}

static void test_register_waits(void)
{
    uint32_t began;

    fake.creg  = 2U;
    fake.cereg = 2U;
    ASSERT_OK(cell_on(NULL));
    began = fake_now();
    ASSERT_ERR(CELL_ERR_NETWORK, cell_register(5000U));
    TEST_ASSERT_UINT32_WITHIN(500U, 5200U, fake_now() - began);
    TEST_ASSERT_TRUE(fake_count("AT+CREG?") < 20U);

    /* The time between two looks is for the others. */
    TEST_ASSERT_TRUE(fake.pauses > 4000U);
    ASSERT_ERR(CELL_ERR_NETWORK, cell_register(0U));

    fake.creg = 1U;
    ASSERT_OK(cell_register(5000U));
    process(1U);
    TEST_ASSERT_EQUAL_STRING("ON REGISTERED ", events);
}

static void test_a_network_that_goes_and_comes(void)
{
    start();
    fake.creg  = 0U;
    fake.cereg = 0U;
    fake_say(LINE("+CREG: 0"));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED ", events);

    fake.creg = 5U;
    fake_say(LINE("+CREG: 5"));
    fake_rule("AT+COPS?", LINE("+COPS: 0,0,\"MTN\"") LINE("OK"));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("UNREGISTERED REGISTERED ", events);
    TEST_ASSERT_TRUE(cell.data.roaming);
    TEST_ASSERT_EQUAL_STRING("MTN", cell.data.network);

    /* Its name is asked for once. */
    process(50000U);
    ASSERT_HEARD(1U, "AT+COPS?");

    /* And the one of the last network is not that of the next. */
    fake.creg = 0U;
    fake_say(LINE("+CREG: 0"));
    process(100U);
    fake.creg = 1U;
    fake_say(LINE("+CREG: 1"));
    fake_rule("AT+COPS?", LINE("ERROR"));
    process(100U);
    TEST_ASSERT_TRUE(cell.data.registered);
    TEST_ASSERT_EQUAL_STRING("", cell.data.network);
}

#if !IS_SIM800
/* A 4G network may not be told of by AT+CREG?. */
static void test_a_4g_network(void)
{
    fake.creg  = 3U;
    fake.cereg = 5U;
    ASSERT_OK(cell_on(NULL));
    process(10U);
    TEST_ASSERT_TRUE(cell.data.registered);
    TEST_ASSERT_TRUE(cell.data.roaming);
}
#endif

/* +CREG: 1 may come right in front of the answer to AT+CREG?, and looks like it. */
static void test_a_line_in_front_of_its_answer(void)
{
    start();
    fake_rule("AT+CREG?", LINE("+CREG: 2") LINE("+CREG: 1,1") LINE("OK"));
    process(12000U);
    TEST_ASSERT_TRUE(cell.data.registered);
    TEST_ASSERT_EQUAL_STRING("", events);
}

static void go_off_in_event(cell_event_t event)
{
    if (event == CELL_EVENT_REGISTERED)
    {
        ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 100U));
        ASSERT_OK(cell_off());
    }
}

static void test_a_callback_calls_the_library(void)
{
    in_event = go_off_in_event;
    ASSERT_OK(cell_on(NULL));
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("ON REGISTERED UNREGISTERED OFF ", events);
}

/*
 * ****************************************************************************************************
 * The internet
 * ****************************************************************************************************
*/

static void test_net_open(void)
{
    start();
    ASSERT_OK(cell_net_open("internet", NULL, NULL));
    TEST_ASSERT_TRUE(cell.data.online);
    TEST_ASSERT_EQUAL_STRING("10.7.157.1", cell.data.address);
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CSTT=\"internet\",\"\",\"\""
                     : IS_QUECTEL ? "AT+QICSGP=1,1,\"internet\",\"\",\"\",0" : "AT+CGDCONT=1,\"IP\",\"internet\"");
    ASSERT_HEARD(IS_SIM7600 ? 1U : 0U, "AT+CGAUTH=1,0");
    process(1U);
    TEST_ASSERT_EQUAL_STRING("ONLINE ", events);
}

static void test_net_open_with_a_user(void)
{
    start();
    ASSERT_OK(cell_net_open("apn", "me", "secret"));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CSTT=\"apn\",\"me\",\"secret\""
                     : IS_QUECTEL ? "AT+QICSGP=1,1,\"apn\",\"me\",\"secret\",1" : "AT+CGAUTH=1,1,\"secret\",\"me\"");
}

/* A space is no reason to refuse. */
static void test_net_open_with_spaces(void)
{
    start();
    ASSERT_OK(cell_net_open("my apn", "a b", "c d"));
}

static void test_net_open_twice(void)
{
    start_online();
    ASSERT_OK(cell_net_open("internet", NULL, NULL));
#if IS_SIM800
    ASSERT_HEARD(1U, "AT+CIPMUX=1");
    ASSERT_HEARD(1U, "AT+CGATT=1");
#endif
    process(1U);
    TEST_ASSERT_TRUE(cell.data.online);
}

static void test_net_open_refuses(void)
{
    char longer[65];

    memset(longer, 'a', 64U);
    longer[64] = '\0';
    start();
    ASSERT_ERR(CELL_ERR_INVALID, cell_net_open(longer, NULL, NULL));
    ASSERT_ERR(CELL_ERR_INVALID, cell_net_open("a", &longer[32], NULL));
    ASSERT_ERR(CELL_ERR_INVALID, cell_net_open("a", NULL, &longer[32]));
    ASSERT_ERR(CELL_ERR_INVALID, cell_net_open("a\"", NULL, NULL));
    ASSERT_ERR(CELL_ERR_INVALID, cell_net_open("a", "\r\n", NULL));
    ASSERT_ERR(CELL_ERR_INVALID, cell_net_open("a", NULL, "\""));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    ASSERT_OK(cell_net_open(&longer[1], &longer[33], &longer[33]));
}

static void test_net_open_too_early(void)
{
    ASSERT_ERR(CELL_ERR_OFF, cell_net_open("internet", NULL, NULL));
    fake.creg  = 2U;
    fake.cereg = 2U;
    ASSERT_OK(cell_on(NULL));
    ASSERT_ERR(CELL_ERR_NETWORK, cell_net_open("internet", NULL, NULL));

    /* What was asked for is kept. */
    fake.creg = 1U;
    fake_say(LINE("+CREG: 1"));
    process(1000U);
    TEST_ASSERT_EQUAL((CELL_AUTO_ON != 0), cell.data.online);
}

/* Asked for while it is off, it is kept too, and taken back again. */
static void test_net_open_while_off(void)
{
    ASSERT_ERR(CELL_ERR_OFF, cell_net_open("internet", NULL, NULL));
    ASSERT_OK(cell_on(NULL));
    process(1000U);
    TEST_ASSERT_EQUAL((CELL_AUTO_ON != 0), cell.data.online);

    ASSERT_OK(cell_off());
    ASSERT_ERR(CELL_ERR_OFF, cell_net_open("internet", NULL, NULL));
    ASSERT_OK(cell_net_close());
    fake_cut();
    fake_boot();
    ASSERT_OK(cell_on(NULL));
    process(1000U);
    TEST_ASSERT_FALSE(cell.data.online);
}

static void test_net_open_that_fails(void)
{
    start();
    fake_rule(IS_SIM800 ? "AT+CIICR" : IS_QUECTEL ? "AT+QIACT=1" : "AT+NETOPEN",
              IS_SIM7600 ? LINE("OK") LINE("+NETOPEN: 7") : LINE("ERROR"));
    ASSERT_ERR(IS_SIM7600 ? CELL_ERR_REFUSED : CELL_ERR_ERROR, cell_net_open("internet", NULL, NULL));
    TEST_ASSERT_EQUAL_UINT32(IS_SIM7600 ? 7U : 0U, cell.data.error);
    TEST_ASSERT_FALSE(cell.data.online);

    /* Not again at once, but again. */
    process(20000U);
    TEST_ASSERT_FALSE(cell.data.online);
    process(15000U);
    TEST_ASSERT_EQUAL((CELL_AUTO_ON != 0), cell.data.online);
}

static void test_net_close(void)
{
    start_online();
    ASSERT_OK(cell_net_close());
    TEST_ASSERT_FALSE(fake.online);
    process(100000U);
    TEST_ASSERT_EQUAL_STRING("OFFLINE ", events);
    TEST_ASSERT_EQUAL_STRING("", cell.data.address);

    /* There is nothing to close now. */
    fake_forget();
    ASSERT_OK(cell_net_close());
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_net_is_lost(void)
{
    start_online();
    fake.online = false;
    fake_say(NET_GONE);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("OFFLINE ", events);
    process(35000U);
    TEST_ASSERT_EQUAL_STRING((CELL_AUTO_ON != 0) ? "OFFLINE ONLINE " : "OFFLINE ", events);
}

static void test_net_is_lost_without_a_word(void)
{
    start_online();
    fake.online = false;
    process(12000U);
    TEST_ASSERT_EQUAL_STRING("OFFLINE ", events);
}

/*
 * ****************************************************************************************************
 * The clock
 * ****************************************************************************************************
*/

static void test_time_get(void)
{
    cell_time_t time;

    start();
    ASSERT_OK(cell_time_get(&time));
    TEST_ASSERT_EQUAL_UINT16(2026U, time.year);
    TEST_ASSERT_EQUAL_UINT8(12U, time.month);
    TEST_ASSERT_EQUAL_UINT8(27U, time.day);
    TEST_ASSERT_EQUAL_UINT8(14U, time.hour);
    TEST_ASSERT_EQUAL_UINT8(5U, time.minute);
    TEST_ASSERT_EQUAL_UINT8(33U, time.second);
    TEST_ASSERT_EQUAL_INT8(14, time.zone);

    fake.clock = "27/01/02,03:04:05-32";
    ASSERT_OK(cell_time_get(&time));
    TEST_ASSERT_EQUAL_UINT16(2027U, time.year);
    TEST_ASSERT_EQUAL_INT8(-32, time.zone);

    fake.clock = "24/01/01,00:00:00+00";
    ASSERT_OK(cell_time_get(&time));
    TEST_ASSERT_EQUAL_UINT16(2024U, time.year);
}

static void test_time_that_nobody_has_set(void)
{
    static const char *const clocks[] = {"04/01/01,00:00:05+00", "80/01/06,00:01:12+00", "70/01/01,00:00:05+00",
                                         "23/12/31,23:59:59+00", "", "26/12/27", NULL};
    cell_time_t time;

    start();

    for (uint32_t i = 0U; clocks[i] != NULL; i++)
    {
        fake.clock = clocks[i];
        ASSERT_ERR(CELL_ERR_ERROR, cell_time_get(&time));
    }
}

static void test_time_sync(void)
{
    start();
    ASSERT_ERR(CELL_ERR_NETWORK, cell_time_sync("pool.ntp.org"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_time_sync("pool\""));
    ASSERT_OK(cell_net_open("internet", "me", "secret"));
    ASSERT_OK(cell_time_sync("pool.ntp.org"));
#if IS_SIM800
    {
        static const char *const commands[] =
        {
            "AT+SAPBR=3,1,\"APN\",\"internet\"", "AT+SAPBR=3,1,\"USER\",\"me\"",
            "AT+SAPBR=3,1,\"PWD\",\"secret\"", "AT+SAPBR=1,1", "AT+CNTPCID=1", NULL,
        };

        assert_told(commands);
    }
#endif
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CNTP=\"pool.ntp.org\",0"
                     : IS_QUECTEL ? "AT+QNTP=1,\"pool.ntp.org\",123,1" : "AT+CNTP=\"pool.ntp.org\",0");
    ASSERT_HEARD(IS_SIM800 ? 1U : 0U, "AT+SAPBR=0,1");

    fake_rule(IS_QUECTEL ? "AT+QNTP=*" : "AT+CNTP",
              IS_QUECTEL ? LINE("OK") LINE("+QNTP: 61") : LINE("OK") LINE("+CNTP: 61"));
    ASSERT_ERR(CELL_ERR_REFUSED, cell_time_sync("pool.ntp.org"));
    TEST_ASSERT_EQUAL_UINT16(61U, cell.data.error);
}

/*
 * ****************************************************************************************************
 * Codes and commands
 * ****************************************************************************************************
*/

static void test_ussd(void)
{
    char text[64];

    start();
    fake_rule("AT+CUSD=1,\"*100#\",15", LINE("OK") LINE("+CUSD: 0,\"Balance: 1,234\",15"));
    ASSERT_OK(cell_ussd("*100#", text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("Balance: 1,234", text);

    /* A menu, and a choice in it. */
    fake_rule("AT+CUSD=*", LINE("OK") "\r\n+CUSD: 1,\"Say \"yes\" now\r\n1 One\r\n2 Two\",15\r\n");
    ASSERT_OK(cell_ussd("*1#", text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("Say \"yes\" now\n1 One\n2 Two", text);
    fake_rule("AT+CUSD=1,\"2\",15", LINE("OK") LINE("+CUSD: 0,\"Two it is\""));
    ASSERT_OK(cell_ussd("2", text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("Two it is", text);
}

static void test_ussd_in_ucs2(void)
{
    char text[64];

    start();
    fake_rule("AT+CUSD=*", LINE("OK") LINE("+CUSD: 0,\"0633064406270645002100310032\",72"));
    ASSERT_OK(cell_ussd("*100#", text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85!12", text);

    /* The first and the last character of each length in UTF-8. The largest ones come in two halves. */
    fake_rule("AT+CUSD=*", LINE("OK") LINE("+CUSD: 0,\"007F008007ff0800FFFFD800DC00DBFFDFFF\",72"));
    ASSERT_OK(cell_ussd("*100#", text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("\x7F" "\xC2\x80" "\xDF\xBF" "\xE0\xA0\x80" "\xEF\xBF\xBF"
                             "\xF0\x90\x80\x80" "\xF4\x8F\xBF\xBF", text);
}

static void test_ussd_that_does_not_fit(void)
{
    char text[45];

    start();
    fake_rule("AT+CUSD=*", LINE("OK") LINE("+CUSD: 0,\"0123456789012345678901234567890123456789\",15"));
    ASSERT_ERR(CELL_ERR_SIZE, cell_ussd("*100#", text, 24U));
    TEST_ASSERT_EQUAL_STRING("0123456789012", text);

    /* Every room, and never a byte behind it. All of the answer has 38 characters, and an end. */
    for (size_t size = 13U; size < sizeof(text); size++)
    {
        memset(text, 'x', sizeof(text));
        fake_rule("AT+CUSD=*", LINE("OK") "\r\n+CUSD: 0,\"0123\r\n4567890123456789\r\n01\",15\r\n");
        ASSERT_ERR((size < 39U) ? CELL_ERR_SIZE : CELL_ERR_NONE, cell_ussd("*100#", text, size));
        TEST_ASSERT_TRUE(strlen(text) < size);
        TEST_ASSERT_EQUAL_STRING_LEN("0123\n4567890123456789\n01", text, strlen(text));
        TEST_ASSERT_EACH_EQUAL_CHAR('x', &text[size], sizeof(text) - size);
        process(10U);
    }

    ASSERT_ERR(CELL_ERR_INVALID, cell_ussd("*100#", text, 0U));
}

static void test_ussd_that_is_refused(void)
{
    char text[64];
    char code[sizeof(cell.priv.command)];

    start();
    fake_rule("AT+CUSD=*", LINE("OK") LINE("+CUSD: 4"));
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ussd("*100#", text, sizeof(text)));
    fake_rule("AT+CUSD=*", LINE("+CME ERROR: 100"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_ussd("*100#", text, sizeof(text)));
    TEST_ASSERT_EQUAL_UINT16(100U, cell.data.error);
    fake_rule("AT+CUSD=*", LINE("OK"));
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_ussd("*100#", text, sizeof(text)));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ussd("*100\"", text, sizeof(text)));

    /* The command around it takes 15 characters, and its end one. */
    memset(code, '1', sizeof(code));
    code[sizeof(code) - 15U] = '\0';
    ASSERT_ERR(CELL_ERR_INVALID, cell_ussd(code, text, sizeof(text)));
    code[sizeof(code) - 16U] = '\0';
    fake_rule("AT+CUSD=1,\"111*", LINE("OK") LINE("+CUSD: 0,\"yes\",15"));
    ASSERT_OK(cell_ussd(code, text, sizeof(text)));
    TEST_ASSERT_EQUAL_STRING("1\",15\n", &fake_heard()[strlen(fake_heard()) - 6U]);
}

static void test_command(void)
{
    char answer[64];

    start();
    fake_rule("AT+CLVL?", LINE("+CLVL: 80") LINE("OK"));
    ASSERT_OK(cell_command("AT+CLVL?", "OK", answer, sizeof(answer), 1000U));
    TEST_ASSERT_EQUAL_STRING("+CLVL: 80", answer);

    fake_rule("AT+CLVL=*", LINE("+CME ERROR: 50"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_command("AT+CLVL=999", "OK", answer, sizeof(answer), 1000U));
    TEST_ASSERT_EQUAL_UINT16(50U, cell.data.error);

    fake_rule("AT+CLVL=*", LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_command("AT+CLVL=999", "OK", NULL, 0U, 1000U));
    TEST_ASSERT_EQUAL_UINT16(0U, cell.data.error);

    fake_rule("AT+CLVL=*", NULL);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_command("AT+CLVL=1", "OK", NULL, 0U, 1000U));
}

static void test_command_with_data(void)
{
    /* A zero and an OK in the middle are bytes like the others. */
    static const uint8_t data[5] = {'O', 'K', 0U, '\r', 0xFFU};
    const fake_file_t    *file;
    char                 answer[64];

    start();
    ASSERT_OK(cell_command_data(TAKES_BYTES, data, sizeof(data), TOOK_THEM, answer, sizeof(answer), 1000U));
    TEST_ASSERT_EQUAL_STRING(IS_QUECTEL ? "+QFUPL: 5,3f3f" : "", answer);
    file = fake_file("mine", false);
    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_EQUAL_UINT32(sizeof(data), file->size);
    TEST_ASSERT_EQUAL_MEMORY(data, file->data, sizeof(data));

    /* Refused, so the bytes stay here and are not taken for a command. */
    fake_forget();
    fake_rule("AT+HTTPDATA=*", LINE("+CME ERROR: 3"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_command_data("AT+HTTPDATA=2,1000", "AT", 2U, "OK", answer, sizeof(answer),
                                                 1000U));
    TEST_ASSERT_EQUAL_UINT16(3U, cell.data.error);
    TEST_ASSERT_EQUAL_STRING("AT+HTTPDATA=2,1000\n", fake_heard());

    /* It never asks. */
    fake_rule("AT+HTTPDATA=*", NULL);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_command_data("AT+HTTPDATA=2,1000", "AT", 2U, "OK", NULL, 0U, 1000U));

    ASSERT_ERR(CELL_ERR_INVALID, cell_command_data("AT", data, 0U, "OK", NULL, 0U, 1000U));
    ASSERT_OK(cell_command_data("AT", NULL, 0U, "OK", NULL, 0U, 1000U));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_core(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_init_refuses_a_uart_that_is_not_set_up);
    RUN_TEST(test_a_byte_that_comes_at_once);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_nothing_works_without_init);
    RUN_TEST(test_a_mutex_that_cannot_be_taken);
#if HAS_RTOS
    RUN_TEST(test_a_mutex_that_cannot_be_made);
    RUN_TEST(test_process_in_another_thread);
    RUN_TEST(test_no_idle_callback_with_an_rtos);
#else
    RUN_TEST(test_idle_callback_while_waiting);
#endif
    RUN_TEST(test_on_with_one_that_is_on);
    RUN_TEST(test_on_sets_it_up);
    RUN_TEST(test_on_with_long_names);
    RUN_TEST(test_on_with_one_that_is_off);
    RUN_TEST(test_on_with_a_dead_one);
    RUN_TEST(test_on_again_keeps_it_on);
    RUN_TEST(test_off);
#if (CELL_POWER != CELL_POWER_SELF)
    RUN_TEST(test_on_right_after_off);
#endif
    RUN_TEST(test_off_ends_the_internet_too);
    RUN_TEST(test_an_answer_that_comes_late);
    RUN_TEST(test_off_with_one_that_is_off);
    RUN_TEST(test_off_with_one_that_hangs);
    RUN_TEST(test_it_goes_off_by_itself);
    RUN_TEST(test_it_goes_off_during_a_command);
    RUN_TEST(test_it_goes_off_during_a_long_call);
    RUN_TEST(test_it_goes_off_during_the_start);
    RUN_TEST(test_it_restarts_by_itself);
    RUN_TEST(test_a_restart_nobody_saw);
    RUN_TEST(test_one_look_without_an_answer);
    RUN_TEST(test_it_hangs);
#if (CELL_AUTO_ON != 0)
    RUN_TEST(test_it_comes_on_later);
    RUN_TEST(test_a_card_that_comes_back);
#else
    RUN_TEST(test_it_is_left_off);
#endif
    RUN_TEST(test_the_uart_does_not_send);
    RUN_TEST(test_pin);
    RUN_TEST(test_pin_that_takes_time);
    RUN_TEST(test_pin_that_was_given_before);
    RUN_TEST(test_pin_that_is_not_needed);
    RUN_TEST(test_pin_that_is_missing);
    RUN_TEST(test_wrong_pin_is_tried_once);
    RUN_TEST(test_puk);
    RUN_TEST(test_no_sim);
    RUN_TEST(test_sim_that_is_found_late);
    RUN_TEST(test_pin_that_is_none);
    RUN_TEST(test_registered);
    RUN_TEST(test_roaming);
    RUN_TEST(test_no_signal);
    RUN_TEST(test_register_waits);
    RUN_TEST(test_a_network_that_goes_and_comes);
#if !IS_SIM800
    RUN_TEST(test_a_4g_network);
#endif
    RUN_TEST(test_a_line_in_front_of_its_answer);
    RUN_TEST(test_a_callback_calls_the_library);
    RUN_TEST(test_net_open);
    RUN_TEST(test_net_open_with_a_user);
    RUN_TEST(test_net_open_with_spaces);
    RUN_TEST(test_net_open_twice);
    RUN_TEST(test_net_open_refuses);
    RUN_TEST(test_net_open_too_early);
    RUN_TEST(test_net_open_while_off);
    RUN_TEST(test_net_open_that_fails);
    RUN_TEST(test_net_close);
    RUN_TEST(test_net_is_lost);
    RUN_TEST(test_net_is_lost_without_a_word);
    RUN_TEST(test_time_get);
    RUN_TEST(test_time_that_nobody_has_set);
    RUN_TEST(test_time_sync);
    RUN_TEST(test_ussd);
    RUN_TEST(test_ussd_in_ucs2);
    RUN_TEST(test_ussd_that_does_not_fit);
    RUN_TEST(test_ussd_that_is_refused);
    RUN_TEST(test_command);
    RUN_TEST(test_command_with_data);
}
