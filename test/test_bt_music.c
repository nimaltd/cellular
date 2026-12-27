/**
 * @file        test_bt_music.c
 * @brief       Tests of the music of a phone.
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

#if (CELL_USE_BT_MUSIC != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define PHONE           "00:1A:7D:DA:71:11"
#define BOX             "B8:86:87:43:4B:6A"

/* Who turns it on again after a restart. */
#define AUTO            (CELL_AUTO_ON != 0)

/* The others have none. */
#define HAS_MUSIC       (IS_SIM800 || IS_QUECTEL)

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

#if HAS_MUSIC
/* A phone comes, to play its music here. */
static void begin_connected(void)
{
    begin();
    fake_bt_join(fake_near("Phone", PHONE, NULL), FAKE_MUSIC);
    process(1000U);
    TEST_ASSERT_TRUE(cell.data.bt_music);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.bt_music_address);
    TEST_ASSERT_EQUAL_STRING("MUSIC_CONNECTED ", events);
    events[0] = '\0';
    fake_forget();
}
#endif

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_null_arguments(void)
{
    ASSERT_STOPS(cell_bt_music_connect(NULL, NULL));
}

static void test_nobody_is_there(void)
{
    begin();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_music_disconnect());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_music_control(CELL_BT_MUSIC_PLAY));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

#if !IS_SIM800
static void test_a_module_that_cannot_connect(void)
{
    begin();
    (void)fake_near("Phone", PHONE, NULL);
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_bt_music_connect(PHONE, NULL));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}
#else
static void test_connect(void)
{
    begin();
    (void)fake_near("Phone", PHONE, NULL);
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_music_connect("", NULL));
    ASSERT_SOON(cell_bt_music_connect(PHONE, NULL));
    ASSERT_HEARD(1U, "AT+BTCONNECT=1,1");
    TEST_ASSERT_TRUE(cell.data.bt_music);

    /* It can be controlled at once. */
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_PLAY));
    process(100U);
    TEST_ASSERT_TRUE(cell.data.bt_playing);
    TEST_ASSERT_EQUAL_STRING("MUSIC_CONNECTED ", events);
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_music_connect(PHONE, NULL));
    ASSERT_ERR(CELL_ERR_BUSY, cell_bt_forget());

    /* The number of the sound closes the buttons too. */
    ASSERT_OK(cell_bt_music_disconnect());
    ASSERT_HEARD(1U, "AT+BTDISCONN=4");
    TEST_ASSERT_TRUE(!cell.data.bt_music && !cell.data.bt_playing);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("MUSIC_CONNECTED MUSIC_CLOSED ", events);
}

static void test_a_phone_without_buttons(void)
{
    begin();
    (void)fake_near("Phone", PHONE, NULL);
    fake.bt_no_buttons = true;

    /* It waits for them, and takes the sound alone then. */
    ASSERT_OK(cell_bt_music_connect(PHONE, NULL));
    TEST_ASSERT_TRUE(cell.data.bt_music);
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_music_control(CELL_BT_MUSIC_PLAY));
}

static void test_connect_that_fails(void)
{
    begin();
    fake.near[fake_near("Phone", PHONE, NULL)].closed = true;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_bt_music_connect(PHONE, NULL));
    TEST_ASSERT_FALSE(cell.data.bt_music);
}

static void test_the_buttons_go(void)
{
    begin_connected();
    fake_bt_leave(FAKE_BUTTONS);
    process(100U);
    TEST_ASSERT_TRUE(cell.data.bt_music);
}

static void test_the_sound_of_a_call(void)
{
    begin_connected();
    fake_bt_play(true);
    process(50U);
    TEST_ASSERT_TRUE(cell.data.bt_playing);

    /* A 1 is for a call. */
    fake_say(LINE("+BTACI: 1"));
    process(50U);
    TEST_ASSERT_FALSE(cell.data.bt_playing);
}
#endif

#if HAS_MUSIC
static void test_control(void)
{
    begin_connected();
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_PLAY));
    process(100U);
    TEST_ASSERT_TRUE(cell.data.bt_playing);
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_NEXT));
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_BACK));
    ASSERT_ERR(IS_SIM800 ? CELL_ERR_NONE : CELL_ERR_UNSUPPORTED, cell_bt_music_control(CELL_BT_MUSIC_PAUSE));
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_STOP));
    process(100U);
    TEST_ASSERT_FALSE(cell.data.bt_playing);
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_LOUDER));
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_QUIETER));

    /* Each has its own numbers. */
    TEST_ASSERT_EQUAL_STRING(IS_SIM800 ? "1342056" : "1320", fake.bt_does);
    ASSERT_ERR(CELL_ERR_INVALID, cell_bt_music_control((cell_bt_music_t)7));
    TEST_ASSERT_EQUAL_STRING(IS_SIM800 ? "1342056" : "1320", fake.bt_does);
}

#if IS_QUECTEL
static void test_volume(void)
{
    begin_connected();
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_LOUDER));
    TEST_ASSERT_EQUAL_UINT32(72U, fake.bt_loud);
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_QUIETER));
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_QUIETER));
    TEST_ASSERT_EQUAL_UINT32(56U, fake.bt_loud);

    fake.bt_loud = 125U;
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_LOUDER));
    TEST_ASSERT_EQUAL_UINT32(127U, fake.bt_loud);
    fake.bt_loud = 5U;
    ASSERT_OK(cell_bt_music_control(CELL_BT_MUSIC_QUIETER));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.bt_loud);
}
#endif

static void test_it_plays_and_goes(void)
{
    begin_connected();
    fake_bt_play(true);
    process(50U);
    TEST_ASSERT_TRUE(cell.data.bt_playing);
    fake_bt_play(false);
    process(50U);
    TEST_ASSERT_FALSE(cell.data.bt_playing);

    /* It goes in the middle of a song. */
    fake_bt_play(true);
    process(50U);
    fake_bt_leave(FAKE_MUSIC);
    process(50U);
    TEST_ASSERT_TRUE(!cell.data.bt_music && !cell.data.bt_playing);
    TEST_ASSERT_EQUAL_STRING("MUSIC_CLOSED ", events);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_bt_music_control(CELL_BT_MUSIC_PLAY));

    /* And comes back. */
    fake_bt_join(0U, FAKE_MUSIC);
    process(1000U);
    ASSERT_OK(cell_bt_music_disconnect());
    ASSERT_HEARD(1U, IS_SIM800 ? "AT+BTDISCONN=4" : "AT+QBTA2DPDISCONN=\"001a7dda7111\"");
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.bt_with[FAKE_MUSIC]);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("MUSIC_CLOSED MUSIC_CONNECTED MUSIC_CLOSED ", events);
}

#if (CELL_USE_BT_PHONE != 0)
/* As a car has it: one phone for calls and music, and something else at the serial port. */
static void test_all_at_once(void)
{
    char     text[8];
    uint16_t len;

    begin_connected();
    fake_bt_join(0U, FAKE_PHONE);
    process(1000U);
    (void)fake_near("Box", BOX, NULL);
    ASSERT_OK(cell_bt_connect(BOX, NULL));
    TEST_ASSERT_TRUE(cell.data.bt_music && cell.data.bt_phone && cell.data.bt);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.bt_phone_address);
    TEST_ASSERT_EQUAL_STRING(BOX, cell.data.bt_address);

    /* A call in the middle of a song, and bytes in the middle of the call. */
    fake_bt_play(true);
    process(100U);
    TEST_ASSERT_TRUE(cell.data.bt_playing);
    fake_bt_call(4U, "+10000000000");
    process(1500U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_INCOMING, cell.data.bt_call);
    ASSERT_OK(cell_bt_phone_answer());
    process(1500U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_ACTIVE, cell.data.bt_call);
    fake_bt_send("Hello", 5U);
    process(100U);
    ASSERT_OK(cell_bt_receive(text, sizeof(text), &len, 1000U));
    TEST_ASSERT_EQUAL_UINT16(5U, len);
    ASSERT_OK(cell_bt_send("Yes", 3U));
    ASSERT_OK(cell_bt_phone_end());
    process(1500U);
    TEST_ASSERT_EQUAL_INT(CELL_CALL_NONE, cell.data.bt_call);

    /* Each goes alone. */
    ASSERT_OK(cell_bt_music_disconnect());
    TEST_ASSERT_TRUE(!cell.data.bt_music && cell.data.bt_phone && cell.data.bt);
    ASSERT_OK(cell_bt_phone_disconnect());
    TEST_ASSERT_TRUE(!cell.data.bt_phone && cell.data.bt);
    ASSERT_OK(cell_bt_disconnect());
}
#endif

static void test_the_module_restarts(void)
{
    begin_connected();
    fake_bt_play(true);
    process(50U);
    fake_cut();
    process(100U);
    fake_boot();
    process(30000U);
    TEST_ASSERT_TRUE(!cell.data.bt_music && !cell.data.bt_playing);
    TEST_ASSERT_EQUAL_INT(AUTO, fake.bt_on);
}
#endif

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_bt_music(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_nobody_is_there);
#if !IS_SIM800
    RUN_TEST(test_a_module_that_cannot_connect);
#else
    RUN_TEST(test_connect);
    RUN_TEST(test_a_phone_without_buttons);
    RUN_TEST(test_connect_that_fails);
    RUN_TEST(test_the_buttons_go);
    RUN_TEST(test_the_sound_of_a_call);
#endif
#if HAS_MUSIC
    RUN_TEST(test_control);
#if IS_QUECTEL
    RUN_TEST(test_volume);
#endif
    RUN_TEST(test_it_plays_and_goes);
#if (CELL_USE_BT_PHONE != 0)
    RUN_TEST(test_all_at_once);
#endif
    RUN_TEST(test_the_module_restarts);
#endif
}

#endif /* CELL_USE_BT_MUSIC */
