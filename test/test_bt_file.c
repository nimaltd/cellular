/**
 * @file        test_bt_file.c
 * @brief       Tests of files over Bluetooth.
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

#if (CELL_USE_BT_FILE != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define PHONE           "00:1A:7D:DA:71:11"

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* The names cell_bt_file_cb() was told, with a | behind each. */
static char came[400];

/*
 * ****************************************************************************************************
 * Callbacks
 * ****************************************************************************************************
*/

void cell_bt_file_cb(const char *name)
{
    size_t len = strlen(came);

    (void)snprintf(&came[len], sizeof(came) - len, "%s|", name);
}

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

static void begin(void)
{
    came[0] = '\0';
    start();
    ASSERT_OK(cell_bt_on("My device", NULL));
    (void)fake_near("Phone", PHONE, NULL);
    fake_forget();
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_null_arguments(void)
{
    ASSERT_STOPS(cell_bt_file_send(NULL, NULL, "a.txt"));
    ASSERT_STOPS(cell_bt_file_send(PHONE, NULL, NULL));
}

static void test_what_it_refuses(void)
{
    begin();
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send("00:1A", NULL, "a.txt"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send(PHONE, "1", "a.txt"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send(PHONE, NULL, ""));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send(PHONE, NULL, "a b.txt"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send(PHONE, NULL, "BtReceived\\"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send(PHONE, NULL, "BtReceived\\a,b.txt"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send(PHONE, NULL, "BtReceived\\..\\b.txt"));

    /* One longer than any that reaches cell_bt_file_cb(). */
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_file_send(PHONE, NULL, "BtReceived\\1234567890123456789012345678901234567890"
                                                                "123456789.jpg"));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

#if !IS_SIM800
static void test_a_module_without_it(void)
{
    begin();
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_file_send(PHONE, NULL, "a.txt"));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}
#else
static void test_send(void)
{
    begin();
    (void)fake_file("a.txt", true);
    ASSERT_OK(cell_bt_file_send(PHONE, NULL, "a.txt"));
    ASSERT_HEARD(1U, "AT+BTOPPPUSH=1,C:\\User\\a.txt");
    TEST_ASSERT_EQUAL_STRING("a.txt", fake.bt_pushed);

    /* There is none of that name. */
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_file_send(PHONE, NULL, "b.txt"));

    /* Its owner says no. */
    fake.near[0].closed = true;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_bt_file_send(PHONE, NULL, "a.txt"));

    /* Its owner says nothing, for two minutes. */
    fake.near[0].away = true;
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_bt_file_send(PHONE, NULL, "a.txt"));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", came);

    /* Theirs can come again after that. */
    fake.near[0].away   = false;
    fake.near[0].closed = false;
    fake_bt_push(0U, "c.txt", "x");
    process(500U);
    TEST_ASSERT_EQUAL_STRING("BtReceived\\c.txt|", came);
}

static void test_send_to_one_with_a_pin(void)
{
    begin();
    fake.near[0].pin = "0000";
    (void)fake_file("a.txt", true);
    ASSERT_OK(cell_bt_file_send(PHONE, "0000", "a.txt"));

    /* The PIN is gone once it is not needed. */
    TEST_ASSERT_EQUAL_STRING("", cell.priv.bt_key);
}

static void test_receive(void)
{
    char expected[64];

    begin();
    fake_bt_push(0U, "My photo.jpg", "0123456789");
    process(50U);
    ASSERT_HEARD(1U, "AT+BTOPPACPT=1");

    /* Not both at once. */
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_file_send(PHONE, NULL, "a.txt"));
    process(500U);
    TEST_ASSERT_EQUAL_STRING("BtReceived\\My photo.jpg|", came);

#if (CELL_USE_FILE != 0)
    uint32_t size;
    uint16_t len;
    char     text[20];

    ASSERT_OK(cell_file_size("BtReceived\\My photo.jpg", &size));
    TEST_ASSERT_EQUAL_UINT32(10U, size);
    ASSERT_OK(cell_file_read("BtReceived\\My photo.jpg", 0U, text, sizeof(text), &len));
    TEST_ASSERT_EQUAL_UINT32(10U, len);
    TEST_ASSERT_EQUAL_MEMORY("0123456789", text, 10U);
#endif

    /* It can go back. */
    ASSERT_OK(cell_bt_file_send(PHONE, NULL, "BtReceived\\My photo.jpg"));
    TEST_ASSERT_EQUAL_STRING("BtReceived\\My photo.jpg", fake.bt_pushed);
#if (CELL_USE_FILE != 0)
    ASSERT_OK(cell_file_delete("BtReceived\\My photo.jpg"));
#endif

    /* The longest name there is room for. */
    came[0] = '\0';
    (void)snprintf(expected, sizeof(expected), "BtReceived\\%s",
                   "1234567890123456789012345678901234567890123456789.jpg" + (53U - (CELL_BT_FILE_SIZE - 12U)));
    fake_bt_push(0U, &expected[11], "x");
    process(500U);
    TEST_ASSERT_EQUAL_UINT32(CELL_BT_FILE_SIZE - 1U, strlen(expected));
    TEST_ASSERT_EQUAL_UINT32(CELL_BT_FILE_SIZE, strlen(came));
    TEST_ASSERT_EQUAL_STRING_LEN(expected, came, CELL_BT_FILE_SIZE - 1U);
}

static void test_what_does_not_come_in(void)
{
    begin();

    /* A name that is too long, and one no command could read. */
    fake_bt_push(0U, "1234567890123456789012345678901234567890123456789.jpg", "x");
    process(500U);
    fake_bt_push(0U, "a,b.jpg", "x");
    process(500U);
    fake_bt_push(0U, "", "x");
    process(500U);
    ASSERT_HEARD(3U, "AT+BTOPPACPT=0");
    ASSERT_HEARD(0U, "AT+BTOPPACPT=1");

    /* One that breaks off. */
    fake.bt_breaks = true;
    fake_bt_push(0U, "a.jpg", "x");
    process(500U);
    TEST_ASSERT_EQUAL_STRING("", came);

    /* The next one is good again. */
    fake.bt_breaks = false;
    fake_bt_push(0U, "b.jpg", "x");
    process(500U);
    TEST_ASSERT_EQUAL_STRING("BtReceived\\b.jpg|", came);
}

static void test_the_module_restarts(void)
{
    begin();
    fake.near[0].away = true;
    fake_bt_push(0U, "a.jpg", "x");
    process(20U);
    ASSERT_HEARD(1U, "AT+BTOPPACPT=1");
    fake_cut();
    process(100U);
    fake_boot();
    process(30000U);
    TEST_ASSERT_EQUAL_STRING("", came);
    ASSERT_OK(cell_on(NULL));
    ASSERT_OK(cell_bt_on("My device", NULL));
    (void)fake_file("a.txt", true);
    fake.near[0].away = false;

    /* It does not take that one for on its way. */
    ASSERT_OK(cell_bt_file_send(PHONE, NULL, "a.txt"));
}
#endif

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_bt_file(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_what_it_refuses);
#if !IS_SIM800
    RUN_TEST(test_a_module_without_it);
#else
    RUN_TEST(test_send);
    RUN_TEST(test_send_to_one_with_a_pin);
    RUN_TEST(test_receive);
    RUN_TEST(test_what_does_not_come_in);
    RUN_TEST(test_the_module_restarts);
#endif
}

#endif /* CELL_USE_BT_FILE */
