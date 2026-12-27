/**
 * @file        test_bt.c
 * @brief       Tests of Bluetooth.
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

#if (CELL_USE_BT != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define PHONE           "00:1A:7D:DA:71:11"
#define BOX             "B8:86:87:43:4B:6A"
#define CAR             "C4:0B:CB:3E:68:62"

/* Who turns it on again after a restart. */
#define AUTO            (CELL_AUTO_ON != 0)

/* What a phone asks for besides, that nobody here wants. */
#if (CELL_USE_BT_PHONE != 0)
#define OTHER           "PBAP"
#else
#define OTHER           "HFP"
#endif

/* A7670 and Quectel cannot give the PIN of another device. */
#define TAKES_KEYS      (IS_SIM800 || (IS_SIM7600 && !IS_A7670))

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

static uint8_t  back[4000];
static uint32_t idles;

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

static void begin(void)
{
    start();
    ASSERT_OK(cell_bt_on("My device", NULL));
    fake_forget();
}

/* A phone comes to us. */
static void come(void)
{
    fake_bt_connect(fake_near("Phone", PHONE, NULL), NULL);
    process(1000U);

    if (IS_SIM800)
    {
        fake_bt_send(FAKE_WORD, strlen(FAKE_WORD));
        process(100U);
    }

    TEST_ASSERT_TRUE(cell.data.bt);
    TEST_ASSERT_EQUAL_STRING("BT_CONNECTED ", events);
    events[0] = '\0';
    fake_forget();
}

static void begin_connected(void)
{
    begin();
    come();
}

/* All there is, once it has had the time to come. */
static uint16_t take(void)
{
    uint16_t   all = 0U;
    uint16_t   len;
    cell_err_t err;

    do
    {
        err  = cell_bt_receive(&back[all], (uint16_t)(sizeof(back) - all), &len, 200U);
        all += len;
    }
    while (err == CELL_ERR_NONE);

    ASSERT_ERR(CELL_ERR_TIMEOUT, err);

    return all;
}

static void count_idle(void)
{
    idles++;
}

static void assert_got(const void *data, size_t len)
{
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(len, fake.bt_got_len);
    TEST_ASSERT_EQUAL_MEMORY(data, fake.bt_got, len);
    fake.bt_got_len = 0U;
}

/*
 * ****************************************************************************************************
 * Tests: on and off
 * ****************************************************************************************************
*/

static void test_null_arguments(void)
{
    cell_bt_device_t list[1];
    uint16_t         len;
    uint8_t          count;

    ASSERT_STOPS(cell_bt_on(NULL, NULL));
    ASSERT_STOPS(cell_bt_scan(NULL, 1U, &count));
    ASSERT_STOPS(cell_bt_scan(list, 1U, NULL));
    ASSERT_STOPS(cell_bt_connect(NULL, NULL));
    ASSERT_STOPS(cell_bt_send(NULL, 1U));
    ASSERT_STOPS(cell_bt_receive(NULL, 1U, &len, 0U));
    ASSERT_STOPS(cell_bt_receive(back, 1U, NULL, 0U));
}

static void test_on(void)
{
    static const char *const sim800[]  = {"AT+BTHOST=My device", "AT+BTPAIRCFG=0", "AT+BTSPPGET=0", NULL};
    static const char *const sim7600[] = {"AT+BTHOST=\"My device\"", "AT+BTIOCAP=3", "AT+BTSPPSRV=1", NULL};
    static const char *const a7670[]   = {"AT+BTHOST=My device", "AT+BTIOCAP=3", "AT+BTSPPSRV=1", NULL};
    static const char *const quectel[] = {"AT+QBTPWR=*", "AT+QBTNAME=0,\"My device\"", "AT+QBTSCANMODE=3", NULL};

    start();
    ASSERT_OK(cell_bt_on("My device", NULL));
    assert_told(IS_SIM800 ? sim800 : IS_A7670 ? a7670 : IS_QUECTEL ? quectel : sim7600);
    TEST_ASSERT_TRUE(fake.bt_on);
    TEST_ASSERT_TRUE(fake.bt_visible);
    TEST_ASSERT_EQUAL_STRING("My device", fake.bt_name);

    /* Again, with another name. It goes off for that. */
    ASSERT_HEARD(IS_SIM800 ? 1U : 0U, IS_QUECTEL ? "AT+QBTPWR=0" : "AT+BTPOWER=0");
    fake_forget();
    ASSERT_OK(cell_bt_on("012345678901234567", NULL));
    ASSERT_HEARD(1U, IS_QUECTEL ? "AT+QBTPWR=0" : "AT+BTPOWER=0");
    TEST_ASSERT_TRUE(fake.bt_on);
    TEST_ASSERT_EQUAL_STRING("012345678901234567", fake.bt_name);
    process(1000U);
    TEST_ASSERT_FALSE(cell.data.bt);
    TEST_ASSERT_EQUAL_STRING("", events);

    /* That is the end of a connection. */
    come();
    ASSERT_OK(cell_bt_on("My device", NULL));
    TEST_ASSERT_FALSE(cell.data.bt);
    process(10U);
    TEST_ASSERT_EQUAL_STRING("BT_CLOSED ", events);
}

static void test_on_refuses(void)
{
    static const char *const names[] = {"", "0123456789012345678", "a\"b", "a\nb", NULL};
    static const char *const pins[]  = {"", "123", "12345", "12a4", NULL};

    ASSERT_ERR(CELL_ERR_OFF, cell_bt_on("My device", NULL));
    start();

    for (uint32_t i = 0U; names[i] != NULL; i++)
    {
        ASSERT_ERR(CELL_ERR_INVALID, cell_bt_on(names[i], NULL));
    }

    for (uint32_t i = 0U; pins[i] != NULL; i++)
    {
        ASSERT_ERR(CELL_ERR_INVALID, cell_bt_on("My device", pins[i]));
    }

    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_no_bluetooth(void)
{
    start();
    fake.bt_none = true;
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_on("My device", NULL));
    TEST_ASSERT_FALSE(cell.priv.bt_wanted);

    /* Nobody tries again. */
    fake_forget();
    process(60000U);
    ASSERT_HEARD(0U, "AT+BT*");
    ASSERT_HEARD(0U, "AT+QBT*");
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("Hi", 2U));
}

static void test_a_pin_of_ours(void)
{
    start();

#if IS_SIM800
    uint32_t phone = fake_near("Phone", PHONE, NULL);

    ASSERT_OK(cell_bt_on("My device", "4711"));
    ASSERT_HEARD(1U, "AT+BTPAIRCFG=1,4711");
    TEST_ASSERT_EQUAL_STRING("4711", fake.bt_pin);

    fake_bt_connect(phone, "1234");
    process(1000U);
    TEST_ASSERT_EQUAL_UINT32(0U, fake.bt_paired_count);
    fake_bt_connect(phone, "4711");
    process(1000U);
    fake_bt_send(FAKE_WORD, strlen(FAKE_WORD));
    process(100U);
    TEST_ASSERT_TRUE(cell.data.bt);

    /* And none again. */
    ASSERT_OK(cell_bt_on("My device", NULL));
    TEST_ASSERT_EQUAL_STRING("", fake.bt_pin);

    /* Firmware that cannot do it: not without one behind the user's back. */
    fake.firmware_old = true;
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_on("My device", "4711"));
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("Hi", 2U));
    ASSERT_OK(cell_bt_on("My device", NULL));
#else
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_on("My device", "4711"));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    TEST_ASSERT_FALSE(fake.bt_on);
#endif
}

static void test_off(void)
{
    cell_bt_device_t list[1];
    uint8_t          count = 7U;

    /* Nothing to do. */
    ASSERT_OK(cell_bt_off());
    begin_connected();
    ASSERT_OK(cell_bt_off());
    TEST_ASSERT_FALSE(fake.bt_on);
    process(10U);
    TEST_ASSERT_EQUAL_STRING("BT_CLOSED ", events);

    ASSERT_ERR(CELL_ERR_OFF, cell_bt_scan(list, 1U, &count));
    TEST_ASSERT_EQUAL_UINT8(0U, count);
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_connect(PHONE, NULL));
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_disconnect());
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("Hi", 2U));
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_forget());

    /* It stays so. */
    fake_forget();
    process(60000U);
    ASSERT_HEARD(0U, "AT+BT*");
    ASSERT_HEARD(0U, "AT+QBT*");
}

static void test_the_module_restarts(void)
{
    begin_connected();

    /* It says so by itself, or is found out by a question. */
    fake_cut();
    fake_boot();
    process(60000U);
    TEST_ASSERT_FALSE(cell.data.bt);
    TEST_ASSERT_EQUAL_INT(AUTO, fake.bt_on);

    if (AUTO)
    {
        TEST_ASSERT_EQUAL_STRING("BT_CLOSED UNREGISTERED OFF ON REGISTERED ", events);
        TEST_ASSERT_EQUAL_STRING("My device", fake.bt_name);
        ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_send("Hi", 2U));
    }
    else
    {
        TEST_ASSERT_EQUAL_STRING("BT_CLOSED UNREGISTERED OFF ", events);
        ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("Hi", 2U));
        ASSERT_OK(cell_on(NULL));
        ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("Hi", 2U));
        ASSERT_OK(cell_bt_on("My device", NULL));
        ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_send("Hi", 2U));
    }
}

static void test_it_does_not_come_back_at_once(void)
{
    begin();
    fake_cut();
    fake_boot();

    /* It is asked for twice, half a minute apart, and then it goes. */
    fake.bt_none = true;
    process(40000U);
    ASSERT_HEARD(AUTO ? 2U : 0U, IS_SIM800 ? "AT+BTSTATUS?" : IS_QUECTEL ? "AT+QBTPWR?" : "AT+BTPOWER?");
    fake.bt_none = false;
    process(30000U);
    TEST_ASSERT_EQUAL_INT(AUTO, fake.bt_on);
}

static void test_off_with_the_module(void)
{
    uint16_t len;

    begin_connected();
    fake_bt_send("Hello", 5U);
    process(100U);
    ASSERT_OK(cell_off());
    process(5000U);
    TEST_ASSERT_FALSE(cell.data.bt);

    /* What came before can still be read. */
    ASSERT_OK(cell_bt_receive(back, sizeof(back), &len, 0U));
    TEST_ASSERT_EQUAL_UINT16(5U, len);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_receive(back, sizeof(back), &len, 0U));
#if (CELL_POWER == CELL_POWER_SELF)
    fake_boot();
#endif
    ASSERT_OK(cell_on(NULL));
    process(40000U);

    /* Not wanted any more. */
    TEST_ASSERT_FALSE(fake.bt_on);
}

/*
 * ****************************************************************************************************
 * Tests: other devices
 * ****************************************************************************************************
*/

static void test_scan(void)
{
    /* 33 bytes, and the last character of two lies over the end of the room. */
    static const char *const long_name = "012345678901234567890123456789\xD8\xB3\x31";
    cell_bt_device_t         list[5];
    uint8_t                  count;
    uint32_t                 began;

    begin();
    ASSERT_OK(cell_bt_scan(list, 5U, &count));
    TEST_ASSERT_EQUAL_UINT8(0U, count);

    /* The first has nearly an address in its name, the second no name, and the last just fits. */
    fake_near("My phone, x" BOX, PHONE, NULL);
    fake_near("", BOX, NULL);
    fake_near(long_name, CAR, NULL);
    fake_near("0123456789012345678901234567890", "00:00:00:00:00:01", NULL);
    began = fake_now();
    memset(list, 0xA5, sizeof(list));
    ASSERT_OK(cell_bt_scan(list, 5U, &count));
    TEST_ASSERT_TRUE((fake_now() - began) < 15000U);

    /* One of them was found twice. */
    TEST_ASSERT_EQUAL_UINT8(4U, count);
    TEST_ASSERT_EQUAL_STRING(PHONE, list[0].address);
    TEST_ASSERT_EQUAL_STRING("My phone, x" BOX, list[0].name);
    TEST_ASSERT_EQUAL_STRING(BOX, list[1].address);
    TEST_ASSERT_EQUAL_STRING("", list[1].name);
    TEST_ASSERT_EQUAL_STRING(CAR, list[2].address);
    TEST_ASSERT_EQUAL_STRING_LEN(long_name, list[2].name, 30U);
    TEST_ASSERT_EQUAL_UINT32(30U, strlen(list[2].name));
    TEST_ASSERT_EQUAL_STRING("00:00:00:00:00:01", list[3].address);
    TEST_ASSERT_EQUAL_STRING("0123456789012345678901234567890", list[3].name);

    /* No room for the third. */
    fake.near[0].name = "01234567890123456789012345678901";
    fake.near[1].name = "x" CAR;
    memset(list, 0xA5, sizeof(list));
    ASSERT_OK(cell_bt_scan(list, 2U, &count));
    TEST_ASSERT_EQUAL_UINT8(2U, count);
    TEST_ASSERT_EQUAL_STRING("0123456789012345678901234567890", list[0].name);
    TEST_ASSERT_EQUAL_STRING(BOX, list[1].address);
    TEST_ASSERT_EQUAL_STRING("x" CAR, list[1].name);
    TEST_ASSERT_EQUAL_HEX8(0xA5U, list[2].address[0]);
    TEST_ASSERT_FALSE(cell.data.bt);
}

static void test_scan_that_never_ends(void)
{
    cell_bt_device_t list[4];
    uint8_t          count;
    uint32_t         began;

    begin();
    fake_near("Phone", PHONE, NULL);
    fake.bt_endless = true;
    began           = fake_now();
    ASSERT_OK(cell_bt_scan(list, 4U, &count));
    TEST_ASSERT_EQUAL_UINT8(1U, count);
    TEST_ASSERT_UINT32_WITHIN(1000U, 25500U, fake_now() - began);
    ASSERT_HEARD(1U, IS_QUECTEL ? "AT+QBTINQUIRY=0" : "AT+BTSCAN=0");

    /* One that is told of later does not go into a list that may be gone. */
    fake.near[0].away = true;
    ASSERT_OK(cell_bt_scan(list, 4U, &count));
    TEST_ASSERT_EQUAL_UINT8(0U, count);
    memset(list, 0xA5, sizeof(list));
    fake_say(IS_QUECTEL ? LINE("+QBTINQUIRY: \"c40bcb3e6862\",50,Car") : LINE("+BTSCAN: 0,2,\"Car\"," CAR ",-55"));
    process(100U);
    TEST_ASSERT_EQUAL_HEX8(0xA5U, list[0].address[0]);
    TEST_ASSERT_EQUAL_HEX8(0xA5U, list[1].address[0]);
}

static void test_scan_that_tells_nonsense(void)
{
    static const char *const sim800  = LINE("OK") LINE("+BTSCAN: 0,1") LINE("+BTSCAN: 0,2,\"Phone\",00:1a:7d")
                                       LINE("+BTSCAN: 0,3,\"Phone\",00:1a:7d:da:71:11:22,-5") LINE("+BTSCAN: 1");
    static const char *const quectel = LINE("OK") LINE("+QBTINQUIRY: \"\",50") LINE("+QBTINQUIRY: \"001a7d\",50,Phone")
                                       LINE("+QBTINQUIRY: \"001a7dda711122\",50,Phone") LINE("+QBTINQSTATE: 0");
    cell_bt_device_t         list[4];
    uint8_t                  count = 7U;

    begin();
    fake_rule(IS_SIM800 ? "AT+BTSCAN=1,10" : IS_QUECTEL ? "AT+QBTINQUIRY=1" : "AT+BTSCAN=1,0,10",
              IS_QUECTEL ? quectel : sim800);
    ASSERT_OK(cell_bt_scan(list, 4U, &count));
    TEST_ASSERT_EQUAL_UINT8(0U, count);
}

static void test_scan_that_the_module_leaves(void)
{
    cell_bt_device_t list[4];
    uint8_t          count;
    uint32_t         began;

    begin();
    fake_near("Phone", PHONE, NULL);

    /* It goes off in the middle, and says so. */
    fake_rule(IS_SIM800 ? "AT+BTSCAN=1,10" : IS_QUECTEL ? "AT+QBTINQUIRY=1" : "AT+BTSCAN=1,0,10",
              IS_QUECTEL ? LINE("OK") LINE("POWERED DOWN") : LINE("OK") LINE("NORMAL POWER DOWN"));
    began = fake_now();
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_scan(list, 4U, &count));
    TEST_ASSERT_EQUAL_UINT8(0U, count);
    TEST_ASSERT_TRUE((fake_now() - began) < 1000U);
}

#if IS_SIM7600
static void test_scan_that_says_ok_last(void)
{
    cell_bt_device_t list[4];
    uint8_t          count;
    uint32_t         began;

    begin();
    fake_near("Phone", PHONE, NULL);
    fake_near("A box", BOX, NULL);
    fake.bt_ok_late = true;
    began           = fake_now();
    ASSERT_OK(cell_bt_scan(list, 4U, &count));
    TEST_ASSERT_EQUAL_UINT8(2U, count);
    TEST_ASSERT_TRUE((fake_now() - began) < 12000U);
}
#endif

static void test_connect(void)
{
    uint32_t box;

    begin();
    fake_near("Phone", PHONE, NULL);
    box = fake_near("A, box", BOX, NULL);
    ASSERT_SOON(cell_bt_connect("b8:86:87:43:4b:6a", NULL));
    TEST_ASSERT_EQUAL_UINT32(box, fake.bt_linked);
    TEST_ASSERT_TRUE(cell.data.bt);
    TEST_ASSERT_EQUAL_STRING(BOX, cell.data.bt_address);
    process(1U);
    TEST_ASSERT_EQUAL_STRING("BT_CONNECTED ", events);

    /* There is no word to say here. */
    ASSERT_OK(cell_bt_send("Hello", 5U));
    assert_got("Hello", 5U);
    fake_bt_send(FAKE_WORD, strlen(FAKE_WORD));
    process(100U);
    TEST_ASSERT_EQUAL_UINT16(strlen(FAKE_WORD), take());
    TEST_ASSERT_EQUAL_MEMORY(FAKE_WORD, back, strlen(FAKE_WORD));

    /* One at a time. */
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_connect(PHONE, NULL));
    events[0] = '\0';
    ASSERT_OK(cell_bt_disconnect());
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.bt_linked);
    TEST_ASSERT_FALSE(cell.data.bt);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("BT_CLOSED ", events);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_disconnect());

    /* They know each other now, so nobody looks for it. */
    fake_forget();
    ASSERT_OK(cell_bt_connect(BOX, NULL));
    ASSERT_HEARD(0U, IS_SIM800 ? "AT+BTSCAN=1,10" : "AT+BTSCAN=1,0,10");
    TEST_ASSERT_EQUAL_UINT32(box, fake.bt_linked);
}

static void test_connect_refuses(void)
{
    static const char *const wrong[] = {"", "Phone", "00:1A:7D:DA:71", "00:1A:7D:DA:71:1", "00:1A:7D:DA:71:111",
                                        "00:1A:7D:DA:71:1G", "00:1A:7D:DA:71:11:", NULL};
    static const char *const keys[]  = {"", "123", "12345678901234567", "12a4", NULL};

    begin();

    for (uint32_t i = 0U; wrong[i] != NULL; i++)
    {
        ASSERT_ERR(CELL_ERR_INVALID, cell_bt_connect(wrong[i], NULL));
    }

    for (uint32_t i = 0U; keys[i] != NULL; i++)
    {
        ASSERT_ERR(CELL_ERR_INVALID, cell_bt_connect(PHONE, keys[i]));
    }

    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_connect_that_fails(void)
{
    uint32_t phone;
    uint32_t began;

    begin();
    phone = fake_near("Phone", PHONE, NULL);

    /* Another one is there. */
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_bt_connect(BOX, NULL));
    ASSERT_HEARD(0U, "AT+BTPAIR=*");

    /* It does not want to pair. */
    fake.near[phone].shy = true;
    ASSERT_ERR(IS_QUECTEL ? CELL_ERR_TIMEOUT : CELL_ERR_REFUSED, cell_bt_connect(PHONE, NULL));
    fake.near[phone].shy = false;

    /* It has nothing to connect to. */
    fake.near[phone].closed = true;
    began                   = fake_now();
    ASSERT_ERR(IS_QUECTEL ? CELL_ERR_TIMEOUT : CELL_ERR_REFUSED, cell_bt_connect(PHONE, NULL));
    TEST_ASSERT_TRUE((fake_now() - began) < 32000U);
    fake.near[phone].closed = false;

    process(10U);
    TEST_ASSERT_EQUAL_STRING("", events);
    ASSERT_OK(cell_bt_connect(PHONE, NULL));
}

static void test_the_pin_of_another(void)
{
    begin();
    fake_near("HC-05", BOX, "1234");

#if TAKES_KEYS
    fake_near("Printer", CAR, "1234567890123456");
    ASSERT_ERR(CELL_ERR_REFUSED, cell_bt_connect(BOX, NULL));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTPAIR=1,0" : "AT+BTPAIR=6,0");
    ASSERT_ERR(CELL_ERR_REFUSED, cell_bt_connect(BOX, "4321"));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.bt_paired_count);
    ASSERT_OK(cell_bt_connect(BOX, "1234"));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTPAIR=2,1234" : "AT+BTPAIR=6,1,1234");
    TEST_ASSERT_TRUE(cell.data.bt);

    /* Whoever asks next does not get it. */
    TEST_ASSERT_EQUAL_STRING("", cell.priv.bt_key);
    ASSERT_OK(cell_bt_disconnect());
    ASSERT_OK(cell_bt_connect(CAR, "1234567890123456"));
#elif IS_A7670
    ASSERT_ERR(CELL_ERR_REFUSED, cell_bt_connect(BOX, "1234"));
#else
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_connect(BOX, "1234"));
    ASSERT_HEARD(0U, "AT+QBTSPPCONN=*");
#endif
}

#if !IS_QUECTEL
static void test_answers_that_come_first(void)
{
    /* Both ends are so fast that it comes in front of the OK. */
    begin();
    fake_near("Phone", PHONE, NULL);
    fake.bt_paired_count = 1U;
    fake.bt_paired[0]    = 0U;
    ASSERT_OK(cell_bt_forget());
    fake_rule("AT+BTPAIR=0,1", IS_SIM800 ? LINE("OK") LINE("+BTPAIRING: \"Phone\",00:1a:7d:da:71:11,263153")
                                         : LINE("OK") LINE("+BTPAIRING: 1, Phone, " PHONE ", 263153"));
    fake_rule("AT+BTPAIR=1,1", LINE("+BTPAIR: 0") LINE("OK"));

    uint32_t began = fake_now();

    ASSERT_ERR(CELL_ERR_REFUSED, cell_bt_connect(PHONE, NULL));
    ASSERT_HEARD(1U, "AT+BTPAIR=1,1");
    TEST_ASSERT_TRUE((fake_now() - began) < 15000U);

    /* And one that never says how it went. */
    fake_rule("AT+BTPAIR=1,1", LINE("OK"));
    fake_rule("AT+BTPAIR=0,1", IS_SIM800 ? LINE("OK") LINE("+BTPAIRING: \"Phone\",00:1a:7d:da:71:11,263153")
                                         : LINE("OK") LINE("+BTPAIRING: 1, Phone, " PHONE ", 263153"));
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_bt_connect(PHONE, NULL));
}
#endif

#if IS_SIM7600
static void test_a_step_that_fails(void)
{
    uint32_t began;

    /* It does not get ready. */
    start();
    fake_rules("AT+BTIOCAP=3", LINE("ERROR"), 1000U);
    began = fake_now();
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_on("My device", NULL));
    TEST_ASSERT_UINT32_WITHIN(3000U, 11000U, fake_now() - began);
    TEST_ASSERT_TRUE(fake_count("AT+BTIOCAP=3") < 40U);
    ASSERT_HEARD(0U, "AT+BTSPPSRV=1");
}

static void test_a_server_that_fails(void)
{
    /* Nobody could connect then. */
    start();
    fake_rules("AT+BTSPPSRV=1", LINE("OK") LINE("+BTSPPSRV: 0"), 1000U);
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_on("My device", NULL));
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("Hi", 2U));
}

static void test_one_that_is_not_forgotten(void)
{
    uint32_t began;

    begin();
    fake_near("Phone", PHONE, NULL);
    fake.bt_paired_count = 1U;
    fake.bt_paired[0]    = 0U;
    fake_rule("AT+BTUNPAIR=1", LINE("OK") LINE("+BTUNPAIR: 0"));
    began = fake_now();
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_forget());

    /* The list says itself where it ends. */
    TEST_ASSERT_TRUE((fake_now() - began) < 900U);
}

static void test_the_end_with_a_number(void)
{
    begin_connected();
    fake_say(LINE("+BTSPPCONN: 0,7"));
    process(100U);
    TEST_ASSERT_FALSE(cell.data.bt);
}

static void test_what_it_can_ask(void)
{
    begin();

    /* These three are only told. */
    fake_say(LINE("+BTPAIRING: 4, Phone, " PHONE));
    process(100U);
    fake_say(LINE("+BTPAIRING: 5, Phone, " PHONE));
    process(100U);
    fake_say(LINE("+BTPAIRING: 7, Phone, " PHONE));
    process(100U);
    ASSERT_HEARD(0U, "AT+BTPAIR=*");

    fake_rules("AT+BTPAIR=*", LINE("OK"), 3U);
    fake_say(LINE("+BTPAIRING: 3, Phone, " PHONE));
    process(100U);
    ASSERT_HEARD(1U, "AT+BTPAIR=3,1");
    fake_say(LINE("+BTPAIRING: 2, Phone, " PHONE));
    process(100U);
    ASSERT_HEARD(1U, "AT+BTPAIR=2,0");
    fake_say(LINE("+BTPAIRING: 6, Phone, " PHONE));
    process(100U);
    ASSERT_HEARD(1U, "AT+BTPAIR=6,0");
}
#endif

static void test_nobody_answers_before_it_is_on(void)
{
    /* The module has it on from an earlier run of the program. */
    start();
    fake_say(IS_SIM800 ? LINE("+BTPAIRING: \"Phone\",00:1a:7d:da:71:11,263153")
                       : LINE("+BTPAIRING: 1, Phone, " PHONE ", 263153"));
    process(1000U);
    ASSERT_HEARD(0U, "AT+BT*");

    /* And not later either. */
    ASSERT_OK(cell_bt_on("My device", NULL));
    process(1000U);
    ASSERT_HEARD(0U, "AT+BTPAIR=*");
}

static void test_a_phone_connects(void)
{
    uint32_t phone;

    begin();
    phone = fake_near("My phone, 2", PHONE, NULL);
    fake_bt_connect(phone, NULL);
    process(1000U);
    TEST_ASSERT_EQUAL_UINT32(phone, fake.bt_linked);

    if (IS_SIM800)
    {
        /* What it says before the word is a command for the module, and nothing can be sent. */
        ASSERT_HEARD(1U, "AT+BTPAIR=1,1");
        ASSERT_HEARD(1U, "AT+BTACPT=1");
        fake_bt_send("Hello", 5U);
        process(100U);
        TEST_ASSERT_FALSE(cell.data.bt);
        TEST_ASSERT_EQUAL_STRING("", events);
        ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_send("Hi", 2U));
        fake_bt_send(FAKE_WORD, strlen(FAKE_WORD));
        process(100U);
    }

    TEST_ASSERT_TRUE(cell.data.bt);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.bt_address);
    TEST_ASSERT_EQUAL_STRING("BT_CONNECTED ", events);

    /* The word is not for the user, but only the first time. */
    fake_bt_send(FAKE_WORD, strlen(FAKE_WORD));
    fake_bt_send("Hello", 5U);
    process(100U);
    TEST_ASSERT_EQUAL_UINT16(strlen(FAKE_WORD) + 5U, take());
    TEST_ASSERT_EQUAL_MEMORY(FAKE_WORD "Hello", back, strlen(FAKE_WORD) + 5U);
    ASSERT_OK(cell_bt_send("Hi", 2U));
    assert_got("Hi", 2U);

    /* It goes, and comes again without a question. */
    events[0] = '\0';
    fake_bt_close();
    process(100U);
    TEST_ASSERT_FALSE(cell.data.bt);
    TEST_ASSERT_EQUAL_STRING("BT_CLOSED ", events);
    fake_forget();
    fake_bt_connect(phone, NULL);
    process(1000U);
    ASSERT_HEARD(0U, "AT+BTPAIR=1,1");

    if (IS_SIM800)
    {
        TEST_ASSERT_FALSE(cell.data.bt);
        fake_bt_send(FAKE_WORD, strlen(FAKE_WORD));
        process(100U);
    }

    TEST_ASSERT_TRUE(cell.data.bt);
    TEST_ASSERT_EQUAL_UINT16(0U, take());
}

#if IS_SIM800
static void test_it_never_gets_ready(void)
{
    uint32_t began;

    start();
    fake_rules("AT+BTSTATUS?", LINE("+BTSTATUS: 0") LINE("OK"), 1000U);
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_bt_on("My device", NULL));
    TEST_ASSERT_TRUE((fake_now() - began) < 30000U);
    TEST_ASSERT_TRUE(fake_count("AT+BTSTATUS?") < 100U);
}

static void test_a_module_without_the_word(void)
{
    /* What comes first is for the user then. */
    begin();
    fake.bt_plain = true;
    fake_bt_connect(fake_near("Phone", PHONE, NULL), NULL);
    process(1000U);
    TEST_ASSERT_FALSE(cell.data.bt);
    fake_bt_send("SIMCOMSPPFORAPQ", 15U);
    process(100U);
    TEST_ASSERT_TRUE(cell.data.bt);
    TEST_ASSERT_EQUAL_UINT16(15U, take());
    TEST_ASSERT_EQUAL_MEMORY("SIMCOMSPPFORAPQ", back, 15U);
}

static void test_what_is_not_wanted_is_refused(void)
{
    begin_connected();
    fake_say(LINE("+BTCONNECTING: \"00:1a:7d:da:71:11\",\"" OTHER "\""));
    process(100U);
    ASSERT_HEARD(1U, "AT+BTACPT=0");
    ASSERT_HEARD(0U, "AT+BTACPT=1");

    /* And so is a second phone. */
    fake_forget();
    fake_say(LINE("+BTCONNECTING: \"b8:86:87:43:4b:6a\",\"SPP\""));
    process(100U);
    ASSERT_HEARD(1U, "AT+BTACPT=0");

    /* What is said about it is not about the serial port. */
    fake_say(LINE("+BTDISCONN: \"Phone\",00:1a:7d:da:71:11,\"" OTHER "\""));
    fake_say(LINE("+BTCONNECT: 2,\"Phone\",00:1a:7d:da:71:11,\"" OTHER "\""));
    process(100U);
    TEST_ASSERT_TRUE(cell.data.bt);
    ASSERT_OK(cell_bt_send("Hi", 2U));
    ASSERT_OK(cell_bt_disconnect());
    ASSERT_HEARD(1U, "AT+BTDISCONN=1");
}

static void test_one_that_came_only_half_way(void)
{
    /* It asked, and was never heard of again. The next one is ours, and needs no word. */
    begin();
    fake_say(LINE("+BTCONNECTING: \"00:1a:7d:da:71:11\",\"SPP\""));
    process(100U);
    fake_near("A box", BOX, NULL);
    ASSERT_OK(cell_bt_connect(BOX, NULL));
    TEST_ASSERT_TRUE(cell.data.bt);
}
#endif

static void test_forget(void)
{
    begin();
    fake_near("Phone", PHONE, NULL);
    fake_near("A box", BOX, NULL);
    fake_near("Car", CAR, NULL);
    fake.bt_paired_count = 3U;
    fake.bt_paired[0]    = 2U;
    fake.bt_paired[1]    = 0U;
    fake.bt_paired[2]    = 1U;

#if IS_QUECTEL
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_forget());
#else
    ASSERT_OK(cell_bt_connect(PHONE, NULL));
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_forget());
    TEST_ASSERT_EQUAL_UINT32(3U, fake.bt_paired_count);
    ASSERT_OK(cell_bt_disconnect());
    ASSERT_OK(cell_bt_forget());
    TEST_ASSERT_EQUAL_UINT32(0U, fake.bt_paired_count);
    ASSERT_OK(cell_bt_forget());
#endif
}

/*
 * ****************************************************************************************************
 * Tests: bytes
 * ****************************************************************************************************
*/

static void test_send(void)
{
    static uint8_t data[3000];

    for (uint32_t i = 0U; i < sizeof(data); i++)
    {
        /* Every byte there is, but for Quectel, which has only text. */
        data[i] = (uint8_t)(IS_QUECTEL ? ('0' + (i % 75U)) : i);
    }

    begin();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_send(data, 1U));
    come();
    ASSERT_OK(cell_bt_send(data, 0U));
    ASSERT_OK(cell_bt_send(data, 1U));
    assert_got(data, 1U);
    ASSERT_OK(cell_bt_send(data, sizeof(data)));
    assert_got(data, sizeof(data));

    /* What does not get there is told. */
#if IS_SIM800
    fake.send_says = LINE("SEND FAIL");
#else
    fake_rule(IS_QUECTEL ? "AT+QBTSPPSENDDATA=*" : "AT+BTSPPSEND=*",
              IS_QUECTEL ? LINE("ERROR") : LINE("OK") LINE("+BTSPPSEND: 0"));
#endif
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_send(data, 1U));

#if IS_QUECTEL
    /* A line end would be the end of the command. Nothing of it goes. */
    memset(data, 'a', 500U);
    data[499] = (uint8_t)'\n';
    fake_forget();
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_send(data, 500U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_send("a\"b", 3U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_send("\"b", 2U));
    ASSERT_HEARD(0U, "AT+QBTSPPSENDDATA=*");
    ASSERT_OK(cell_bt_send("\xD8\xB3 ~", 4U));
    assert_got("\xD8\xB3 ~", 4U);
#endif
}

static void test_send_to_one_that_goes(void)
{
    begin_connected();

    /* While the bytes are on their way. */
    fake_rule(IS_QUECTEL ? "AT+QBTSPPSENDDATA=*" : "AT+BTSPPSEND=*",
              IS_SIM800    ? LINE("+BTDISCONN: \"Phone\",00:1a:7d:da:71:11,\"SPP\"") LINE("ERROR")
              : IS_QUECTEL ? LINE("+QBTSPPSDCON: \"001a7dda7111\"") LINE("ERROR")
                           : LINE("+BTSPPCONN: 0") LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_send("Hi", 2U));
    TEST_ASSERT_FALSE(cell.data.bt);
}

static void test_receive(void)
{
    uint8_t  data[400];
    uint16_t len;
    uint32_t began;

    for (uint32_t i = 0U; i < sizeof(data); i++)
    {
        data[i] = (uint8_t)(IS_QUECTEL ? ('0' + (i % 75U)) : i);
    }

    begin();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_receive(back, 10U, &len, 1000U));
    come();
    len = 7U;
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_receive(back, 0U, &len, 0U));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_bt_receive(back, 10U, &len, 0U));
    began   = fake_now();
    in_idle = count_idle;
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_bt_receive(back, 10U, &len, 500U));
    in_idle = NULL;
    TEST_ASSERT_UINT32_WITHIN(20U, 500U, fake_now() - began);
#if (OSAL_RTOS == OSAL_RTOS_NONE)
    TEST_ASSERT_TRUE(idles > 10U);
#endif

    /* In parts, and more than the room holds over the time. */
    for (uint32_t i = 0U; i < 10U; i++)
    {
        fake_bt_send(data, 100U);
        process(100U);
        ASSERT_OK(cell_bt_receive(back, 33U, &len, 0U));
        TEST_ASSERT_EQUAL_UINT16(33U, len);
        TEST_ASSERT_EQUAL_MEMORY(data, back, 33U);
        ASSERT_OK(cell_bt_receive(back, sizeof(back), &len, 0U));
        TEST_ASSERT_EQUAL_UINT16(67U, len);
        TEST_ASSERT_EQUAL_MEMORY(&data[33], back, 67U);
    }

    /* It waits for the first one, and no longer. */
    fake_bt_send(data, 1U);
    ASSERT_OK(cell_bt_receive(back, 1U, &len, 1000U));
    TEST_ASSERT_EQUAL_UINT16(1U, len);

    /* Whoever has gone can still be read. */
    fake_bt_send(data, 20U);
    fake_bt_close();
    process(100U);
    TEST_ASSERT_FALSE(cell.data.bt);
    ASSERT_OK(cell_bt_receive(back, sizeof(back), &len, 0U));
    TEST_ASSERT_EQUAL_UINT16(20U, len);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_receive(back, sizeof(back), &len, 0U));
}

static void test_too_much_came(void)
{
    uint8_t  data[CELL_BT_SIZE + 1U];
    uint16_t len;

    for (uint32_t i = 0U; i < sizeof(data); i++)
    {
        data[i] = (uint8_t)('0' + (i % 75U));
    }

    /* As much as fits is no loss. */
    begin_connected();
    fake_bt_send(data, CELL_BT_SIZE);
    process(200U);
    TEST_ASSERT_EQUAL_UINT16(CELL_BT_SIZE, take());
    TEST_ASSERT_EQUAL_MEMORY(data, back, CELL_BT_SIZE);

    /* One more is, and nothing comes behind the hole before that was told. */
    fake_bt_send(data, CELL_BT_SIZE + 1U);
    process(200U);
    ASSERT_OK(cell_bt_receive(back, 10U, &len, 0U));
    fake_bt_send("Hello", 5U);
    process(100U);
    ASSERT_OK(cell_bt_receive(back, sizeof(back), &len, 0U));
    TEST_ASSERT_EQUAL_UINT16(CELL_BT_SIZE - 10U, len);
    ASSERT_ERR(CELL_ERR_LOST, cell_bt_receive(back, sizeof(back), &len, 0U));
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_bt_receive(back, sizeof(back), &len, 0U));
    fake_bt_send("Hello", 5U);
    TEST_ASSERT_EQUAL_UINT16(5U, take());

    /* The next one does not get what the last one left. */
    fake_bt_send(data, CELL_BT_SIZE + 1U);
    process(200U);
    fake_bt_close();
    process(100U);
    fake_bt_connect(0U, NULL);
    process(1000U);

    if (IS_SIM800)
    {
        fake_bt_send(FAKE_WORD, strlen(FAKE_WORD));
        process(100U);
    }

    TEST_ASSERT_TRUE(cell.data.bt);
    TEST_ASSERT_EQUAL_UINT16(0U, take());
}

#if IS_QUECTEL
static void test_a_line_end_in_a_text(void)
{
    begin_connected();
    fake_bt_send("Hello\r\n", 7U);
    fake_bt_send("a\"b", 3U);
    TEST_ASSERT_EQUAL_UINT16(9U, take());
    TEST_ASSERT_EQUAL_MEMORY("Hello\na\"b", back, 9U);
}
#endif

#if IS_SIM7600 && !IS_A7670
static void test_characters(void)
{
    /* One of two bytes, one of three, and a byte. Then digits that are not four. */
    begin_connected();
    fake_say(LINE("+BTSPPRECV: 6, 063320AC00FF"));
    fake_say(LINE("+BTSPPRECV: 2,004"));
    TEST_ASSERT_EQUAL_UINT16(6U, take());
    TEST_ASSERT_EQUAL_MEMORY("\xD8\xB3\xE2\x82\xAC\xFF", back, 6U);
}
#endif

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_bt(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_on);
    RUN_TEST(test_on_refuses);
    RUN_TEST(test_no_bluetooth);
    RUN_TEST(test_a_pin_of_ours);
    RUN_TEST(test_off);
    RUN_TEST(test_the_module_restarts);
    RUN_TEST(test_it_does_not_come_back_at_once);
    RUN_TEST(test_off_with_the_module);
    RUN_TEST(test_scan);
    RUN_TEST(test_scan_that_never_ends);
    RUN_TEST(test_scan_that_tells_nonsense);
    RUN_TEST(test_scan_that_the_module_leaves);
#if IS_SIM7600
    RUN_TEST(test_scan_that_says_ok_last);
#endif
    RUN_TEST(test_connect);
    RUN_TEST(test_connect_refuses);
    RUN_TEST(test_connect_that_fails);
    RUN_TEST(test_the_pin_of_another);
#if !IS_QUECTEL
    RUN_TEST(test_answers_that_come_first);
#endif
#if IS_SIM7600
    RUN_TEST(test_a_step_that_fails);
    RUN_TEST(test_a_server_that_fails);
    RUN_TEST(test_one_that_is_not_forgotten);
    RUN_TEST(test_the_end_with_a_number);
    RUN_TEST(test_what_it_can_ask);
#endif
    RUN_TEST(test_nobody_answers_before_it_is_on);
    RUN_TEST(test_a_phone_connects);
#if IS_SIM800
    RUN_TEST(test_it_never_gets_ready);
    RUN_TEST(test_a_module_without_the_word);
    RUN_TEST(test_what_is_not_wanted_is_refused);
    RUN_TEST(test_one_that_came_only_half_way);
#endif
    RUN_TEST(test_forget);
    RUN_TEST(test_send);
    RUN_TEST(test_send_to_one_that_goes);
    RUN_TEST(test_receive);
    RUN_TEST(test_too_much_came);
#if IS_QUECTEL
    RUN_TEST(test_a_line_end_in_a_text);
#endif
#if IS_SIM7600 && !IS_A7670
    RUN_TEST(test_characters);
#endif
}

#endif /* CELL_USE_BT */
