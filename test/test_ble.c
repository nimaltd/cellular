/**
 * @file        test_ble.c
 * @brief       Tests of BLE.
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

#if (CELL_USE_BLE != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define PHONE           "00:1A:7D:DA:71:11"
#define BOX             "B8:86:87:43:4B:6A"
#define CAR             "C4:0B:CB:3E:68:62"

/* What is offered, by the names the module has for it. */
#define LEVEL           "2A19"
#define RX              "6E400002B5A3F393E0A9E50E24DCCA9E"
#define TX              "6E400003B5A3F393E0A9E50E24DCCA9E"

/* Who turns it on again after a restart. */
#define AUTO            (CELL_AUTO_ON != 0)

/* SIM7600 only offers something. */
#define IS_CLIENT       (IS_A7670 || IS_QUECTEL)

/* What a value read by a phone has: Quectel gives all of its room. */
#define SEEN(len)       (IS_QUECTEL ? CELL_BLE_VALUE : (len))

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

static const cell_ble_row_t services[] =
{
    {"180f", CELL_BLE_SERVICE},
    {"2A19", CELL_BLE_READ | CELL_BLE_NOTIFY},
    {"6E400001-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_SERVICE},
    {"6E400002-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_WRITE | CELL_BLE_WRITE_FAST},
    {"6e400003-b5a3-f393-e0a9-e50e24dcca9e", CELL_BLE_READ | CELL_BLE_WRITE | CELL_BLE_INDICATE},
    {NULL, 0U},
};

/* What cell_ble_cb() was told, "uuid=text;" for each, with a ! for a loss. */
static char told[2000];
static void (*in_message)(const cell_ble_message_t *message);

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

void cell_ble_cb(const cell_ble_message_t *message)
{
    size_t used = strlen(told);

    /* It ends as a text does. */
    TEST_ASSERT_EQUAL_UINT8(0U, message->data[message->len]);
    (void)snprintf(&told[used], sizeof(told) - used, "%.8s=%s%s;", message->uuid, (const char *)message->data,
                   message->lost ? "!" : "");

    if (in_message != NULL)
    {
        in_message(message);
    }
}

#if !IS_SIM800
static void begin(const cell_ble_row_t *rows)
{
    told[0]    = '\0';
    in_message = NULL;
    start();
    ASSERT_OK(cell_ble_on("My device", rows));
    fake_forget();
}

static void assert_told_so(const char *text)
{
    process(500U);
    TEST_ASSERT_EQUAL_STRING(text, told);
    told[0] = '\0';
}

/* What the other end has read, or was told. Behind the text there are only zeros. */
static void assert_got(const char *text, uint32_t len)
{
    TEST_ASSERT_EQUAL_UINT32(len, fake.ble_got_len);
    TEST_ASSERT_EQUAL_MEMORY(text, fake.ble_got, strlen(text));

    for (uint32_t i = (uint32_t)strlen(text); i < len; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(0U, fake.ble_got[i]);
    }
}

/* A phone comes to us. */
static void come(void)
{
    fake_ble_connect(fake_near("Phone", PHONE, NULL));
    process(200U);
    TEST_ASSERT_TRUE(cell.data.ble);
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.ble_address);
    TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED ", events);
    events[0] = '\0';
    fake_forget();
}

static void begin_connected(void)
{
    begin(services);
    come();
}

/* It reads one of ours. */
static void assert_reads(const char *uuid, const char *text)
{
    uint32_t reads = fake.ble_reads;

    fake_ble_read(uuid);
    process(500U);
    TEST_ASSERT_EQUAL_UINT32(reads + 1U, fake.ble_reads);
    assert_got(text, (uint32_t)SEEN(strlen(text)));
}
#endif

/*
 * ****************************************************************************************************
 * Tests: on and off
 * ****************************************************************************************************
*/

static void test_null_arguments(void)
{
    cell_bt_device_t list[1];
    uint8_t          count;
    uint8_t          data[1];
    uint16_t         len;

    ASSERT_STOPS(cell_ble_on(NULL, NULL));
    ASSERT_STOPS(cell_ble_scan(NULL, 1U, &count));
    ASSERT_STOPS(cell_ble_scan(list, 1U, NULL));
    ASSERT_STOPS(cell_ble_connect(NULL, services));
    ASSERT_STOPS(cell_ble_connect(PHONE, NULL));
    ASSERT_STOPS(cell_ble_write(NULL, data, 1U));
    ASSERT_STOPS(cell_ble_write(LEVEL, NULL, 1U));
    ASSERT_STOPS(cell_ble_read(NULL, data, 1U, &len));
    ASSERT_STOPS(cell_ble_read(LEVEL, NULL, 1U, &len));
    ASSERT_STOPS(cell_ble_read(LEVEL, data, 1U, NULL));
}

static void test_no_ble(void)
{
    start();
    fake.bt_none  = true;
    fake.ble_none = true;
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_ble_on("My device", services));
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_ble_on("My device", NULL));

    /* Nobody tries again. */
    fake_forget();
    process(60000U);
    ASSERT_HEARD(0U, "AT+BT*");
    ASSERT_HEARD(0U, "AT+BLE*");
    ASSERT_HEARD(0U, "AT+QBT*");
    ASSERT_ERR(CELL_ERR_OFF, cell_ble_write(LEVEL, "a", 1U));
    ASSERT_OK(cell_ble_off());
}

static void test_on_refuses(void)
{
    static const char *const names[] = {"", "0123456789012345678", "a\"b", "a\nb", NULL};
    static const cell_ble_row_t tables[][5] =
    {
        {{NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {NULL, 0U}},
        {{"2A19", CELL_BLE_READ}, {NULL, 0U}},
        {{"2A19", CELL_BLE_READ}, {"180F", CELL_BLE_SERVICE}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A19", 0U}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A19", CELL_BLE_READ | CELL_BLE_SERVICE}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A19", CELL_BLE_READ | 0x40U}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A1", CELL_BLE_READ}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A19 is it", CELL_BLE_READ}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A1G", CELL_BLE_READ}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A190", CELL_BLE_READ}, {NULL, 0U}},
        {{"180F0000", CELL_BLE_SERVICE}, {"2A19", CELL_BLE_READ}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"6E400002B5A3F393E0A9E50E24DCCA9E0", CELL_BLE_READ}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A19", CELL_BLE_READ}, {"2a19", CELL_BLE_WRITE}, {NULL, 0U}},
        {{"180F", CELL_BLE_SERVICE}, {"2A19", CELL_BLE_READ}, {"00002A19-0000-1000-8000-00805F9B34FB", CELL_BLE_WRITE},
         {NULL, 0U}},
    };
    cell_ble_row_t many[CELL_BLE_COUNT + 3U] = {{"180F", CELL_BLE_SERVICE}};
    char           uuids[CELL_BLE_COUNT + 1U][5];

    ASSERT_ERR(CELL_ERR_OFF, cell_ble_on("My device", services));
    start();

    for (uint32_t i = 0U; names[i] != NULL; i++)
    {
        ASSERT_ERR(CELL_ERR_INVALID, cell_ble_on(names[i], services));
    }

    for (uint32_t i = 0U; i < 15U; i++)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE(CELL_ERR_INVALID, cell_ble_on("My device", tables[i]), tables[i][1].uuid);
    }

    /* One more than there is room for. */
    for (uint32_t i = 0U; i <= CELL_BLE_COUNT; i++)
    {
        (void)snprintf(uuids[i], sizeof(uuids[i]), "%04X", (unsigned)(0x2A00U + i) & 0xFFFFU);
        many[i + 1U].uuid = uuids[i];
        many[i + 1U].what = CELL_BLE_READ;
    }

    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_on("My device", many));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());

#if !IS_SIM800
    /* And as many as there is room for. */
    many[CELL_BLE_COUNT + 1U].uuid = NULL;
    ASSERT_OK(cell_ble_on("My device", many));
    TEST_ASSERT_EQUAL_UINT32(CELL_BLE_COUNT, fake.ble_ours_count);

    /* A wrong one changes nothing of what is on. */
    fake_forget();
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_on("Another", tables[1]));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    TEST_ASSERT_TRUE(fake.ble_visible);
    ASSERT_OK(cell_ble_write("2A00", "a", 1U));
#endif
}

#if !IS_SIM800
static void test_on(void)
{
    static const char *const a7670[] =
    {
        "AT+BLEHOST=\"My device\"", "AT+BLESREG", "AT+BLESSAD=0,\"180F\",30,1,4", "AT+BLESSCAD=3,\"2A19\",4,18,1",
        "AT+BLESSDAD=0,\"2902\",4,3", "AT+BLESSAD=0,\"6E400001B5A3F393E0A9E50E24DCCA9E\",30,1,4",
        "AT+BLESSCAD=4,\"6E400002B5A3F393E0A9E50E24DCCA9E\",4,12,2",
        "AT+BLESSCAD=4,\"6E400003B5A3F393E0A9E50E24DCCA9E\",4,42,3", "AT+BLESSDAD=2,\"2902\",4,3",
        "AT+BLEADV=0,1,1,1,0", "AT+BLESSSTART=0,0", "AT+BLESLSTART=0", NULL,
    };
    static const char *const sim7600[] =
    {
        "AT+BTHOST=\"My device\"", "AT+BTGATTREG=1", "AT+BTGATTCREDB", "AT+BTGATTCRESRV=180F",
        "AT+BTGATTCRECHAR=2A19,18,17", "AT+BTGATTCRESRV=6E400001B5A3F393E0A9E50E24DCCA9E",
        "AT+BTGATTCRECHAR=6E400002B5A3F393E0A9E50E24DCCA9E,12,17",
        "AT+BTGATTCRECHAR=6E400003B5A3F393E0A9E50E24DCCA9E,42,17", "AT+BTGATTSRVADD", "AT+BTGATTACT=1", NULL,
    };
    static const char *const quectel[] =
    {
        "AT+QBTPWR=1", "AT+QBTNAME=0,\"My device\"", "AT+QBTADVDATA=7,\"02010603030F18\"",
        "AT+QBTADVRSPDATA=11,\"0A094D7920646576696365\"", "AT+QBTGATSS=0,1,6159,1", "AT+QBTGATSC=0,0,18,1,10777",
        "AT+QBTGATSCD=0,0,3,1,10498,2,\"0000\"", "AT+QBTGATSS=1,0,\"9ECADC240EE5A9E093F3A3B50100406E\",1",
        "AT+QBTGATSC=1,0,12,0,\"9ECADC240EE5A9E093F3A3B50200406E\"",
        "AT+QBTGATSC=1,1,42,0,\"9ECADC240EE5A9E093F3A3B50300406E\"", "AT+QBTGATSCD=1,1,3,1,10498,2,\"0000\"",
        "AT+QBTGATSSC=1,1", "AT+QBTADV=1", NULL,
    };

    start();
    ASSERT_OK(cell_ble_on("My device", services));
    assert_told(IS_A7670 ? a7670 : IS_QUECTEL ? quectel : sim7600);
    TEST_ASSERT_TRUE(fake.ble_on);
    TEST_ASSERT_TRUE(fake.ble_visible);
    TEST_ASSERT_EQUAL_STRING("My device", fake.ble_name);
    ASSERT_HEARD(0U, "AT+BTSPPSRV*");
    ASSERT_HEARD(0U, "AT+QBTSCANMODE*");

    TEST_ASSERT_EQUAL_UINT32(2U, fake.ble_service_count);
    TEST_ASSERT_EQUAL_STRING("180F", fake.ble_services[0]);
    TEST_ASSERT_EQUAL_STRING("6E400001B5A3F393E0A9E50E24DCCA9E", fake.ble_services[1]);
    TEST_ASSERT_EQUAL_UINT32(3U, fake.ble_ours_count);
    TEST_ASSERT_EQUAL_STRING(LEVEL, fake.ble_ours[0].uuid);
    TEST_ASSERT_EQUAL_STRING(RX, fake.ble_ours[1].uuid);
    TEST_ASSERT_EQUAL_STRING(TX, fake.ble_ours[2].uuid);
    TEST_ASSERT_EQUAL_UINT32(0x12U, fake.ble_ours[0].what);
    TEST_ASSERT_EQUAL_UINT32(0x0CU, fake.ble_ours[1].what);
    TEST_ASSERT_EQUAL_UINT32(0x2AU, fake.ble_ours[2].what);

    if (IS_CLIENT)
    {
        TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_ours[0].may);
        TEST_ASSERT_EQUAL_UINT32(2U, fake.ble_ours[1].may);
        TEST_ASSERT_EQUAL_UINT32(3U, fake.ble_ours[2].may);
    }

    /* Again, with another name. It goes off for that, and is the end of a connection. */
    come();
    ASSERT_OK(cell_ble_on("012345678901234567", services));
    ASSERT_HEARD(1U, IS_QUECTEL ? "AT+QBTPWR=0" : IS_A7670 ? "AT+BLEPOWER=0" : "AT+BTPOWER=0");
    TEST_ASSERT_EQUAL_STRING("012345678901234567", fake.ble_name);
    TEST_ASSERT_FALSE(cell.data.ble);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("BLE_CLOSED ", events);
    TEST_ASSERT_TRUE(fake.ble_visible);
}

#if IS_QUECTEL
static void test_a_long_service_comes_first(void)
{
    begin(&services[2]);
    TEST_ASSERT_EQUAL_STRING("02010611079ECADC240EE5A9E093F3A3B50100406E", fake.ble_shows);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_service_count);
}
#endif

/* Whatever it refuses, BLE is off then, and is not tried again. */
static void test_a_step_that_fails(void)
{
    static const char *const a7670[] =
    {
        "AT+BLEPOWER=1", "AT+BLESREG", "AT+BLESSAD=*", "AT+BLESSCAD=*", "AT+BLESSDAD=*",
        "AT+BLEADV=*", "AT+BLESSSTART*", "AT+BLESSCAD?", "AT+BLESLSTART*", NULL,
    };
    static const char *const sim7600[] =
    {
        "AT+BTGATTREG=1", "AT+BTGATTCREDB", "AT+BTGATTCRESRV*", "AT+BTGATTCRECHAR=*", "AT+BTGATTCRECHARDES",
        "AT+BTGATTSRVADD", "AT+BTGATTACT*", NULL,
    };
    static const char *const quectel[] =
    {
        "AT+QBTPWR=1", "AT+QBTNAME*", "AT+QBTGATADV=*", "AT+QBTADVDATA*", "AT+QBTADVRSPDATA*", "AT+QBTGATSS=*",
        "AT+QBTGATSC=*", "AT+QBTGATSCV*", "AT+QBTGATSCD*", "AT+QBTGATSSC*", "AT+QBTADV=1", NULL,
    };
    const char *const *steps = IS_A7670 ? a7670 : IS_QUECTEL ? quectel : sim7600;
    const char        *last;

    start();

    for (; *steps != NULL; steps++)
    {
        fake_forget();
        fake_rule(*steps, LINE("ERROR"));
        ASSERT_ERR(CELL_ERR_ERROR, cell_ble_on("My device", services));

        /* That was the end of it. */
        last = &fake_heard()[strlen(fake_heard()) - 1U];

        while ((last > fake_heard()) && (last[-1] != '\n'))
        {
            last--;
        }

        TEST_ASSERT_EQUAL_INT_MESSAGE(0, strncmp(last, *steps, strcspn(*steps, "*")), last);
        ASSERT_ERR(CELL_ERR_OFF, cell_ble_write(LEVEL, "a", 1U));
        fake_forget();
        process(30000U);
        ASSERT_HEARD(0U, "AT+B*");
        ASSERT_HEARD(0U, "AT+QBT*");
    }

    ASSERT_OK(cell_ble_on("My device", services));
}

#if IS_A7670
static void test_a_name_that_it_does_not_take_yet(void)
{
    /* It is on, and yet not ready for everything. */
    start();
    fake_rules("AT+BLEHOST*", LINE("ERROR"), 3U);
    ASSERT_OK(cell_ble_on("My device", services));
    ASSERT_HEARD(4U, "AT+BLEHOST*");

    /* It never is. */
    fake_rules("AT+BLEHOST*", LINE("ERROR"), 100U);
    ASSERT_ERR(CELL_ERR_ERROR, cell_ble_on("My device", services));
}

static void test_an_address_of_its_own(void)
{
    start();
    ASSERT_OK(cell_ble_on("My device", services));
    ASSERT_HEARD(0U, "AT+BLEADDR=*");
    ASSERT_OK(cell_ble_off());

    /* One that left the factory without. */
    fake.ble_address = NULL;
    ASSERT_OK(cell_ble_on("My device", services));
    TEST_ASSERT_EQUAL_STRING("C0:45:67:89:01:23", fake.ble_address);
}

static void test_many_characteristics(void)
{
    /* Each takes up to three rows of what the service has room for. */
    cell_ble_row_t many[CELL_BLE_COUNT + 2U] = {{"180F", CELL_BLE_SERVICE}};
    char           uuids[CELL_BLE_COUNT][5];
    char           command[60];
    unsigned       room = ((CELL_BLE_COUNT * 3U) + 1U);

    for (uint32_t i = 0U; i < CELL_BLE_COUNT; i++)
    {
        (void)snprintf(uuids[i], sizeof(uuids[i]), "%04X", (unsigned)(0x2A00U + i) & 0xFFFFU);
        many[i + 1U].uuid = uuids[i];
        many[i + 1U].what = CELL_BLE_NOTIFY;
    }

    start();
    ASSERT_OK(cell_ble_on("My device", many));
    (void)snprintf(command, sizeof(command), "AT+BLESSAD=0,\"180F\",%u,1,4", (room > 30U) ? room : 30U);
    ASSERT_HEARD(1U, command);
}
#endif

#if IS_SIM7600 && !IS_A7670
static void test_a_step_that_says_no(void)
{
    /* The OK is not all it says. */
    start();
    fake_rule("AT+BTGATTCREDB", LINE("+BTGATTCREDB: 0") LINE("OK"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_ble_on("My device", services));
    ASSERT_HEARD(0U, "AT+BTGATTCRESRV*");
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_ble_on("My device", NULL));
}
#endif

static void test_on_once_more(void)
{
    uint8_t  data[CELL_BLE_VALUE];
    uint16_t len;

    begin_connected();
    (void)cell_ble_write(LEVEL, "99", 2U);
    fake_ble_write(RX, "old", 3U, true);
    fake_spend(50U);
    ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 1000U));

    /* The table begins anew, and nothing is left of what was there. */
    ASSERT_OK(cell_ble_on("My device", services));
    ASSERT_OK(cell_ble_read(LEVEL, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    assert_told_so("");
}

static void test_off(void)
{
    uint8_t  data[4];
    uint16_t len = 7U;

    /* Nothing to do. */
    ASSERT_OK(cell_ble_off());
    begin_connected();
    ASSERT_OK(cell_ble_off());
    TEST_ASSERT_FALSE(fake.ble_on);
    process(10U);
    TEST_ASSERT_EQUAL_STRING("BLE_CLOSED ", events);

    ASSERT_ERR(CELL_ERR_OFF, cell_ble_disconnect());
    ASSERT_ERR(CELL_ERR_OFF, cell_ble_write(LEVEL, "a", 1U));
    ASSERT_ERR(CELL_ERR_OFF, cell_ble_read(LEVEL, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);

    /* It stays so. */
    fake_forget();
    process(60000U);
    ASSERT_HEARD(0U, "AT+B*");
    ASSERT_HEARD(0U, "AT+QBT*");
}

static void test_the_module_restarts(void)
{
    begin_connected();
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_write(LEVEL, "87", 2U));
    fake_cut();
    fake_boot();
    process(60000U);
    TEST_ASSERT_FALSE(cell.data.ble);
    TEST_ASSERT_EQUAL_INT(AUTO, fake.ble_visible);

    if (AUTO)
    {
        /* With the value it had. */
        TEST_ASSERT_EQUAL_STRING("BLE_CLOSED UNREGISTERED OFF ON REGISTERED ", events);
        TEST_ASSERT_EQUAL_STRING("My device", fake.ble_name);
        events[0]       = '\0';
        fake.near_count = 0U;
        come();
        assert_reads(LEVEL, "87");
    }
    else
    {
        TEST_ASSERT_EQUAL_STRING("BLE_CLOSED UNREGISTERED OFF ", events);
        ASSERT_OK(cell_on(NULL));
        ASSERT_ERR(CELL_ERR_OFF, cell_ble_write(LEVEL, "a", 1U));
        ASSERT_OK(cell_ble_on("My device", services));
    }
}

static void test_it_does_not_come_back_at_once(void)
{
    begin(services);
    fake_cut();
    fake_boot();

    /* It is asked for twice, half a minute apart, and then it goes. */
    fake.bt_none  = true;
    fake.ble_none = true;
    process(40000U);
    ASSERT_HEARD(AUTO ? 2U : 0U, IS_QUECTEL ? "AT+QBTPWR?" : IS_A7670 ? "AT+BLEPOWER?" : "AT+BTPOWER?");
    fake.bt_none  = false;
    fake.ble_none = false;
    process(30000U);
    TEST_ASSERT_EQUAL_INT(AUTO, fake.ble_on);
}

static void test_off_with_the_module(void)
{
    begin_connected();
    fake_ble_write(RX, "Hello", 5U, false);
    fake_spend(100U);
    ASSERT_OK(cell_off());
    process(60000U);
    TEST_ASSERT_FALSE(cell.data.ble);
    TEST_ASSERT_FALSE(fake.on);
#if (CELL_POWER == CELL_POWER_SELF)
    fake_boot();
#endif

    /* Nobody turns it on with the module. */
    ASSERT_OK(cell_on(NULL));
    process(60000U);
    TEST_ASSERT_FALSE(fake.ble_on);
}

/*
 * ****************************************************************************************************
 * Tests: what we offer
 * ****************************************************************************************************
*/

static void test_a_phone_connects(void)
{
    begin_connected();
    fake_ble_close();
    process(200U);
    TEST_ASSERT_FALSE(cell.data.ble);
    TEST_ASSERT_EQUAL_STRING("BLE_CLOSED ", events);

    /* The next one can come. */
    TEST_ASSERT_TRUE(fake.ble_visible);
    events[0] = '\0';
    fake_ble_connect(fake_near("Box", BOX, NULL));
    process(200U);
    TEST_ASSERT_EQUAL_STRING(BOX, cell.data.ble_address);
    TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED ", events);
}

static void test_a_phone_reads(void)
{
    uint8_t  data[CELL_BLE_VALUE];
    uint16_t len;

    begin(services);

    /* It has none yet. */
    ASSERT_OK(cell_ble_read(LEVEL, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);

    /* One from before it connects, in any way to write the UUID. */
    ASSERT_OK(cell_ble_write("00002a19-0000-1000-8000-00805f9b34fb", "100", 3U));
    ASSERT_OK(cell_ble_read(LEVEL, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(3U, len);
    TEST_ASSERT_EQUAL_MEMORY("100", data, 3U);
    come();
    assert_reads(LEVEL, "100");

    /* A shorter one, of which nothing may be left from before. */
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_write(LEVEL, "99", 2U));
    assert_reads(LEVEL, "99");
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_write(TX, "A longer value", 14U));
    assert_reads(TX, "A longer value");
    assert_reads(LEVEL, "99");

    /* Less room than there is of it. */
    ASSERT_ERR(CELL_ERR_SIZE, cell_ble_read(TX, data, 8U, &len));
    TEST_ASSERT_EQUAL_UINT16(8U, len);
    TEST_ASSERT_EQUAL_MEMORY("A longer", data, 8U);
}

static void test_the_longest_value(void)
{
    uint8_t  data[CELL_BLE_VALUE + 1U];
    uint8_t  back[CELL_BLE_VALUE];
    uint16_t len;

    begin_connected();

    for (uint32_t i = 0U; i < sizeof(data); i++)
    {
        data[i] = (uint8_t)('A' + (i % 26U));
    }

    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write(TX, data, CELL_BLE_VALUE + 1U));
#if IS_SIM7600 && !IS_A7670
    /* It takes no more than this. */
    ASSERT_ERR((CELL_BLE_VALUE > 20U) ? CELL_ERR_INVALID : CELL_ERR_REFUSED, cell_ble_write(TX, data, CELL_BLE_VALUE));
    fake_ble_listen(TX, 2U);
    process(100U);
    ASSERT_OK(cell_ble_write(TX, data, 20U));
    TEST_ASSERT_EQUAL_UINT32(20U, fake.ble_got_len);
    fake_ble_read(TX);
    process(500U);
    TEST_ASSERT_EQUAL_UINT32(20U, fake.ble_got_len);
    TEST_ASSERT_EQUAL_MEMORY(data, fake.ble_got, 20U);
    (void)back;
    (void)len;
#else
    fake_ble_listen(TX, 2U);
    process(100U);
    ASSERT_OK(cell_ble_write(TX, data, CELL_BLE_VALUE));
    TEST_ASSERT_EQUAL_UINT32(CELL_BLE_VALUE, fake.ble_got_len);
    TEST_ASSERT_EQUAL_MEMORY(data, fake.ble_got, CELL_BLE_VALUE);

    /* In packets of ten, for a phone that asks for the rest. */
    fake.ble_mtu = 11U;
    fake_ble_read(TX);
    process(2000U);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_reads);
    TEST_ASSERT_EQUAL_UINT32(CELL_BLE_VALUE, fake.ble_got_len);
    TEST_ASSERT_EQUAL_MEMORY(data, fake.ble_got, CELL_BLE_VALUE);

    /* And one that comes. */
    fake_ble_write(TX, &data[1], CELL_BLE_VALUE, true);
    process(500U);
    ASSERT_OK(cell_ble_read(TX, back, sizeof(back), &len));
    TEST_ASSERT_EQUAL_UINT16(CELL_BLE_VALUE, len);
    TEST_ASSERT_EQUAL_MEMORY(&data[1], back, CELL_BLE_VALUE);
#endif
}

static void test_a_phone_is_told(void)
{
    begin(services);

    /* Nobody is there to be told. */
    ASSERT_OK(cell_ble_write(LEVEL, "1", 1U));
    come();

    /* It has not asked yet. The value is there. */
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_write(LEVEL, "2", 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.ble_tells);
    assert_reads(LEVEL, "2");

    fake_ble_listen(LEVEL, 1U);
    process(500U);
    ASSERT_OK(cell_ble_write(LEVEL, "3", 1U));
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_tells);
    assert_got("3", 1U);
    fake_ble_listen(TX, 2U);
    process(500U);
    ASSERT_OK(cell_ble_write(TX, "Hello", 5U));
    TEST_ASSERT_EQUAL_UINT32(2U, fake.ble_tells);
    assert_got("Hello", 5U);

    /* One that is not told, and one that is none. */
    ASSERT_OK(cell_ble_write(RX, "x", 1U));
    TEST_ASSERT_EQUAL_UINT32(2U, fake.ble_tells);
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write("180F", "x", 1U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write("2A20", "x", 1U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write("level", "x", 1U));

    /* None of this reaches the user. */
    TEST_ASSERT_EQUAL_STRING("", told);
}

static void test_a_phone_writes(void)
{
    uint8_t  data[8];
    uint16_t len;

    begin_connected();
    fake_ble_write(RX, "Hello", 5U, true);
    assert_told_so("6E400002=Hello;");
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_writes);
    ASSERT_OK(cell_ble_read(RX, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(5U, len);
    TEST_ASSERT_EQUAL_MEMORY("Hello", data, 5U);

    /* Without an answer, where there is such a thing. */
    fake_forget();
    fake_ble_write(RX, "Go", 2U, false);
    assert_told_so("6E400002=Go;");
    ASSERT_HEARD(0U, "AT+BLESRSP*");

    /* What it wrote it reads again. */
    fake_ble_write(TX, "Mine", 4U, true);
    assert_told_so("6e400003=Mine;");
    fake_ble_read(TX);
    process(500U);
    assert_got("Mine", 4U);
}

static void echo(const cell_ble_message_t *message)
{
    /* It is off the list already, and anything can be called. */
    in_message = NULL;
    cell_process();
    ASSERT_OK(cell_ble_write(TX, message->data, message->len));
}

static void test_a_callback_that_answers(void)
{
    begin_connected();
    fake_ble_listen(TX, 2U);
    process(500U);
    in_message = echo;
    fake_ble_write(RX, "Hello", 5U, true);
    process(500U);
    TEST_ASSERT_EQUAL_STRING("6E400002=Hello;", told);
    assert_got("Hello", 5U);
}

static void test_more_than_there_is_room_for(void)
{
    /* Each takes two bytes more than it has. */
    uint32_t fits = CELL_BLE_SIZE / 12U;
    uint8_t  back[CELL_BLE_VALUE];
    char     expected[2000] = "";
    char     text[80];
    uint16_t len;

    begin_connected();

    for (uint32_t i = 0U; i < (fits + 2U); i++)
    {
        (void)snprintf(text, sizeof(text), "%010u", (unsigned)i);

        if ((i == 0U) || IS_CLIENT)
        {
            fake_ble_write(RX, text, 10U, false);
        }
        else
        {
            /* One that does not wait for the answer. */
            (void)snprintf(text, sizeof(text), "\r\n+BTGATTWRIND: %lu,3030303030303030%02u%02u\r\n",
                           (unsigned long)fake.ble_ours[1].handle, (unsigned)(30U + (i / 10U)),
                           (unsigned)(30U + (i % 10U)));
            fake_say(text);
        }

        fake_spend(20U);

        /* Nobody calls cell_process(), but every other call reads what comes. */
        ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 1000U));

        if (i < fits)
        {
            (void)snprintf(text, sizeof(text), "6E400002=%010u%s;", (unsigned)i, (i == 0U) ? "!" : "");
            strcat(expected, text);
        }
    }

    TEST_ASSERT_EQUAL_STRING("", told);
    assert_told_so(expected);

    /* The value is the last one all the same, and the next one has room again. */
    ASSERT_OK(cell_ble_read(RX, back, sizeof(back), &len));
    TEST_ASSERT_EQUAL_UINT16(10U, len);
    (void)snprintf(text, sizeof(text), "%010u", (unsigned)(fits + 1U));
    TEST_ASSERT_EQUAL_MEMORY(text, back, 10U);
    fake_ble_write(RX, "Hello", 5U, true);
    assert_told_so("6E400002=Hello;");
}

#if IS_CLIENT
static void test_the_last_byte_of_the_room(void)
{
    /* What is left behind the ones of 12 bytes. */
    uint32_t left           = CELL_BLE_SIZE % 12U;
    char     expected[2000] = "";
    char     text[30];

    begin_connected();

    for (uint32_t i = 0U; i < (CELL_BLE_SIZE / 12U); i++)
    {
        fake_ble_write(RX, "0123456789", 10U, false);
        fake_spend(20U);
        ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 1000U));
        strcat(expected, (i == 0U) ? "6E400002=0123456789!;" : "6E400002=0123456789;");
    }

    /* One byte too many, and then one that just fits. */
    fake_ble_write(RX, "abcdefghijkl", (left > 2U) ? (left - 1U) : 1U, false);
    fake_spend(20U);
    ASSERT_OK(cell_command("AT", "OK", NULL, 0U, 1000U));

    if (left > 2U)
    {
        fake_ble_write(RX, "abcdefghijkl", left - 2U, false);
        (void)snprintf(text, sizeof(text), "6E400002=%.*s;", (int)(left - 2U), "abcdefghijkl");
        strcat(expected, text);
    }

    assert_told_so(expected);
}
#endif

static void test_wrong_calls_of_a_server(void)
{
    cell_bt_device_t list[1];
    uint8_t          count = 7U;

    begin_connected();
    fake_forget();
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_scan(list, 1U, &count));
    TEST_ASSERT_EQUAL_UINT8(0U, count);
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_connect(PHONE, services));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    TEST_ASSERT_TRUE(cell.data.ble);
}

static void test_we_close(void)
{
    begin(services);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_ble_disconnect());
    come();

    if (IS_CLIENT)
    {
        ASSERT_OK(cell_ble_disconnect());
        TEST_ASSERT_FALSE(cell.data.ble);
        process(500U);
        TEST_ASSERT_EQUAL_STRING("BLE_CLOSED ", events);
        TEST_ASSERT_TRUE(fake.ble_visible);
        ASSERT_HEARD(1U, IS_A7670 ? "AT+BLESLSTART=0" : "AT+QBTADV=1");
    }
    else
    {
        ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_ble_disconnect());
        TEST_ASSERT_TRUE(cell.data.ble);
    }
}

#if IS_SIM7600 && !IS_A7670
static void test_only_text(void)
{
    begin_connected();
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write(LEVEL, "\nab", 3U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write(LEVEL, "a\nb", 3U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write(LEVEL, "a\"b", 3U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write(LEVEL, "a\0b", 3U));

    /* None yet, and bytes that a phone gave it. */
    fake_ble_read(TX);
    process(500U);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_nos);
    fake_ble_write(TX, "\x01\x02", 2U, true);
    process(500U);
    fake_ble_read(TX);
    process(500U);
    TEST_ASSERT_EQUAL_UINT32(2U, fake.ble_nos);
    ASSERT_HEARD(2U, "AT+BTGATTREADCFM=14,0");
}
#endif

#if IS_CLIENT
static void test_bytes_of_all_kinds(void)
{
    begin_connected();
    fake_ble_listen(TX, 2U);
    process(500U);
    ASSERT_OK(cell_ble_write(TX, "\x00\x0A\xFF\"", 4U));
    TEST_ASSERT_EQUAL_UINT32(4U, fake.ble_got_len);
    TEST_ASSERT_EQUAL_MEMORY("\x00\x0A\xFF\"", fake.ble_got, 4U);
}

static void test_a_value_that_is_too_long(void)
{
    uint8_t  data[CELL_BLE_VALUE + 1U];
    uint8_t  back[CELL_BLE_VALUE];
    uint16_t len;

    begin_connected();
    memset(data, 'x', sizeof(data));
    fake_ble_write(RX, data, sizeof(data), true);
    process(500U);
    TEST_ASSERT_EQUAL_UINT32(9U + CELL_BLE_VALUE + 2U, strlen(told));
    TEST_ASSERT_EQUAL_STRING("x!;", &told[strlen(told) - 3U]);
    ASSERT_ERR(CELL_ERR_SIZE, cell_ble_read(RX, back, sizeof(back), &len));
    TEST_ASSERT_EQUAL_UINT16(CELL_BLE_VALUE, len);

    /* The next one is all there again. */
    told[0] = '\0';
    fake_ble_write(RX, "Hello", 5U, true);
    assert_told_so("6E400002=Hello;");
    ASSERT_OK(cell_ble_read(RX, back, sizeof(back), &len));

    /* And so is one of ours. */
    fake_ble_write(TX, data, sizeof(data), true);
    process(500U);
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_write(TX, "a", 1U));
    ASSERT_OK(cell_ble_read(TX, back, sizeof(back), &len));
}
#endif

#if IS_A7670
static void test_what_else_a_phone_asks_for(void)
{
    begin_connected();

    /* Whether it is to be told: the descriptor of the first one. Then a value in pieces. */
    TEST_ASSERT_EQUAL_UINT32(18U, fake.ble_ours[0].handle);
    fake_say(LINE("+BLESRREQ: ABCDEF50,6,0,\"00:1a:7d:da:71:11\",19,0,0"));
    fake_rule("AT+BLESRSP=0,\"HEX{0000}\"", LINE("+BLESRSP: 0,ABCDEF50,6,19") LINE("OK"));
    process(500U);
    ASSERT_HEARD(1U, "AT+BLESRSP=0,\"HEX{0000}\"");
    fake_say(LINE("+BLESWREQ: ABCDEF50,6,0,\"00:1a:7d:da:71:11\",17,3132,1,1,0"));
    process(500U);
    TEST_ASSERT_EQUAL_STRING("", told);
    fake_ble_write(RX, "Hello", 5U, true);
    assert_told_so("6E400002=Hello!;");

    /* One behind the end of the value. */
    fake_say(LINE("+BLESRREQ: ABCDEF50,6,0,\"00:1a:7d:da:71:11\",18,0,9"));
    fake_rule("AT+BLESRSP=0,\"\"", LINE("+BLESRSP: 0,ABCDEF50,6,17") LINE("OK"));
    process(500U);
    ASSERT_HEARD(1U, "AT+BLESRSP=0,\"\"");

    /* The end of another connection. */
    fake_say(LINE("+BLESCON: 0,ABCDEF50,b8:86:87:43:4b:6a,2"));
    process(100U);
    TEST_ASSERT_TRUE(cell.data.ble);
}
#endif

#if IS_QUECTEL
static void test_lines_of_others(void)
{
    begin_connected();

    /* Of a characteristic that we do not have, and the end of another connection. */
    fake_say(LINE("+QBTLESTATE: 3,5,\"001a7dda7111\",1,40"));
    fake_say(LINE("+QBTLEVALDATA: 3,\"001a7dda7111\",1,\"12\""));
    fake_say(LINE("+QBTGATSDCON: 2,\"b88687434b6a\""));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", told);
    TEST_ASSERT_TRUE(cell.data.ble);

    /* The first one of the table counts from 0. */
    fake_say(LINE("+QBTLEVALDATA: 0,\"001a7dda7111\",1,\"3132\""));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("2A19=12;", told);
}
#endif

#if (CELL_USE_BT != 0)
static void test_both_kinds(void)
{
    cell_bt_device_t list[1];
    uint8_t          count;
    uint8_t          data[8];
    uint16_t         len;

    begin(services);
    ASSERT_OK(cell_bt_on("Classic", NULL));
    TEST_ASSERT_TRUE(fake.bt_on && fake.bt_visible);
    TEST_ASSERT_TRUE(fake.ble_on && fake.ble_visible);
    TEST_ASSERT_EQUAL_STRING("Classic", fake.bt_name);
    TEST_ASSERT_EQUAL_UINT32(IS_QUECTEL ? (QBT + 1U) : 0U, fake.bt_can);

    /* Both at once. */
    fake_bt_connect(fake_near("Box", BOX, NULL), NULL);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("BT_CONNECTED ", events);
    events[0] = '\0';
    fake_ble_connect(fake_near("Phone", PHONE, NULL));
    process(200U);
    TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED ", events);
    events[0] = '\0';
    fake_bt_send("Classic", 7U);
    fake_ble_write(RX, "Low", 3U, true);
    assert_told_so("6E400002=Low;");
    ASSERT_OK(cell_bt_receive(data, sizeof(data), &len, 100U));
    TEST_ASSERT_EQUAL_UINT16(7U, len);

    /* The phone is not left waiting for its answer during a search. */
    fake_ble_read(LEVEL);
    ASSERT_OK(cell_bt_scan(list, 1U, &count));
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_reads);

    /* One goes off. Where they share a switch, the other one begins anew. */
    ASSERT_OK(cell_ble_off());
    process(1000U);
    TEST_ASSERT_TRUE(fake.bt_on);
    TEST_ASSERT_FALSE(fake.ble_on && fake.ble_visible);
    TEST_ASSERT_EQUAL_STRING(IS_A7670 ? "BLE_CLOSED " : "BLE_CLOSED BT_CLOSED ", events);
    TEST_ASSERT_EQUAL_INT(IS_A7670, cell.data.bt);
    ASSERT_OK(cell_ble_on("My device", services));
    process(1000U);
    TEST_ASSERT_TRUE(fake.bt_on && fake.bt_visible && fake.ble_visible);
    TEST_ASSERT_EQUAL_STRING("Classic", fake.bt_name);
    ASSERT_OK(cell_bt_off());
    process(1000U);
    TEST_ASSERT_TRUE(fake.ble_on && fake.ble_visible);
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("a", 1U));
    ASSERT_OK(cell_ble_write(LEVEL, "a", 1U));
    TEST_ASSERT_EQUAL_STRING("My device", fake.ble_name);
}

static void test_both_kinds_after_a_failure(void)
{
    /* One that does not go on takes the other one with it, where they share a switch. */
    begin(services);
    fake_rules(IS_QUECTEL ? "AT+QBTSCANMODE*" : "AT+BTSPPSRV*", LINE("ERROR"), IS_SIM7600 ? 100U : 1U);
    ASSERT_ERR(CELL_ERR_ERROR, cell_bt_on("Classic", NULL));
    fake_rules(IS_QUECTEL ? "AT+QBTSCANMODE*" : "AT+BTSPPSRV*", NULL, 0U);

    if (!AUTO && !IS_A7670)
    {
        ASSERT_ERR(CELL_ERR_OFF, cell_ble_write(LEVEL, "a", 1U));
    }

    process(30000U);
    TEST_ASSERT_EQUAL_INT(AUTO || IS_A7670, fake.ble_visible);
    ASSERT_ERR(CELL_ERR_OFF, cell_bt_send("a", 1U));
}
#endif

/*
 * ****************************************************************************************************
 * Tests: what others offer
 * ****************************************************************************************************
*/

#if IS_CLIENT
/* What we use of the other device, and what it has. */
static const cell_ble_row_t wanted[] =
{
    {"180F", CELL_BLE_SERVICE},
    {"2A19", CELL_BLE_READ | CELL_BLE_NOTIFY},
    {"6E400001-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_SERVICE},
    {"6E400002-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_WRITE_FAST},
    {"6E400003-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_READ | CELL_BLE_WRITE | CELL_BLE_INDICATE},
    {NULL, 0U},
};

static void begin_client(void)
{
    begin(NULL);
    (void)fake_ble_offer("2A00", 0U, CELL_BLE_READ | CELL_BLE_WRITE, "Box");
    (void)fake_ble_offer("2A05", 1U, CELL_BLE_INDICATE, "");
    (void)fake_ble_offer(LEVEL, 2U, CELL_BLE_READ | CELL_BLE_NOTIFY, "87");
    (void)fake_ble_offer(RX, 3U, CELL_BLE_WRITE | CELL_BLE_WRITE_FAST, "");
    (void)fake_ble_offer(TX, 3U, CELL_BLE_READ | CELL_BLE_WRITE | CELL_BLE_INDICATE, "Hi");
    (void)fake_near("Phone", PHONE, NULL);
    (void)fake_near("Box", BOX, NULL);
}

static void begin_reached(void)
{
    begin_client();
    ASSERT_OK(cell_ble_connect(BOX, wanted));
    process(10U);
    TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED ", events);
    events[0] = '\0';
    fake_forget();
}

static void test_client_on(void)
{
    static const char *const a7670[]   = {"AT+BLEPOWER=1", "AT+BLEHOST=\"My device\"", "AT+BLECREG", NULL};
    static const char *const quectel[] = {"AT+QBTPWR=2", "AT+QBTNAME=0,\"My device\"", NULL};
    uint8_t                  data[4];
    uint16_t                 len;

    start();
    ASSERT_OK(cell_ble_on("My device", NULL));
    assert_told(IS_A7670 ? a7670 : quectel);
    TEST_ASSERT_TRUE(fake.ble_client);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_ble_disconnect());

    /* It knows no characteristic before it is connected. */
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write(LEVEL, "a", 1U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_read(LEVEL, data, sizeof(data), &len));

    /* From one to the other. */
    ASSERT_OK(cell_ble_on("My device", services));
    TEST_ASSERT_FALSE(fake.ble_client);
    TEST_ASSERT_TRUE(fake.ble_visible);
}

static void test_scan(void)
{
    cell_bt_device_t list[3];
    uint8_t          count = 9U;
    uint32_t         began;

    begin_client();
    fake.near[fake_near("Away", "11:22:33:44:55:66", NULL)].away = true;
    (void)fake_near("", CAR, NULL);
    began = fake_now();
    ASSERT_OK(cell_ble_scan(list, 3U, &count));
    TEST_ASSERT_UINT32_WITHIN(500U, 10000U, fake_now() - began);
    TEST_ASSERT_FALSE(fake.ble_scans);
    TEST_ASSERT_EQUAL_UINT8(3U, count);
    TEST_ASSERT_EQUAL_STRING(PHONE, list[0].address);
    TEST_ASSERT_EQUAL_STRING("Phone", list[0].name);
    TEST_ASSERT_EQUAL_STRING(BOX, list[1].address);
    TEST_ASSERT_EQUAL_STRING("Box", list[1].name);
    TEST_ASSERT_EQUAL_STRING(CAR, list[2].address);
    TEST_ASSERT_EQUAL_STRING("", list[2].name);

    /* Less room, and nobody there. */
    ASSERT_OK(cell_ble_scan(list, 1U, &count));
    TEST_ASSERT_EQUAL_UINT8(1U, count);
    fake.near_count = 0U;
    ASSERT_OK(cell_ble_scan(list, 3U, &count));
    TEST_ASSERT_EQUAL_UINT8(0U, count);

    /* What it finds later on is not written anywhere. */
    list[0].address[0] = '\0';
    fake_say(IS_A7670 ? LINE("+BLESCANRST: 0,0,\"b8:86:87:43:4b:6a\",197,\"0201060409426F78\"")
                      : LINE("+QBTSCANDATAIND: Box,1,\"b88687434b6a\",67,0,\"0201060409426F78\""));
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", list[0].address);
}

static void test_scan_that_tells_nonsense(void)
{
    /* Lengths that go too far, one of nothing, half a byte and no data at all. */
    static const char *const parts[] = {"0F09426F78", "00000409426F78", "0409426F7", "", "04", "0409426F78FF"};
    static const char *const names[] = {"", "", "", "", "", "Box"};
    cell_bt_device_t         list[1];
    uint8_t                  count;
    char                     text[100];

    begin(NULL);

    for (uint32_t i = 0U; i < 6U; i++)
    {
        (void)snprintf(text, sizeof(text), IS_A7670 ? "OK\r\n\r\n+BLESCANRST: 0,0,\"b8:86:87:43:4b:6a\",197,\"%s\""
                                                    : "OK\r\n\r\n+QBTSCANDATAIND: ,1,\"b88687434b6a\",67,0,\"%s\"",
                       parts[i]);
        strcat(text, "\r\n");
        memmove(&text[2], text, strlen(text) + 1U);
        memcpy(text, "\r\n", 2U);
        fake_rule(IS_A7670 ? "AT+BLESCAN=0,1" : "AT+QBTGATSCAN=1", text);
        fake_rule(IS_A7670 ? "AT+BLESCAN=0,0" : "AT+QBTGATSCAN=0", LINE("OK"));
        ASSERT_OK(cell_ble_scan(list, 1U, &count));
        TEST_ASSERT_EQUAL_UINT8(1U, count);
        TEST_ASSERT_EQUAL_STRING(BOX, list[0].address);
        TEST_ASSERT_EQUAL_STRING_MESSAGE(names[i], list[0].name, parts[i]);
    }
}

static void test_connect(void)
{
    cell_bt_device_t list[3];
    uint8_t          count;

    begin_client();
    ASSERT_SOON(cell_ble_connect(BOX, wanted));
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_linked);
    TEST_ASSERT_TRUE(cell.data.ble);
    TEST_ASSERT_EQUAL_STRING(BOX, cell.data.ble_address);
    process(10U);
    TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED ", events);

    /* It has asked for what we want to be told, and for nothing else. */
    TEST_ASSERT_EQUAL_UINT32(0U, fake.ble_there[1].wants);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_there[2].wants);
    TEST_ASSERT_EQUAL_UINT32(0U, fake.ble_there[3].wants);
    TEST_ASSERT_EQUAL_UINT32(2U, fake.ble_there[4].wants);

    /* One at a time. */
    fake_forget();
    ASSERT_ERR(CELL_ERR_BUSY, cell_ble_connect(PHONE, wanted));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    ASSERT_OK(cell_ble_disconnect());
    TEST_ASSERT_FALSE(cell.data.ble);
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.ble_linked);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_ble_disconnect());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_ble_write(TX, "a", 1U));
    process(500U);
    TEST_ASSERT_EQUAL_STRING("BLE_CONNECTED BLE_CLOSED ", events);

    /* A search does not end at the device that was looked for last. */
    fake.near[0].name = "";
    fake.near[1].away = false;
    ASSERT_OK(cell_ble_connect(PHONE, wanted));
    ASSERT_OK(cell_ble_disconnect());
    ASSERT_OK(cell_ble_scan(list, 3U, &count));
    TEST_ASSERT_EQUAL_UINT8(2U, count);

    /* The other kind of address. */
    ASSERT_OK(cell_ble_connect("00:1a:7d:da:71:11", wanted));
    TEST_ASSERT_EQUAL_STRING(PHONE, cell.data.ble_address);
}

static void test_connect_refuses(void)
{
    static const cell_ble_row_t empty[] = {{NULL, 0U}};
    static const cell_ble_row_t more[]  = {{"180F", CELL_BLE_SERVICE}, {"2A20", CELL_BLE_READ}, {NULL, 0U}};
    static const cell_ble_row_t deaf[]  = {{"1800", CELL_BLE_SERVICE}, {"2A00", CELL_BLE_NOTIFY}, {NULL, 0U}};
    static const cell_ble_row_t next[]  =
    {
        {"6E400001-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_SERVICE},
        {"6E400002-B5A3-F393-E0A9-E50E24DCCA9E", CELL_BLE_NOTIFY},
        {NULL, 0U},
    };
    uint32_t                    began;

    begin_client();
    fake_forget();
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_connect("Box", wanted));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_connect(BOX, empty));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());

    /* Not there. */
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_ble_connect(CAR, wanted));
    TEST_ASSERT_UINT32_WITHIN(500U, 10000U, fake_now() - began);
    TEST_ASSERT_FALSE(fake.ble_scans);

    /* There, and it does not answer. */
    fake.near[1].shy = true;
    began            = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_ble_connect(BOX, wanted));
    TEST_ASSERT_UINT32_WITHIN(2000U, 31000U, fake_now() - began);
    fake.near[1].shy = false;

    /* It has not what we want of it, or does not tell that. */
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_connect(BOX, more));
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.ble_linked);
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_connect(BOX, deaf));
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.ble_linked);

    /* Only the one behind it tells. */
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_connect(BOX, next));
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.ble_linked);
    fake.ble_refuses = true;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_connect(BOX, wanted));
    fake.ble_refuses = false;
    TEST_ASSERT_FALSE(cell.data.ble);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", events);

    /* A command that the module does not want. */
    fake_rule(IS_A7670 ? "AT+BLESCAN=0,1" : "AT+QBTGATSCAN=1", LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_ble_connect(BOX, wanted));
    fake_rule(IS_A7670 ? "AT+BLECCON=*" : "AT+QBTGATCONN=*", LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_ble_connect(BOX, wanted));
    fake_rule(IS_A7670 ? "AT+BLECGC?" : "AT+QBTGATCHAR=*", LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_ble_connect(BOX, wanted));
    TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.ble_linked);
    ASSERT_OK(cell_ble_connect(BOX, wanted));
}

static void test_a_kind_of_its_own(void)
{
    /* As a number it has four digits too. */
    static const cell_ble_row_t own[] =
    {
        {"12A0", CELL_BLE_SERVICE}, {"12B4", CELL_BLE_READ | CELL_BLE_NOTIFY}, {NULL, 0U},
    };
    char                        data[8];
    uint16_t                    len;

    begin_client();
    (void)fake_ble_offer("12B4", 4U, CELL_BLE_READ | CELL_BLE_NOTIFY, "Own");
    ASSERT_OK(cell_ble_connect(BOX, own));
    ASSERT_OK(cell_ble_read("12B4", data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(3U, len);
    TEST_ASSERT_EQUAL_MEMORY("Own", data, 3U);

#if IS_QUECTEL
    /* It has a name in front of what we need. */
    static char line[80];

    ASSERT_OK(cell_ble_disconnect());
    fake.ble_there[5].wants = 0U;
    (void)snprintf(line, sizeof(line), LINE("OK") LINE("+QBTDESCDATA: 3,10497,90,10498,%lu,10500,92"),
                   (unsigned long)fake.ble_there[5].asked);
    fake_rule("AT+QBTGATDESC=5,*", line);
    ASSERT_OK(cell_ble_connect(BOX, own));
    TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_there[5].wants);
#endif
}

static void test_a_module_that_does_not_say_it_is_done(void)
{
    begin_client();
    fake.ble_quiet = true;

    if (IS_A7670)
    {
        /* It knows them all the same. */
        ASSERT_OK(cell_ble_connect(BOX, wanted));
        TEST_ASSERT_EQUAL_UINT32(1U, fake.ble_there[2].wants);
    }
    else
    {
        ASSERT_ERR(CELL_ERR_TIMEOUT, cell_ble_connect(BOX, wanted));
        TEST_ASSERT_EQUAL_UINT32(FAKE_NEAR, fake.ble_linked);
    }
}

#if IS_A7670
static void test_what_older_ones_list(void)
{
    uint8_t  data[8];
    uint16_t len;

    begin_client();
    fake.firmware_old = true;
    ASSERT_OK(cell_ble_connect(BOX, wanted));
    ASSERT_OK(cell_ble_read(TX, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(2U, len);
    TEST_ASSERT_EQUAL_MEMORY("Hi", data, 2U);
}
#endif

static void test_read_and_write(void)
{
    uint8_t  data[8];
    uint16_t len;

    begin_reached();
    ASSERT_OK(cell_ble_read(LEVEL, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(2U, len);
    TEST_ASSERT_EQUAL_MEMORY("87", data, 2U);
    ASSERT_ERR(CELL_ERR_SIZE, cell_ble_read(LEVEL, data, 1U, &len));
    TEST_ASSERT_EQUAL_UINT16(1U, len);

    /* With an answer of the other end, and without. */
    ASSERT_OK(cell_ble_write(TX, "\x00Hello", 6U));
    TEST_ASSERT_EQUAL_UINT32(6U, fake.ble_there[4].len);
    TEST_ASSERT_EQUAL_MEMORY("\x00Hello", fake.ble_there[4].value, 6U);
    ASSERT_OK(cell_ble_read(TX, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(6U, len);
    TEST_ASSERT_EQUAL_MEMORY("\x00Hello", data, 6U);
    ASSERT_OK(cell_ble_write(RX, "Go", 2U));
    TEST_ASSERT_EQUAL_MEMORY("Go", fake.ble_there[3].value, 2U);
    ASSERT_HEARD(1U, IS_A7670 ? "AT+BLECWC=3,0,*" : "AT+QBTWRCHARNORSP=*");

    /* What is not in our table, or not for this. */
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_read("2A00", data, sizeof(data), &len));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_write(LEVEL, "a", 1U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ble_read(RX, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);

    /* It says no. */
    fake.ble_refuses = true;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_write(TX, "a", 1U));
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ble_read(TX, data, sizeof(data), &len));
    fake.ble_refuses = false;
    ASSERT_OK(cell_ble_write(TX, "a", 1U));

    /* Nothing of this came by itself. */
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", told);
    TEST_ASSERT_EQUAL_STRING("", events);
}

static void test_the_longest_of_another(void)
{
    uint8_t  data[CELL_BLE_VALUE + 1U];
    uint8_t  back[CELL_BLE_VALUE + 1U];
    uint16_t len;

    begin_reached();

    for (uint32_t i = 0U; i < sizeof(data); i++)
    {
        data[i] = (uint8_t)(255U - i);
    }

    ASSERT_OK(cell_ble_write(TX, data, CELL_BLE_VALUE));
    ASSERT_OK(cell_ble_read(TX, back, sizeof(back), &len));
    TEST_ASSERT_EQUAL_UINT16(CELL_BLE_VALUE, len);
    TEST_ASSERT_EQUAL_MEMORY(data, back, CELL_BLE_VALUE);

    /* One more than there is room for. */
    fake.ble_there[4].len = CELL_BLE_VALUE + 1U;
    ASSERT_ERR(CELL_ERR_SIZE, cell_ble_read(TX, back, sizeof(back), &len));
    TEST_ASSERT_EQUAL_UINT16(CELL_BLE_VALUE, len);
}

static void test_it_tells(void)
{
    uint8_t  data[8];
    uint16_t len;

    begin_reached();
    fake_ble_tell(LEVEL, "86", 2U);
    fake_ble_tell(TX, "Hello", 5U);
    fake_ble_tell(LEVEL, "", 0U);
    assert_told_so("2A19=86;6E400003=Hello;2A19=;");

    /* While a call waits for the value of another one. */
    fake_ble_tell(LEVEL, "85", 2U);
    ASSERT_OK(cell_ble_read(TX, data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_MEMORY("Hi", data, 2U);
    assert_told_so("2A19=85;");
}

static void test_it_goes(void)
{
    uint8_t  data[8];
    uint16_t len;
    uint32_t began;

    begin_reached();
    fake_ble_tell(LEVEL, "86", 2U);
    fake_ble_close();
    process(200U);
    TEST_ASSERT_EQUAL_STRING("2A19=86;", told);
    TEST_ASSERT_EQUAL_STRING("BLE_CLOSED ", events);
    TEST_ASSERT_FALSE(cell.data.ble);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_ble_read(TX, data, sizeof(data), &len));

    /* In the middle of a call. */
    ASSERT_OK(cell_ble_connect(BOX, wanted));
    fake_rule(IS_A7670 ? "AT+BLECRC=*" : "AT+QBTRDCHARHAND=*",
              IS_A7670 ? LINE("OK") LINE("+BLEDISC: 0,\"b8:86:87:43:4b:6a\"")
                       : LINE("OK") LINE("+QBTGATSDCON: 5,\"b88687434b6a\""));
    began = fake_now();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_ble_read(TX, data, sizeof(data), &len));
    TEST_ASSERT_LESS_THAN_UINT32(500U, fake_now() - began);
    TEST_ASSERT_FALSE(cell.data.ble);
}

static void test_a_client_restarts(void)
{
    uint8_t  data[8];
    uint16_t len;

    begin_reached();
    fake_cut();
    fake_boot();
    process(60000U);
    TEST_ASSERT_FALSE(cell.data.ble);
    TEST_ASSERT_EQUAL_INT(AUTO, fake.ble_client);
    ASSERT_ERR(AUTO ? CELL_ERR_CLOSED : CELL_ERR_OFF, cell_ble_read(TX, data, sizeof(data), &len));

    /* It connects when it is told to. */
    if (AUTO)
    {
        ASSERT_OK(cell_ble_connect(BOX, wanted));
        ASSERT_OK(cell_ble_read(TX, data, sizeof(data), &len));
    }
}

static void test_the_module_goes_off_meanwhile(void)
{
    begin_client();
    fake_rule(IS_A7670 ? "AT+BLECCON=*" : "AT+QBTGATCONN=*", LINE("OK") LINE("NORMAL POWER DOWN") LINE("POWERED DOWN"));
    ASSERT_ERR(CELL_ERR_OFF, cell_ble_connect(BOX, wanted));
    TEST_ASSERT_FALSE(cell.data.ble);
}
#endif
#endif

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_ble(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_no_ble);
    RUN_TEST(test_on_refuses);
#if !IS_SIM800
    RUN_TEST(test_on);
#if IS_QUECTEL
    RUN_TEST(test_a_long_service_comes_first);
#endif
    RUN_TEST(test_a_step_that_fails);
#if IS_A7670
    RUN_TEST(test_a_name_that_it_does_not_take_yet);
    RUN_TEST(test_an_address_of_its_own);
    RUN_TEST(test_many_characteristics);
#endif
#if IS_SIM7600 && !IS_A7670
    RUN_TEST(test_a_step_that_says_no);
#endif
    RUN_TEST(test_on_once_more);
    RUN_TEST(test_off);
    RUN_TEST(test_the_module_restarts);
    RUN_TEST(test_it_does_not_come_back_at_once);
    RUN_TEST(test_off_with_the_module);
    RUN_TEST(test_a_phone_connects);
    RUN_TEST(test_a_phone_reads);
    RUN_TEST(test_the_longest_value);
    RUN_TEST(test_a_phone_is_told);
    RUN_TEST(test_a_phone_writes);
    RUN_TEST(test_a_callback_that_answers);
    RUN_TEST(test_more_than_there_is_room_for);
#if IS_CLIENT
    RUN_TEST(test_the_last_byte_of_the_room);
#endif
    RUN_TEST(test_wrong_calls_of_a_server);
    RUN_TEST(test_we_close);
#if IS_SIM7600 && !IS_A7670
    RUN_TEST(test_only_text);
#endif
#if IS_CLIENT
    RUN_TEST(test_bytes_of_all_kinds);
    RUN_TEST(test_a_value_that_is_too_long);
#endif
#if IS_A7670
    RUN_TEST(test_what_else_a_phone_asks_for);
#endif
#if IS_QUECTEL
    RUN_TEST(test_lines_of_others);
#endif
#if (CELL_USE_BT != 0)
    RUN_TEST(test_both_kinds);
    RUN_TEST(test_both_kinds_after_a_failure);
#endif
#if IS_CLIENT
    RUN_TEST(test_client_on);
    RUN_TEST(test_scan);
    RUN_TEST(test_scan_that_tells_nonsense);
    RUN_TEST(test_connect);
    RUN_TEST(test_connect_refuses);
    RUN_TEST(test_a_kind_of_its_own);
    RUN_TEST(test_a_module_that_does_not_say_it_is_done);
#if IS_A7670
    RUN_TEST(test_what_older_ones_list);
#endif
    RUN_TEST(test_read_and_write);
    RUN_TEST(test_the_longest_of_another);
    RUN_TEST(test_it_tells);
    RUN_TEST(test_it_goes);
    RUN_TEST(test_a_client_restarts);
    RUN_TEST(test_the_module_goes_off_meanwhile);
#endif
#endif
}

#endif /* CELL_USE_BLE */
