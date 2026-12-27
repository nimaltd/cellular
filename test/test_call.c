/**
 * @file        test_call.c
 * @brief       Tests of the calls.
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

#if (CELL_USE_CALL != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define NUMBER          "+989121234567"
#define CLCC(state)     LINE("+CLCC: 1,1," state ",0,0,\"" NUMBER "\",145,\"\"")

/* A key, as each module tells of it. */
#define KEY_5           (IS_SIM800 ? LINE("+DTMF: 5") : IS_QUECTEL ? LINE("+QTONEDET: 53") : LINE("+RXDTMF: 5"))
#define KEY_HASH        (IS_SIM800 ? LINE("+DTMF: #") : IS_QUECTEL ? LINE("+QTONEDET: 35") : LINE("+RXDTMF: #"))

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* What was told: "INCOMING +989121234567 NONE +989121234567 ". */
static char told[600];
static char keys[40];

void cell_call_cb(cell_call_t call, const char *number)
{
    static const char *const names[] = {"NONE ", "INCOMING ", "DIALING ", "RINGING ", "ACTIVE ", "HELD "};

    strcat(told, names[call]);
    strcat(told, number);
    strcat(told, " ");
}

void cell_call_key_cb(char key)
{
    size_t len = strlen(keys);

    keys[len]      = key;
    keys[len + 1U] = '\0';

    /* The same key is not told again by this. */
    cell_process();
}

static void begin(void)
{
    told[0] = '\0';
    keys[0] = '\0';
    start();
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_dial(void)
{
    begin();
    ASSERT_OK(cell_call_dial(NUMBER));
    ASSERT_HEARD(1U, "ATD" NUMBER ";");
    TEST_ASSERT_EQUAL_INT(CELL_CALL_DIALING, cell.data.call);
    process(1500U);
    TEST_ASSERT_EQUAL_STRING("DIALING " NUMBER " ", told);
    told[0] = '\0';

    fake.calls = CLCC("3");
    process(1500U);
    fake.calls = CLCC("0");
    process(1500U);
    TEST_ASSERT_EQUAL_STRING("RINGING " NUMBER " ACTIVE " NUMBER " ", told);
    told[0] = '\0';
    fake.calls = CLCC("1");
    process(1500U);
    TEST_ASSERT_EQUAL_STRING("HELD " NUMBER " ", told);
    told[0] = '\0';

    /* The other end hangs up, and the line that says so is not waited for. */
    fake.calls = "";
    fake_say(LINE("NO CARRIER"));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("NONE " NUMBER " ", told);

    /* Nobody asks any more. */
    fake_forget();
    process(5000U);
    ASSERT_HEARD(0U, "AT+CLCC");
}

static void test_dial_a_long_number(void)
{
    char number[CELL_NUMBER_SIZE + 1U];

    memset(number, '1', CELL_NUMBER_SIZE);
    number[CELL_NUMBER_SIZE] = '\0';
    begin();
    ASSERT_ERR(CELL_ERR_INVALID, cell_call_dial(number));
    number[CELL_NUMBER_SIZE - 1U] = '\0';
    ASSERT_OK(cell_call_dial(number));
    TEST_ASSERT_EQUAL_STRING(number, cell.data.number);
}

static void test_dial_that_nobody_answers(void)
{
    begin();
    ASSERT_OK(cell_call_dial(NUMBER));
    process(100U);
    told[0]    = '\0';
    fake.calls = "";

    /* The line is lost, and the look finds out. */
    process(1500U);
    TEST_ASSERT_EQUAL_STRING("NONE " NUMBER " ", told);
}

static void test_dial_refuses(void)
{
    begin();
    ASSERT_ERR(CELL_ERR_INVALID, cell_call_dial(""));
    ASSERT_ERR(CELL_ERR_INVALID, cell_call_dial("+98 912"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_call_dial("123;"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_call_dial("12345678901234567890123456789012345678901234567890"));
    ASSERT_HEARD(0U, "ATD*");

    fake_rule("ATD*", LINE("NO CARRIER"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_call_dial(NUMBER));
    fake_rule("ATD*", LINE("+CME ERROR: 30"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_call_dial(NUMBER));
    TEST_ASSERT_EQUAL_UINT16(30U, cell.data.error);
    process(2000U);
    TEST_ASSERT_EQUAL_STRING("", told);

    fake.creg  = 0U;
    fake.cereg = 0U;
    fake_say(LINE("+CREG: 0"));
    process(100U);
    ASSERT_ERR(CELL_ERR_NETWORK, cell_call_dial(NUMBER));
    ASSERT_ERR(CELL_ERR_NETWORK, cell_call_answer());
}

static void test_a_call_comes_in(void)
{
    begin();
    fake.calls = CLCC("4");
    fake_say(LINE("RING"));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("INCOMING " NUMBER " ", told);
    TEST_ASSERT_EQUAL_STRING(NUMBER, cell.data.number);
    told[0] = '\0';

    /* It rings on. */
    fake_say(LINE("RING"));
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("", told);

    ASSERT_OK(cell_call_answer());
    process(50U);
    TEST_ASSERT_EQUAL_STRING("ACTIVE " NUMBER " ", told);
    told[0] = '\0';
    ASSERT_OK(cell_call_end());
    process(50U);
    TEST_ASSERT_EQUAL_STRING("NONE " NUMBER " ", told);
    ASSERT_HEARD(1U, IS_SIM800 ? "ATH" : "AT+CHUP");
}

static void test_a_call_without_a_number(void)
{
    begin();
    fake.calls = LINE("+CLCC: 1,1,5,0,0,\"\",128");
    fake_say(LINE("RING"));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("INCOMING  ", told);
}

static void test_call_back(void)
{
    begin();
    fake.calls = CLCC("4");
    fake_say(LINE("RING"));
    process(100U);
    fake.calls = "";
    process(1500U);

    /* The number of the last call may be given as it is. */
    told[0] = '\0';
    ASSERT_OK(cell_call_dial(cell.data.number));
    ASSERT_HEARD(1U, "ATD" NUMBER ";");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("DIALING " NUMBER " ", told);
}

/* A second one that waits does not hide the one being talked to, and the internet of a 4G module is no
   call. */
static void test_several_at_once(void)
{
    begin();
    fake.calls = LINE("+CLCC: 1,0,0,1,0,\"\",128") "+CLCC: 2,1,5,0,0,\"111\",129\r\n+CLCC: 3,1,0,0,0,\"222\",129\r\n";
    fake_say(LINE("RING"));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("ACTIVE 222 ", told);
    told[0]    = '\0';
    fake.calls = LINE("+CLCC: 1,0,0,1,0,\"\",128");
    process(1100U);
    TEST_ASSERT_EQUAL_STRING("NONE 222 ", told);
}

static void test_a_look_that_fails(void)
{
    begin();
    ASSERT_OK(cell_call_dial(NUMBER));
    fake_rule("AT+CLCC", LINE("ERROR"));
    process(1500U);
    TEST_ASSERT_EQUAL_STRING("DIALING " NUMBER " ", told);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("DIALING " NUMBER " ", told);
    ASSERT_HEARD(2U, "AT+CLCC");
}

static void test_the_module_goes_off_in_a_call(void)
{
    begin();
    ASSERT_OK(cell_call_dial(NUMBER));
    process(100U);
    told[0] = '\0';
    ASSERT_OK(cell_off());
    process(100U);
    TEST_ASSERT_EQUAL_STRING("NONE " NUMBER " ", told);
}

static void test_keys(void)
{
    begin();
    ASSERT_OK(cell_call_dial(NUMBER));
    ASSERT_OK(cell_call_keys("1*#D"));
    ASSERT_HEARD(1U, "AT+VTS=\"1\"");
    ASSERT_HEARD(1U, "AT+VTS=\"*\"");
    ASSERT_HEARD(1U, "AT+VTS=\"#\"");
    ASSERT_HEARD(1U, "AT+VTS=\"D\"");
    ASSERT_ERR(CELL_ERR_INVALID, cell_call_keys("1x"));
    ASSERT_HEARD(4U, "AT+VTS=*");

    /* Without a call there is nobody to hear them. */
    fake.calls = "";
    ASSERT_ERR(CELL_ERR_ERROR, cell_call_keys("12"));
    ASSERT_HEARD(5U, "AT+VTS=*");
}

static void test_keys_from_the_other_end(void)
{
    begin();
    ASSERT_OK(cell_call_dial(NUMBER));
    fake_say(KEY_5);
    fake_say(KEY_HASH);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("5#", keys);

    /* Not more than there is room for, and those that came first. */
    for (uint32_t i = 0U; i < 20U; i++)
    {
        fake_say((i < 3U) ? KEY_HASH : KEY_5);
    }

    fake_spend(200U);
    keys[0] = '\0';
    cell_process();
    process(100U);
    TEST_ASSERT_EQUAL_STRING_LEN("###5555", keys, 7U);
    TEST_ASSERT_TRUE(strlen(keys) <= 20U);
}

static void test_null_arguments(void)
{
    ASSERT_STOPS(cell_call_dial(NULL));
    ASSERT_STOPS(cell_call_keys(NULL));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_call(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_dial);
    RUN_TEST(test_dial_a_long_number);
    RUN_TEST(test_dial_that_nobody_answers);
    RUN_TEST(test_dial_refuses);
    RUN_TEST(test_a_call_comes_in);
    RUN_TEST(test_a_call_without_a_number);
    RUN_TEST(test_call_back);
    RUN_TEST(test_several_at_once);
    RUN_TEST(test_a_look_that_fails);
    RUN_TEST(test_the_module_goes_off_in_a_call);
    RUN_TEST(test_keys);
    RUN_TEST(test_keys_from_the_other_end);
}

#endif /* CELL_USE_CALL */
