/**
 * @file        test_bt_phone.c
 * @brief       Tests of the calls of a phone, and of headsets.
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

#if (CELL_USE_BT_PHONE != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define PHONE           "00:1A:7D:DA:71:11"
#define BOX             "B8:86:87:43:4B:6A"

/* Who turns it on again after a restart. */
#define AUTO            (CELL_AUTO_ON != 0)

/* The other modules have neither, and only one of these takes headsets. */
#define HAS_PHONE       (IS_SIM800 || IS_QUECTEL)
#define HAS_HEADSET     IS_SIM800

#define NUMBER          "+10000000000"

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* What cell_bt_phone_cb() was told: "INCOMING +10000000000 ". */
static char calls[400];

/*
 * ****************************************************************************************************
 * Callbacks
 * ****************************************************************************************************
*/

void cell_bt_phone_cb(cell_call_t call, const char *number)
{
    static const char *const names[] = {"NONE", "INCOMING", "DIALING", "RINGING", "ACTIVE", "HELD"};
    size_t                  len      = strlen(calls);

    (void)snprintf(&calls[len], sizeof(calls) - len, "%s %s ", names[call], number);
    TEST_ASSERT_EQUAL_INT(cell.data.bt_call, call);

    /* It may call the library. */
    TEST_ASSERT_TRUE(cell_bt_phone_volume(101U) != CELL_ERR_NONE);
}

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

static void begin(void)
{
    calls[0] = '\0';
    start();
    ASSERT_OK(cell_bt_on("My device", NULL));
    fake_forget();
}

#if HAS_PHONE
/* A phone comes, for its calls. */
static void begin_connected(void)
{
    begin();
    fake_bt_join(fake_near("Phone", PHONE, NULL), FAKE_PHONE);
    process(1000U);
    TEST_ASSERT_TRUE(cell.data.bt_phone);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.bt_phone_address);
    TEST_ASSERT_EQUAL_STRING("PHONE_CONNECTED ", events);
    events[0] = '\0';
    fake_forget();
}

static void assert_calls(const char *expected)
{
    process(2500U);
    TEST_ASSERT_EQUAL_STRING(expected, calls);
    calls[0] = '\0';
}

/* The phone is not asked for anything, for that long. */
static void assert_quiet(uint32_t ms)
{
    fake_forget();
    process(ms);
    ASSERT_HEARD(0U, IS_SIM800 ? "AT+BT*" : "AT+QBT*");
}

/* A SIM800 is asked, and is given the number. Quectel tells, and does not know it. */
#define KNOWN(number)   (IS_SIM800 ? (number) : "")
#endif

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_null_arguments(void)
{
    ASSERT_STOPS(cell_bt_phone_connect(NULL, NULL));
    ASSERT_STOPS(cell_bt_phone_keys(NULL));
    ASSERT_STOPS(cell_bt_headset_connect(NULL, NULL));
}

static void test_nobody_is_there(void)
{
    begin();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_phone_disconnect());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_phone_dial(NUMBER));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_phone_answer());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_phone_end());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_phone_keys("1"));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_phone_volume(50U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_headset_disconnect());
    process(3000U);
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_a_module_without_it(void)
{
    begin();
    (void)fake_near("Phone", PHONE, NULL);

    /* It does not even look for them. */
#if !HAS_PHONE
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_phone_connect(PHONE, NULL));
#endif
#if !HAS_HEADSET
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_headset_connect(PHONE, NULL));
#endif
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

#if HAS_PHONE
static void test_connect(void)
{
    begin();
    (void)fake_near("Phone", PHONE, NULL);
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_phone_connect("00:1A", NULL));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_phone_connect(PHONE, "12"));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());

    ASSERT_SOON(cell_bt_phone_connect(PHONE, NULL));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTCONNECT=1,2" : "AT+QBTHFPCONN=\"001a7dda7111\"");
    TEST_ASSERT_TRUE(cell.data.bt_phone);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.bt_phone_address);
    TEST_ASSERT_FALSE(cell.data.bt);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("PHONE_CONNECTED ", events);

    /* One at a time. */
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_phone_connect(PHONE, NULL));

    /* A serial port is another connection. */
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_disconnect());
    ASSERT_OK(cell_bt_connect(PHONE, NULL));
    TEST_ASSERT_TRUE(cell.data.bt && cell.data.bt_phone);
    ASSERT_OK(cell_bt_disconnect());
    TEST_ASSERT_TRUE(!cell.data.bt && cell.data.bt_phone);
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_forget());

    events[0] = '\0';
    ASSERT_OK(cell_bt_phone_disconnect());
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTDISCONN=2" : "AT+QBTHFPDISCONN=\"001a7dda7111\"");
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.bt_with[FAKE_PHONE]);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("PHONE_CLOSED ", events);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_phone_disconnect());

    /* It has paired by now, and that is enough. */
    ASSERT_OK(cell_bt_phone_connect(PHONE, NULL));
}

static void test_connect_that_fails(void)
{
    uint32_t near;

    begin();
    near = fake_near("Phone", PHONE, NULL);

    /* It has no calls. Quectel says nothing then. */
    fake.near[near].closed = true;
    ASSERT_ERR(IS_SIM800 ? CELL_ERR_REFUSED : CELL_ERR_TIMEOUT, cell_bt_phone_connect(PHONE, NULL));
    TEST_ASSERT_FALSE(cell.data.bt_phone);

    fake.near[near].closed = false;
    fake.near[near].away   = true;
    ASSERT_ERR(IS_SIM800 ? CELL_ERR_REFUSED : CELL_ERR_TIMEOUT, cell_bt_phone_connect(PHONE, NULL));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", events);
}

static void test_connect_that_breaks_off(void)
{
    begin();
    fake.near[fake_near("Phone", PHONE, NULL)].closed = true;

    /* It says so, and nobody waits for longer. */
    if (IS_QUECTEL)
    {
        fake_say(LINE("+QBTHFPSDCON: \"001a7dda7111\""));
        ASSERT_ERR(CELL_ERR_REFUSED, cell_bt_phone_connect(PHONE, NULL));
    }
}

static void test_the_phone_goes(void)
{
    begin_connected();
    fake_bt_call(4U, NUMBER);
    process(2500U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_INCOMING, cell.data.bt_call);
    calls[0] = '\0';

    fake_bt_leave(FAKE_PHONE);
    process(100U);
    TEST_ASSERT_FALSE(cell.data.bt_phone);
    TEST_ASSERT_EQUAL_STRING("PHONE_CLOSED ", events);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_NONE, cell.data.bt_call);

    /* Nobody is asked any more. */
    assert_quiet(5000U);

    /* Its call is over when it comes back, and nothing of it is left. */
    fake_bt_call(FAKE_NO_CALL, "");
    calls[0] = '\0';
    fake_bt_join(0U, FAKE_PHONE);
    assert_calls("");

#if IS_QUECTEL
    /* Not even when the next one says nothing of a call. */
    fake_bt_call(0U, NUMBER);
    process(100U);
    fake_bt_leave(FAKE_PHONE);
    process(100U);
    calls[0] = '\0';
    fake_say(LINE("+QBTHFPSCON: \"001a7dda7111\""));
    assert_calls("");
    TEST_ASSERT_TRUE(cell.data.bt_phone);
#endif
}

static void test_a_call_comes_in(void)
{
    char expected[100];

    begin_connected();
    process(3000U);

    /* Nothing is asked without a call. */
    assert_quiet(10000U);

    fake_bt_call(4U, NUMBER);
    process(300U);
    (void)snprintf(expected, sizeof(expected), "INCOMING %s ", KNOWN(NUMBER));
    assert_calls(expected);
    TEST_ASSERT_EQUAL_STRING(KNOWN(NUMBER), cell.data.bt_number);

    ASSERT_OK(cell_bt_phone_answer());
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTATA" : "AT+QBTHFPCALL=1,\"001a7dda7111\"");
    (void)snprintf(expected, sizeof(expected), "ACTIVE %s ", KNOWN(NUMBER));
    assert_calls(expected);

    fake_bt_call(1U, NUMBER);
    (void)snprintf(expected, sizeof(expected), "HELD %s ", KNOWN(NUMBER));
    assert_calls(expected);

    fake_bt_call(0U, NUMBER);
    process(1500U);
    calls[0] = '\0';
    ASSERT_OK(cell_bt_phone_end());
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTATH" : "AT+QBTHFPCALL=2,\"001a7dda7111\"");
    (void)snprintf(expected, sizeof(expected), "NONE %s ", KNOWN(NUMBER));
    assert_calls(expected);

    /* And it is quiet again. */
    assert_quiet(10000U);
}

static void test_refuse(void)
{
    begin_connected();
    fake_bt_call(4U, NUMBER);
    process(1500U);
    ASSERT_OK(cell_bt_phone_end());
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTATH" : "AT+QBTHFPCALL=0,\"001a7dda7111\"");
    process(1500U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_NONE, cell.data.bt_call);
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_phone_answer());

    /* A SIM800 is asked once more, whatever it said. */
    calls[0] = '\0';
    assert_calls("");
}

static void test_dial(void)
{
    char longest[CELL_NUMBER_SIZE + 1U];

    begin_connected();
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_phone_dial(""));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_phone_dial("+1 000"));
    memset(longest, '0', CELL_NUMBER_SIZE);
    longest[CELL_NUMBER_SIZE] = '\0';
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_phone_dial(longest));
    TEST_ASSERT_EQUAL_INT(CELL_CALL_NONE, cell.data.bt_call);
    ASSERT_OK(cell_bt_phone_dial(NUMBER));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTATD=" NUMBER : "AT+QBTHFPDIAL=0,\"001a7dda7111\",\"" NUMBER "\"");
    TEST_ASSERT_EQUAL_INT(CELL_CALL_DIALING, cell.data.bt_call);
    assert_calls("DIALING " NUMBER " ");

    fake_bt_call(3U, NUMBER);
    assert_calls("RINGING " NUMBER " ");
    fake_bt_call(0U, NUMBER);
    assert_calls("ACTIVE " NUMBER " ");
    ASSERT_OK(cell_bt_phone_end());
    assert_calls("NONE " NUMBER " ");

    /* The last one once more. The library does not know who that is, but a SIM800 says so. */
    ASSERT_OK(cell_bt_phone_dial(NULL));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTATDL" : "AT+QBTHFPDIAL=1,\"001a7dda7111\"");
    TEST_ASSERT_EQUAL_STRING("", cell.data.bt_number);
    process(2500U);
    TEST_ASSERT_EQUAL_STRING(KNOWN(NUMBER), cell.data.bt_number);
    ASSERT_OK(cell_bt_phone_end());
    process(2500U);

    /* The number that is there can be called again. */
    strcpy(cell.data.bt_number, "123");
    ASSERT_OK(cell_bt_phone_dial(cell.data.bt_number));
    TEST_ASSERT_EQUAL_STRING("123", cell.data.bt_number);
    process(2500U);
    ASSERT_OK(cell_bt_phone_end());
    process(2500U);

    longest[CELL_NUMBER_SIZE - 1U] = '\0';
    ASSERT_OK(cell_bt_phone_dial(longest));
    TEST_ASSERT_EQUAL_STRING(longest, cell.data.bt_number);
    process(2500U);
    ASSERT_OK(cell_bt_phone_end());
    process(2500U);

    /* The next one that calls is not that one. */
    calls[0] = '\0';
    fake_bt_call(4U, "+10000000001");
    assert_calls(IS_SIM800 ? "INCOMING +10000000001 " : "INCOMING  ");
}

static void test_a_phone_that_is_talking(void)
{
    begin();
    fake_bt_call(0U, NUMBER);
    fake_bt_join(fake_near("Phone", PHONE, NULL), FAKE_PHONE);
    process(1500U);
    TEST_ASSERT_EQUAL_STRING(IS_SIM800 ? "ACTIVE " NUMBER " " : "ACTIVE  ", calls);
    TEST_ASSERT_EQUAL_STRING("PHONE_CONNECTED ", events);
}

static void test_keys(void)
{
    begin_connected();
    fake_bt_call(0U, NUMBER);
    process(1500U);
    fake_forget();
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_phone_keys("12x"));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    ASSERT_ERR(IS_SIM800 ? CELL_ERR_NONE : CELL_ERR_UNSUPPORTED, cell_bt_phone_keys("19*#AD"));
    TEST_ASSERT_EQUAL_STRING(IS_SIM800 ? "19*#AD" : "", fake.bt_keys);

    /* It stops at the first one that does not work. */
    fake_bt_call(FAKE_NO_CALL, "");
    fake.bt_keys[0] = '\0';
    ASSERT_ERR(IS_SIM800 ? CELL_ERR_ERROR : CELL_ERR_UNSUPPORTED, cell_bt_phone_keys("12"));
    TEST_ASSERT_EQUAL_STRING(IS_SIM800 ? "1" : "", fake.bt_keys);
}

static void test_volume(void)
{
    static const uint8_t steps[][2] = {{0U, 0U}, {3U, 0U}, {4U, 1U}, {50U, 8U}, {96U, 14U}, {97U, 15U}, {100U, 15U}};

    begin_connected();
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_phone_volume(101U));

    for (size_t i = 0U; i < 7U; i++)
    {
        ASSERT_OK(cell_bt_phone_volume(steps[i][0]));

        /* Quectel has no 0. */
        TEST_ASSERT_EQUAL_UINT32((IS_QUECTEL && (steps[i][1] == 0U)) ? 1U : steps[i][1], fake.bt_volume);
    }
}

static void test_another_one_is_refused(void)
{
    begin_connected();
    (void)fake_near("Box", BOX, NULL);
#if IS_SIM800
    fake_bt_join(1U, FAKE_PHONE);
    process(500U);
    ASSERT_HEARD(1U, "AT+BTACPT=0");
#endif
    TEST_ASSERT_EQUAL_UINT32(0U, fake.bt_with[FAKE_PHONE]);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.bt_phone_address);
}

static void test_the_module_restarts(void)
{
    begin_connected();
    fake_bt_call(0U, NUMBER);
    process(1500U);
    calls[0] = '\0';

    fake_cut();
    process(100U);
    fake_boot();
    process(30000U);
    TEST_ASSERT_FALSE(cell.data.bt_phone);
    TEST_ASSERT_NOT_NULL(strstr(events, "PHONE_CLOSED "));
    TEST_ASSERT_EQUAL_INT(CELL_CALL_NONE, cell.data.bt_call);
    TEST_ASSERT_EQUAL_INT(AUTO, fake.bt_on);
}
#endif

#if IS_SIM800
static void test_a_module_that_is_asked_another_way(void)
{
    begin();
    fake.bt_lists = 2U;
    fake_bt_join(fake_near("Phone", PHONE, NULL), FAKE_PHONE);
    process(1500U);
    ASSERT_HEARD(1U, "AT+BTCIND=1");
    ASSERT_HEARD(1U, "AT+BTCLCCS=1");
    TEST_ASSERT_EQUAL_STRING("", calls);

    fake_bt_call(4U, NUMBER);
    assert_calls("INCOMING " NUMBER " ");
    fake_bt_call(0U, NUMBER);
    assert_calls("ACTIVE " NUMBER " ");
    fake_bt_call(1U, NUMBER);
    assert_calls("HELD " NUMBER " ");
    fake_bt_call(2U, "+10000000002");
    assert_calls("DIALING +10000000002 ");

    /* The one being talked to comes before the one that waits. */
    fake.bt_second = true;
    fake_bt_call(0U, NUMBER);
    assert_calls("ACTIVE " NUMBER " ");
    fake_bt_call(FAKE_NO_CALL, "");
    assert_calls("HELD +10000000009 ");
    fake.bt_second = false;
    process(1500U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_NONE, cell.data.bt_call);

    /* Its owner calls somebody, and nothing rings. */
    calls[0] = '\0';
    fake_bt_call(2U, NUMBER);
    assert_calls("DIALING " NUMBER " ");

    /* One that says 1 when it connects is told only once. */
    ASSERT_HEARD(1U, "AT+BTCIND=1");
}

static void test_a_module_that_does_not_know(void)
{
    begin();
    fake.bt_lists = 0U;
    fake_bt_join(fake_near("Phone", PHONE, NULL), FAKE_PHONE);
    process(1500U);
    ASSERT_OK(cell_bt_phone_dial(NUMBER));
    process(5000U);

    /* What we did is all that is known. */
    TEST_ASSERT_EQUAL_STRING("DIALING " NUMBER " ", calls);
}

static void test_a_module_that_says_nothing(void)
{
    begin();
    fake.bt_quiet = true;
    fake_bt_join(fake_near("Phone", PHONE, NULL), FAKE_PHONE);
    process(1500U);
    assert_quiet(5000U);

    /* It is not looked at before the phone can have begun. */
    ASSERT_OK(cell_bt_phone_dial(NUMBER));
    process(900U);
    ASSERT_HEARD(0U, "AT+BTCLCC?");
    fake.bt_call = 3U;
    assert_calls("DIALING " NUMBER " RINGING " NUMBER " ");

    /* Once a second from then on. */
    fake_forget();
    process(5000U);
    TEST_ASSERT_UINT32_WITHIN(1U, 5U, fake_count("AT+BTCLCC?"));

    /* At once after what we did. */
    ASSERT_OK(cell_bt_phone_end());
    process(100U);
    TEST_ASSERT_EQUAL_STRING("NONE " NUMBER " ", calls);
    calls[0] = '\0';
    fake_bt_call(4U, NUMBER);
    process(1500U);
    TEST_ASSERT_EQUAL_STRING("INCOMING " NUMBER " ", calls);
    calls[0] = '\0';
    ASSERT_OK(cell_bt_phone_answer());
    process(100U);
    TEST_ASSERT_EQUAL_STRING("ACTIVE " NUMBER " ", calls);
}

static void test_a_call_ends_without_a_word(void)
{
    begin_connected();
    fake_bt_call(0U, NUMBER);
    process(1500U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_ACTIVE, cell.data.bt_call);

    /* It is looked at each second. */
    fake.bt_call = FAKE_NO_CALL;
    fake_forget();
    process(1100U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_NONE, cell.data.bt_call);
    ASSERT_HEARD(1U, "AT+BTCLCC?");
}

static void test_a_headset(void)
{
    begin();
    (void)fake_near("Headset", BOX, "0000");
    ASSERT_SOON(cell_bt_headset_connect(BOX, "0000"));
    ASSERT_HEARD(1U, "AT+BTCONNECT=1,6");
    TEST_ASSERT_TRUE(cell.data.bt_headset);
    TEST_ASSERT_EQUAL_STRING(BOX, cell.data.bt_headset_address);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("HEADSET_CONNECTED ", events);

    /* Our calls are heard there from now on. */
    TEST_ASSERT_EQUAL_UINT32(5U, fake.bt_sound);
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_headset_connect(BOX, NULL));
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_forget());

    events[0] = '\0';
    ASSERT_OK(cell_bt_headset_disconnect());
    ASSERT_HEARD(1U, "AT+BTDISCONN=3");
    TEST_ASSERT_FALSE(cell.data.bt_headset);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("HEADSET_CLOSED ", events);

    /* It comes by itself too, and goes. */
    events[0] = '\0';
    fake_bt_join(0U, FAKE_HEADSET);
    process(1000U);
    TEST_ASSERT_EQUAL_UINT32(5U, fake.bt_sound);
    fake_bt_leave(FAKE_HEADSET);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("HEADSET_CONNECTED HEADSET_CLOSED ", events);

    /* One that is gone at once gets no sound. */
    fake_forget();
    fake_say(LINE("+BTCONNECT: 3,\"Headset\",b8:86:87:43:4b:6a,\"HFP\"")
             LINE("+BTDISCONN: \"Headset\",b8:86:87:43:4b:6a,\"HFP\""));
    ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 1000U));
    process(1000U);
    ASSERT_HEARD(0U, "AT+CHFA*");
}

static void test_a_headset_and_a_phone(void)
{
    begin_connected();
    (void)fake_near("Headset", BOX, NULL);
    fake_bt_join(1U, FAKE_HEADSET);
    process(1000U);
    TEST_ASSERT_TRUE(cell.data.bt_phone && cell.data.bt_headset);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.bt_phone_address);
    TEST_ASSERT_EQUAL_STRING(BOX, cell.data.bt_headset_address);

    fake_bt_leave(FAKE_PHONE);
    process(100U);
    TEST_ASSERT_TRUE(!cell.data.bt_phone && cell.data.bt_headset);
    ASSERT_OK(cell_bt_off());
    TEST_ASSERT_FALSE(cell.data.bt_headset);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("HEADSET_CONNECTED PHONE_CLOSED HEADSET_CLOSED ", events);
}
#endif

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_bt_phone(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_nobody_is_there);
    RUN_TEST(test_a_module_without_it);
#if HAS_PHONE
    RUN_TEST(test_connect);
    RUN_TEST(test_connect_that_fails);
    RUN_TEST(test_connect_that_breaks_off);
    RUN_TEST(test_the_phone_goes);
    RUN_TEST(test_a_call_comes_in);
    RUN_TEST(test_refuse);
    RUN_TEST(test_dial);
    RUN_TEST(test_a_phone_that_is_talking);
    RUN_TEST(test_keys);
    RUN_TEST(test_volume);
    RUN_TEST(test_another_one_is_refused);
    RUN_TEST(test_the_module_restarts);
#endif
#if IS_SIM800
    RUN_TEST(test_a_module_that_is_asked_another_way);
    RUN_TEST(test_a_module_that_does_not_know);
    RUN_TEST(test_a_module_that_says_nothing);
    RUN_TEST(test_a_call_ends_without_a_word);
    RUN_TEST(test_a_headset);
    RUN_TEST(test_a_headset_and_a_phone);
#endif
}

#endif /* CELL_USE_BT_PHONE */
