/**
 * @file        test_file.c
 * @brief       Tests of the files and the sound.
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

#if (CELL_USE_FILE != 0)

/*
 * ****************************************************************************************************
 * Files
 * ****************************************************************************************************
*/

static uint8_t bytes[FAKE_FILE_SIZE + 1U];
static uint8_t back[FAKE_FILE_SIZE + 1U];

/* Bytes that look like the lines of a module here and there. */
static void make_bytes(void)
{
    static const char text[] = "\r\nOK\r\n\r\nERROR\r\n+CFTRANTX: 0\r\n> CONNECT\r\n+FSATTRI: 1\r\n";

    for (uint32_t i = 0U; i < sizeof(bytes); i++)
    {
        bytes[i] = ((i % 512U) < (sizeof(text) - 1U)) ? (uint8_t)text[i % 512U] : (uint8_t)((i * 11U) + (i >> 8));
    }
}

static void test_write(void)
{
    fake_file_t *file;
    uint32_t    size;

    make_bytes();
    start();
    ASSERT_OK(cell_file_write("log.txt", bytes, 5000U));
    file = fake_file("log.txt", false);
    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_EQUAL_UINT32(5000U, file->size);
    TEST_ASSERT_EQUAL_MEMORY(bytes, file->data, 5000U);
    ASSERT_OK(cell_file_size("log.txt", &size));
    TEST_ASSERT_EQUAL_UINT32(5000U, size);

    /* Nothing is left of the old one. */
    ASSERT_OK(cell_file_write("log.txt", &bytes[7], 3U));
    file = fake_file("log.txt", false);
    TEST_ASSERT_EQUAL_UINT32(3U, file->size);
    TEST_ASSERT_EQUAL_MEMORY(&bytes[7], file->data, 3U);

    ASSERT_OK(cell_file_write("all.bin", bytes, FAKE_FILE_SIZE));
    TEST_ASSERT_EQUAL_MEMORY(bytes, fake_file("all.bin", false)->data, FAKE_FILE_SIZE);
    ASSERT_ERR(CELL_ERR_INVALID, cell_file_write("log.txt", bytes, 0U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_file_write("log.txt", bytes, FAKE_FILE_SIZE + 1U));
}

static void read_back(uint32_t offset, uint16_t size, uint16_t expected)
{
    uint16_t len = 1U;

    memset(back, 0x5A, (size_t)size + 1U);
    ASSERT_OK(cell_file_read("log.txt", offset, back, size, &len));
    TEST_ASSERT_EQUAL_UINT16(expected, len);

    if (expected > 0U)
    {
        TEST_ASSERT_EQUAL_MEMORY(&bytes[offset], back, expected);
    }

    TEST_ASSERT_EQUAL_HEX8(0x5AU, back[expected]);
}

static void read_every_way(void)
{
    /* It begins with a line end, and has more of what a module says. */
    ASSERT_OK(cell_file_write("log.txt", bytes, 3000U));

    for (uint16_t size = 1U; size < 12U; size++)
    {
        read_back(0U, size, size);
        read_back(1U, size, size);
        read_back(100U, size, size);
        read_back(2995U, size, (size < 5U) ? size : 5U);
    }

    read_back(0U, 3000U, 3000U);
    read_back(0U, 3001U, 3000U);
    read_back(511U, 2000U, 2000U);
    read_back(2999U, 100U, 1U);
    read_back(3000U, 100U, 0U);
    read_back(100000U, 100U, 0U);
    read_back(0U, 0U, 0U);

    /* The next command gets its own answer. */
    read_back(0U, 10U, 10U);
    fake_rule("AT+CSQ", LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_command("AT+CSQ", "OK", NULL, 0U, 1000U));
}

static void test_read(void)
{
    make_bytes();
    start();
    read_every_way();
}

/* Another firmware does it a little differently. */
static void test_read_the_other_way(void)
{
    fake.front   = !fake.front;
    fake.ok_late = !fake.ok_late;
    make_bytes();
    start();
    read_every_way();
}

static void test_read_all_of_a_large_one(void)
{
    uint16_t len;

    make_bytes();
    start();
    ASSERT_OK(cell_file_write("log.txt", bytes, FAKE_FILE_SIZE));
    ASSERT_OK(cell_file_read("log.txt", 0U, back, FAKE_FILE_SIZE, &len));
    TEST_ASSERT_EQUAL_UINT16(FAKE_FILE_SIZE, len);
    TEST_ASSERT_EQUAL_MEMORY(bytes, back, FAKE_FILE_SIZE);
}

/* A shorter one in the place of an old one. */
static void test_write_over(void)
{
    uint32_t size;

    make_bytes();
    start();
    ASSERT_OK(cell_file_write("log.txt", bytes, 100U));
    ASSERT_OK(cell_file_write("log.txt", "ab", 2U));
    ASSERT_OK(cell_file_size("log.txt", &size));
    TEST_ASSERT_EQUAL_UINT32(2U, size);
}

static void test_a_file_that_is_not_there(void)
{
    uint32_t size = 5U;
    uint16_t len  = 5U;

    start();
    ASSERT_ERR(CELL_ERR_ERROR, cell_file_size("none", &size));
    TEST_ASSERT_EQUAL_UINT32(0U, size);
#if IS_QUECTEL
    /* A list with nothing in it. */
    fake_rule("AT+QFLST=*", LINE("OK"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_file_size("none", &size));
#endif
    ASSERT_ERR(CELL_ERR_ERROR, cell_file_read("none", 0U, back, 10U, &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    ASSERT_ERR(CELL_ERR_ERROR, cell_file_delete("none"));
}

static void test_delete(void)
{
    start();
    ASSERT_OK(cell_file_write("a", "1", 1U));
    ASSERT_OK(cell_file_delete("a"));
    TEST_ASSERT_NULL(fake_file("a", false));
}

static void test_names(void)
{
    static const char *const bad[] =
    {
        "", "a b", "a\"", "a,1", "C:/a", "a\\b", "a\r\nAT", "a*", "\xC3\xA9", "01234567890123456789012345678901234567890",
        NULL,
    };
    uint32_t size;
    uint16_t len;

    start();

    for (uint32_t i = 0U; bad[i] != NULL; i++)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE(CELL_ERR_INVALID, cell_file_write(bad[i], "1", 1U), bad[i]);
        ASSERT_ERR(CELL_ERR_INVALID, cell_file_read(bad[i], 0U, back, 1U, &len));
        size = 5U;
        ASSERT_ERR(CELL_ERR_INVALID, cell_file_size(bad[i], &size));
        TEST_ASSERT_EQUAL_UINT32(0U, size);
        ASSERT_ERR(CELL_ERR_INVALID, cell_file_delete(bad[i]));
    }

    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    ASSERT_OK(cell_file_write("0123456789-_.azAZ0123456789-_.azAZ012345", "1", 1U));
}

/* The bytes stop in the middle. */
static void test_a_read_that_breaks_off(void)
{
    uint16_t len;
    uint32_t began;

    make_bytes();
    start();
    ASSERT_OK(cell_file_write("log.txt", bytes, 100U));
    fake_rule(IS_SIM800 ? "AT+FSREAD=*" : IS_SIM7600 ? "AT+CFTRANTX=*" : "AT+QFREAD=*",
              IS_SIM800 ? "\r\nabc" : IS_SIM7600 ? "\r\n+CFTRANTX: DATA,50\r\nabc" : "\r\nCONNECT 50\r\nabc");
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_file_read("log.txt", 0U, back, 50U, &len));
    TEST_ASSERT_UINT32_WITHIN(1000U, 30000U, fake_now() - began);
    TEST_ASSERT_EQUAL_UINT16(0U, len);

    /* What comes later goes nowhere near the user's room. */
    memset(back, 0x5A, 60U);
    fake_say("0123456789012345678901234567890123456789012345678901234567890\r\nOK\r\n");
    fake_say(IS_SIM7600 ? "\r\n+CFTRANTX: DATA,5\r\nabcde\r\n" : IS_QUECTEL ? "\r\nCONNECT 5\r\nabcde\r\nOK\r\n" : "");
    process(1000U);
    TEST_ASSERT_EACH_EQUAL_HEX8(0x5AU, back, 60U);
    read_back(0U, 50U, 50U);
}

static void test_a_write_that_fails(void)
{
    start();
    fake_rule(IS_SIM800 ? "AT+FSCREATE=*" : IS_SIM7600 ? "AT+CFTRANRX=*" : "AT+QFUPL=*", LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_file_write("a", "1", 1U));
    ASSERT_OK(cell_file_write("a", "1", 1U));
}

static void test_null_arguments(void)
{
    uint32_t size;
    uint16_t len;

    ASSERT_STOPS(cell_file_write(NULL, "a", 1U));
    ASSERT_STOPS(cell_file_write("a", NULL, 1U));
    ASSERT_STOPS(cell_file_read(NULL, 0U, back, 1U, &len));
    ASSERT_STOPS(cell_file_read("a", 0U, NULL, 1U, &len));
    ASSERT_STOPS(cell_file_read("a", 0U, back, 1U, NULL));
    ASSERT_STOPS(cell_file_size(NULL, &size));
    ASSERT_STOPS(cell_file_size("a", NULL));
    ASSERT_STOPS(cell_file_delete(NULL));
}

#endif /* CELL_USE_FILE */

#if (CELL_USE_AUDIO != 0)

/*
 * ****************************************************************************************************
 * Sound
 * ****************************************************************************************************
*/

/* The file is at its end. */
#define PLAYED      (IS_SIM800 ? LINE("+CREC: 0") : IS_SIM7600 ? LINE("+AUDIOSTATE: audio play stop") : LINE("+QPSND: 0"))

static void test_record(void)
{
    start();

    /* One of the last time is in the way. */
    TEST_ASSERT_NOT_NULL(fake_file("recording.wav", true));
    ASSERT_OK(cell_audio_record("recording.wav", false));
    TEST_ASSERT_TRUE(fake.recording);
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CREC=1,\"C:\\User\\recording.wav\",0"
                     : IS_A7670  ? "AT+CREC=1,\"C:/recording.wav\""
                     : IS_SIM7600 ? "AT+CREC=1,\"E:/recording.wav\"" : "AT+QAUDRD=1,\"recording.wav\",13,0");
    ASSERT_HEARD(0U, "AT+DDET=0");
    ASSERT_ERR(CELL_ERR_BUSY, cell_audio_record("recording.wav", false));
    ASSERT_ERR(CELL_ERR_BUSY, cell_audio_play("recording.wav", false));
    ASSERT_OK(cell_audio_stop());
    TEST_ASSERT_FALSE(fake.recording);

    /* There is nothing to stop any more. */
    fake_forget();
    ASSERT_OK(cell_audio_stop());
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("", events);

    ASSERT_ERR(CELL_ERR_INVALID, cell_audio_record("a b.wav", false));
    ASSERT_ERR(CELL_ERR_INVALID, cell_audio_play("", false));
}

static void test_record_a_call(void)
{
    start();
    ASSERT_OK(cell_audio_record("call.amr", true));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CREC=1,\"C:\\User\\call.amr\",0"
                     : IS_A7670  ? "AT+CREC=2,\"C:/call.amr\""
                     : IS_SIM7600 ? "AT+CREC=2,\"E:/call.amr\"" : "AT+QAUDRD=1,\"call.amr\",3,1");

    /* It cannot listen for keys meanwhile, and does so again afterwards. */
    ASSERT_HEARD(IS_SIM800 ? 1U : 0U, "AT+DDET=0");
    ASSERT_HEARD(0U, "AT+DDET=1");
    ASSERT_OK(cell_audio_stop());
    ASSERT_HEARD((IS_SIM800 && (CELL_USE_CALL != 0)) ? 1U : 0U, "AT+DDET=1");
}

static void test_play(void)
{
    start();
    ASSERT_OK(cell_audio_play("hello.wav", false));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CREC=4,\"C:\\User\\hello.wav\",0,*"
                     : IS_A7670  ? "AT+CCMXPLAY=\"C:/hello.wav\",0,0"
                     : IS_SIM7600 ? "AT+CCMXPLAY=\"E:/hello.wav\",0,0" : "AT+QPSND=1,\"hello.wav\",0,0,1");
    ASSERT_ERR(CELL_ERR_BUSY, cell_audio_play("hello.wav", false));
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("", events);

    fake.playing = false;
    fake_say(PLAYED);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("PLAYED ", events);

    /* Into a call, and stopped by the user, who is not told then. */
    events[0] = '\0';
    fake_forget();
    ASSERT_OK(cell_audio_play("hello.wav", true));
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+CREC=4,\"C:\\User\\hello.wav\",0,*"
                     : IS_A7670  ? "AT+CCMXPLAY=\"C:/hello.wav\",1,0"
                     : IS_SIM7600 ? "AT+CCMXPLAY=\"E:/hello.wav\",1,0" : "AT+QPSND=1,\"hello.wav\",0,1,1");
    ASSERT_OK(cell_audio_stop());
    TEST_ASSERT_FALSE(fake.playing);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("", events);
    ASSERT_OK(cell_audio_play("hello.wav", false));
}

static void test_sound_that_fails(void)
{
    start();
    fake_rules(IS_SIM800 ? "AT+CREC=*" : IS_SIM7600 ? "AT+CREC=*" : "AT+QAUDRD=*", LINE("ERROR"), 1U);
    ASSERT_ERR(CELL_ERR_ERROR, cell_audio_record("a.wav", false));
    fake_rules(IS_SIM800 ? "AT+CREC=*" : IS_SIM7600 ? "AT+CCMXPLAY=*" : "AT+QPSND=*", LINE("ERROR"), 1U);
    ASSERT_ERR(CELL_ERR_ERROR, cell_audio_play("a.wav", false));

    /* Neither of them is taken for one that is under way. */
    ASSERT_OK(cell_audio_play("a.wav", false));
    fake.playing = false;
    fake_say(PLAYED);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("PLAYED ", events);

#if (CELL_POWER != CELL_POWER_SELF)
    /* The sound ends with the module. */
    ASSERT_OK(cell_audio_record("a.wav", false));
    ASSERT_OK(cell_off());
    ASSERT_OK(cell_on(NULL));
    ASSERT_OK(cell_audio_play("a.wav", false));
    ASSERT_OK(cell_off());
    ASSERT_OK(cell_on(NULL));
    ASSERT_OK(cell_audio_record("b.wav", false));
#endif
}

static void test_null_names(void)
{
    ASSERT_STOPS(cell_audio_record(NULL, false));
    ASSERT_STOPS(cell_audio_play(NULL, false));
}

#endif /* CELL_USE_AUDIO */

#if (CELL_USE_FILE != 0) || (CELL_USE_AUDIO != 0)

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_file(void)
{
    UnitySetTestFile(__FILE__);
#if (CELL_USE_FILE != 0)
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_write);
    RUN_TEST(test_read);
    RUN_TEST(test_read_the_other_way);
    RUN_TEST(test_read_all_of_a_large_one);
    RUN_TEST(test_write_over);
    RUN_TEST(test_a_file_that_is_not_there);
    RUN_TEST(test_delete);
    RUN_TEST(test_names);
    RUN_TEST(test_a_read_that_breaks_off);
    RUN_TEST(test_a_write_that_fails);
#endif
#if (CELL_USE_AUDIO != 0)
    RUN_TEST(test_null_names);
    RUN_TEST(test_record);
    RUN_TEST(test_record_a_call);
    RUN_TEST(test_play);
    RUN_TEST(test_sound_that_fails);
#endif
}

#endif /* CELL_USE_FILE or CELL_USE_AUDIO */
