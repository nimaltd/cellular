/**
 * @file        test_sms.c
 * @brief       Tests of the messages.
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

#if (CELL_USE_SMS != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The messages of a phone, as every manual has them. */
#define HELLO_IN        "07917283010010F5040BC87238880900F10000993092516195800AE8329BFD4697D9EC37"
#define HELLO_OUT       "0011000B916407281553F80000AA0AE8329BFD4697D9EC37"

/* The front of one: no centre, the kind, a sender, the protocol, the alphabet and the time. */
#define FROM            "0B918919325476F8"
#define FROM_OTHER      "0B918919325476F9"
#define AT_NOON         "62217221000041"
#define PLAIN           "0004" FROM "0000" AT_NOON
#define WIDE            "0004" FROM "0008" AT_NOON
#define PART            "0044" FROM "0000" AT_NOON
#define PART_OTHER      "0044" FROM_OTHER "0000" AT_NOON
#define PART_WIDE       "0044" FROM "0008" AT_NOON

#define SALAM           "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85"
#define EURO            "\xE2\x82\xAC"
#define SMILE           "\xF0\x9F\x98\x80"

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

static cell_sms_t last;
static uint32_t   count;
static void       (*in_sms)(const cell_sms_t *sms);

void cell_sms_cb(const cell_sms_t *sms)
{
    last = *sms;
    count++;

    if (in_sms != NULL)
    {
        in_sms(sms);
    }
}

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

static void begin(void)
{
    memset(&last, 0, sizeof(last));
    count  = 0U;
    in_sms = NULL;
    start();
}

static uint32_t hex(const char *digits)
{
    unsigned value = 0U;

    (void)sscanf(digits, "%2X", &value);

    return value;
}

/* Send a text, and let what went out come back from the one it went to. */
static void there_and_back(const char *text, uint32_t messages)
{
    static char pdus[FAKE_SENT][400];
    const char  *sent;
    uint32_t    before = fake.sent_count;
    uint32_t    seen   = count;
    uint32_t    address;

    ASSERT_OK(cell_sms_send("+989123456789", text));
    TEST_ASSERT_EQUAL_UINT32(messages, fake.sent_count - before);

    for (uint32_t i = 0U; i < messages; i++)
    {
        /* 00 kind 00 length type number 00 alphabet time length text */
        sent    = fake.sent[(before + i) % FAKE_SENT];
        address = 4U + (((hex(&sent[6]) + 1U) / 2U) * 2U);
        (void)snprintf(pdus[i], sizeof(pdus[i]), "00%02X%.*s%.4s%s%s", (unsigned)((hex(&sent[2]) & 0x40U) | 0x04U),
                       (int)address, &sent[6], &sent[6U + address], AT_NOON, &sent[12U + address]);
        fake_sms(i + 1U, pdus[i]);
    }

    process(1000U);
    TEST_ASSERT_EQUAL_UINT32(seen + 1U, count);
    TEST_ASSERT_EQUAL_STRING(text, last.text);
    TEST_ASSERT_EQUAL_STRING("+989123456789", last.number);
    TEST_ASSERT_TRUE(last.complete);
}

/*
 * ****************************************************************************************************
 * To send
 * ****************************************************************************************************
*/

static void test_send(void)
{
    begin();
    ASSERT_OK(cell_sms_send("+46708251358", "hellohello"));
    ASSERT_HEARD(1U, "AT+CMGS=23");
    TEST_ASSERT_EQUAL_STRING(HELLO_OUT, fake.sent[0]);

    /* Short numbers have no plus, and may have an odd count of digits. */
    ASSERT_OK(cell_sms_send("1111", "hellohello"));
    TEST_ASSERT_EQUAL_STRING("001100048111110000AA0AE8329BFD4697D9EC37", fake.sent[1]);
    ASSERT_OK(cell_sms_send("12345", "hellohello"));
    TEST_ASSERT_EQUAL_STRING("00110005812143F50000AA0AE8329BFD4697D9EC37", fake.sent[2]);
}

static void test_send_in_ucs2(void)
{
    begin();
    ASSERT_OK(cell_sms_send("1111", SALAM));
    TEST_ASSERT_EQUAL_STRING("001100048111110008AA080633064406270645", fake.sent[0]);
    ASSERT_OK(cell_sms_send("1111", SMILE));
    TEST_ASSERT_EQUAL_STRING("001100048111110008AA04D83DDE00", fake.sent[1]);

    /* This space looks like the other one, and is not in the alphabet of GSM. */
    ASSERT_OK(cell_sms_send("1111", "\xC2\xA0"));
    TEST_ASSERT_EQUAL_STRING("001100048111110008AA0200A0", fake.sent[2]);

    /* Of three and four bytes in UTF-8, those with the smallest and the largest beginning. */
    ASSERT_OK(cell_sms_send("1111", "\xE0\xA4\x85\xF0\x90\x80\x80\xF4\x8F\xBF\xBF"));
    TEST_ASSERT_EQUAL_STRING("001100048111110008AA0A0905D800DC00DBFFDFFF", fake.sent[3]);
}

static void test_send_from_the_second_table(void)
{
    begin();
    ASSERT_OK(cell_sms_send("1111", EURO));
    TEST_ASSERT_EQUAL_STRING("001100048111110000AA029B32", fake.sent[0]);
    there_and_back("^{}\\[~]|" EURO, 1U);

    /* 18 septets of the alphabet of GSM. */
    TEST_ASSERT_EQUAL_STRING_LEN("0000AA12", &fake.sent[1][22], 8U);
}

static void test_send_what_is_not_utf8(void)
{
    begin();
    ASSERT_OK(cell_sms_send("1111", "?"));
    TEST_ASSERT_EQUAL_STRING("001100048111110000AA013F", fake.sent[0]);
    ASSERT_OK(cell_sms_send("1111", "\xE2\x82"));
    TEST_ASSERT_EQUAL_STRING(fake.sent[0], fake.sent[1]);
    ASSERT_OK(cell_sms_send("1111", "\xF7\xBF\xBF\xBF"));
    TEST_ASSERT_EQUAL_STRING(fake.sent[0], fake.sent[2]);
}

static void test_send_nothing(void)
{
    begin();
    ASSERT_OK(cell_sms_send("1111", ""));
    TEST_ASSERT_EQUAL_STRING("001100048111110000AA00", fake.sent[0]);
}

static void test_send_long_ones(void)
{
    char text[CELL_SMS_SIZE];

    begin();
    memset(text, 0, sizeof(text));

    for (uint32_t i = 0U; i < (sizeof(text) - 1U); i++)
    {
        text[i] = (char)('A' + (i % 26U));
    }

    /* 160 are one, and a part has 153. */
    text[160] = '\0';
    there_and_back(text, 1U);
    text[160] = 'x';
    text[161] = '\0';
    there_and_back(text, 2U);
    text[161] = 'y';
    text[306] = '\0';
    there_and_back(text, 2U);
    text[306] = 'z';
    text[307] = '\0';
    there_and_back(text, 3U);
}

static void test_send_long_ones_in_ucs2(void)
{
    char     text[CELL_SMS_SIZE];
    uint32_t len = 0U;

    begin();

    /* 70 are one, and a part has 67. */
    for (uint32_t i = 0U; i < 70U; i++)
    {
        len += (uint32_t)snprintf(&text[len], sizeof(text) - len, "\xD8%c", (char)(0xA7U + (i % 16U)));
    }

    there_and_back(text, 1U);
    strcat(text, "!");
    there_and_back(text, 2U);
}

static void test_send_does_not_split_a_character(void)
{
    char text[200];

    begin();

    /* The euro takes two places, and only one is left in the first part. */
    memset(text, 'a', sizeof(text));
    strcpy(&text[152], EURO "bcdefghijk");
    there_and_back(text, 2U);

    /* The same with the two halves of a smile. */
    memset(text, 'a', sizeof(text));
    strcpy(&text[66], SMILE "bcdef");
    there_and_back(text, 2U);
}

static void test_send_numbers_its_long_ones(void)
{
    char text[200];

    begin();
    memset(text, 'a', sizeof(text));
    text[170] = '\0';
    ASSERT_OK(cell_sms_send("1111", text));
    ASSERT_OK(cell_sms_send("1111", text));

    /* 0011..., with its header: 05 00 03 reference parts part */
    for (uint32_t i = 0U; i < 4U; i++)
    {
        TEST_ASSERT_EQUAL_HEX32(0x51U, hex(&fake.sent[i][2]));
        TEST_ASSERT_EQUAL_STRING_LEN("050003", &fake.sent[i][22], 6U);
        TEST_ASSERT_EQUAL_HEX32(hex(&fake.sent[0][28]) + (i / 2U), hex(&fake.sent[i][28]));
        TEST_ASSERT_EQUAL_HEX32(2U, hex(&fake.sent[i][30]));
        TEST_ASSERT_EQUAL_HEX32(1U + (i % 2U), hex(&fake.sent[i][32]));
    }
}

static void test_send_refuses(void)
{
    begin();
    ASSERT_ERR(CELL_ERR_INVALID, cell_sms_send("", "a"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_sms_send("+", "a"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_sms_send("+98 912", "a"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_sms_send("+123456789012345678901", "a"));
    ASSERT_OK(cell_sms_send("+12345678901234567890", "a"));
    ASSERT_OK(cell_sms_send("1", "a"));

    fake_forget();
    fake.creg  = 0U;
    fake.cereg = 0U;
    fake_say(LINE("+CREG: 0"));
    process(100U);
    fake_forget();
    ASSERT_ERR(CELL_ERR_NETWORK, cell_sms_send("1111", "a"));
    ASSERT_HEARD(0U, "AT+CMGS=*");
}

static void test_send_more_than_255_parts(void)
{
    static char text[(153U * 255U) + 2U];

    begin();
    memset(text, 'a', sizeof(text));
    text[sizeof(text) - 1U] = '\0';
    ASSERT_ERR(CELL_ERR_INVALID, cell_sms_send("1111", text));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.sent_count);
}

static void test_send_that_fails(void)
{
    char text[400];

    begin();
    fake_rule("AT+CMGS=*", LINE("+CMS ERROR: 38"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_sms_send("1111", "a"));
    TEST_ASSERT_EQUAL_UINT16(38U, cell.data.error);

    /* The parts behind one that failed are of no use. */
    memset(text, 'a', sizeof(text));
    text[399] = '\0';
    fake_rule("AT+CMGS=*", LINE("+CMS ERROR: 500"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_sms_send("1111", text));
    ASSERT_HEARD(2U, "AT+CMGS=*");
    TEST_ASSERT_EQUAL_UINT32(0U, fake.sent_count);
}

/*
 * ****************************************************************************************************
 * To receive
 * ****************************************************************************************************
*/

static void test_receive(void)
{
    begin();
    fake_sms(3U, HELLO_IN);
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("hellohello", last.text);
    TEST_ASSERT_EQUAL_STRING("27838890001", last.number);
    TEST_ASSERT_TRUE(last.complete);
    TEST_ASSERT_EQUAL_UINT16(2099U, last.time.year);
    TEST_ASSERT_EQUAL_UINT8(3U, last.time.month);
    TEST_ASSERT_EQUAL_UINT8(29U, last.time.day);
    TEST_ASSERT_EQUAL_UINT8(15U, last.time.hour);
    TEST_ASSERT_EQUAL_UINT8(16U, last.time.minute);
    TEST_ASSERT_EQUAL_UINT8(59U, last.time.second);
    TEST_ASSERT_EQUAL_INT8(8, last.time.zone);

    /* It is off the card, and once is enough. */
    TEST_ASSERT_NULL(fake.sms[3]);
    process(1000U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
}

static void test_receive_the_zone(void)
{
    begin();

    /* +14 quarters, and -32. */
    fake_sms(1U, PLAIN "013F");
    process(100U);
    TEST_ASSERT_EQUAL_INT8(14, last.time.zone);
    fake_sms(1U, "0004" FROM "0000" "6221722100002B" "013F");
    process(100U);
    TEST_ASSERT_EQUAL_INT8(-32, last.time.zone);
}

/* Every character of the alphabet of GSM, 0 to 127, and what they are in Unicode. */
static void test_receive_the_alphabet(void)
{
    static const char all[] =
        "@\xC2\xA3$\xC2\xA5\xC3\xA8\xC3\xA9\xC3\xB9\xC3\xAC\xC3\xB2\xC3\x87\n\xC3\x98\xC3\xB8\r\xC3\x85\xC3\xA5"
        "\xCE\x94_\xCE\xA6\xCE\x93\xCE\x9B\xCE\xA9\xCE\xA0\xCE\xA8\xCE\xA3\xCE\x98\xCE\x9E"
        "\xC3\x86\xC3\xA6\xC3\x9F\xC3\x89"
        " !\"#\xC2\xA4%&'()*+,-./0123456789:;<=>?"
        "\xC2\xA1" "ABCDEFGHIJKLMNOPQRSTUVWXYZ\xC3\x84\xC3\x96\xC3\x91\xC3\x9C\xC2\xA7"
        "\xC2\xBF" "abcdefghijklmnopqrstuvwxyz\xC3\xA4\xC3\xB6\xC3\xB1\xC3\xBC\xC3\xA0";
    char     pdu[400] = PLAIN "7F";
    uint8_t  octets[112];
    uint32_t place = 0U;
    size_t   len   = strlen(pdu);

    memset(octets, 0, sizeof(octets));

    /* All but the escape, one bit after the other. */
    for (uint32_t letter = 0U; letter < 128U; letter++)
    {
        for (uint32_t bit = 0U; (bit < 7U) && (letter != 0x1BU); bit++)
        {
            octets[place / 8U] |= (uint8_t)(((letter >> bit) & 1U) << (place % 8U));
            place++;
        }
    }

    for (uint32_t i = 0U; i < sizeof(octets); i++)
    {
        len += (size_t)snprintf(&pdu[len], sizeof(pdu) - len, "%02x", octets[i]);
    }

    begin();
    fake_sms(1U, pdu);
    process(100U);
    TEST_ASSERT_EQUAL_STRING(all, last.text);

    /* And the other way round. The two at the beginning and end of a line are among them. */
    there_and_back(all, 1U);
}

static void test_receive_an_escape_that_means_nothing(void)
{
    begin();

    /* 1B 41, then 1B 1B and one at the end. */
    fake_sms(1U, PLAIN "029B20");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("A", last.text);
    fake_sms(1U, PLAIN "01" "1B");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", last.text);
}

static void test_receive_other_alphabets(void)
{
    begin();
    fake_sms(1U, WIDE "0C" "0633064406270645" "D83DDE00");
    process(100U);
    TEST_ASSERT_EQUAL_STRING(SALAM SMILE, last.text);

    /* One of eight bits, in both kinds of schemes. */
    fake_sms(1U, "0004" FROM "0004" AT_NOON "0341E942");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("A\xC3\xA9" "B", last.text);
    last.text[0] = '\0';
    fake_sms(1U, "0004" FROM "00F5" AT_NOON "0341E942");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("A\xC3\xA9" "B", last.text);

    /* UCS2 for one to be thrown away, and the alphabet of GSM with a class. */
    fake_sms(1U, "0004" FROM "00E0" AT_NOON "020633");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("\xD8\xB3", last.text);
    fake_sms(1U, "0004" FROM "00F1" AT_NOON "0AE8329BFD4697D9EC37");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("hellohello", last.text);
    TEST_ASSERT_EQUAL_UINT32(5U, count);
}

static void test_receive_from_a_name(void)
{
    begin();
    fake_sms(1U, "0004" "06D0CD6112" "0000" AT_NOON "013F");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("MCI", last.number);
    fake_sms(1U, "0004" "0481" "1011" "0000" AT_NOON "013F");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("0111", last.number);
    fake_sms(1U, "0004" "14D049B7F93D2DCBEDE97119" "0000" AT_NOON "013F");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("InfoService", last.number);

    /* And from nobody. */
    fake_sms(1U, "0004" "0081" "0000" AT_NOON "013F");
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(4U, count);
    TEST_ASSERT_EQUAL_STRING("", last.number);
}

static void test_receive_parts_in_any_order(void)
{
    begin();

    /* "Hello " "world" "!" with the reference 7. Septets begin at the seventh. */
    fake_sms(5U, PART "0C" "050003070302" "EE6F399B0C");
    process(100U);
    fake_sms(2U, PART "08" "050003070303" "42");
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(0U, count);
    TEST_ASSERT_NOT_NULL(fake.sms[5]);
    TEST_ASSERT_NOT_NULL(fake.sms[2]);
    fake_sms(3U, PART "0D" "050003070301" "906536FB0D02");
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("Hello world!", last.text);
    TEST_ASSERT_TRUE(last.complete);
    TEST_ASSERT_NULL(fake.sms[5]);
    TEST_ASSERT_NULL(fake.sms[2]);
    TEST_ASSERT_NULL(fake.sms[3]);
}

static void test_receive_a_part_twice(void)
{
    begin();
    fake_sms(1U, PART_WIDE "08" "050003070201" "0041");
    process(100U);
    fake_sms(2U, PART_WIDE "08" "050003070201" "0041");
    process(100U);
    TEST_ASSERT_NULL(fake.sms[2]);
    TEST_ASSERT_NOT_NULL(fake.sms[1]);

    /* The line for the same place twice is nothing new. */
    fake_say(LINE("+CMTI: \"SM\",1"));
    process(100U);
    TEST_ASSERT_NOT_NULL(fake.sms[1]);
    fake_sms(2U, PART_WIDE "08" "050003070202" "0042");
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("AB", last.text);
}

static void test_receive_two_long_ones_at_once(void)
{
    begin();

    /* The same reference from two senders, and another one from the first. */
    fake_sms(1U, PART "08" "050003070201" "82");
    fake_sms(2U, PART_OTHER "08" "050003070201" "84");
    fake_sms(3U, PART "08" "050003080201" "86");
    fake_sms(4U, PART "08" "050003070202" "88");
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("AD", last.text);
    TEST_ASSERT_EQUAL_STRING("+98912345678", last.number);
    fake_sms(5U, PART_OTHER "08" "050003070202" "8A");
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(2U, count);
    TEST_ASSERT_EQUAL_STRING("BE", last.text);
    TEST_ASSERT_EQUAL_STRING("+98912345679", last.number);
    fake_sms(6U, PART "08" "050003080202" "8C");
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(3U, count);
    TEST_ASSERT_EQUAL_STRING("CF", last.text);
}

static void test_receive_other_headers(void)
{
    begin();

    /* A reference of two octets behind something else. */
    fake_sms(1U, PART_WIDE "0C" "09" "240101" "080412340201" "0041");
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(0U, count);
    fake_sms(2U, PART_WIDE "0C" "09" "240101" "080413340202" "0043");
    fake_sms(4U, PART_WIDE "09" "06" "080412350202" "0048");
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(0U, count);
    fake_sms(3U, PART_WIDE "09" "06" "080412340202" "0042");
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("AB", last.text);

    /* No part of anything: 1 of 1, 3 of 2, 0 of 2, and ports. */
    fake_sms(4U, PART_WIDE "08" "050003070101" "0044");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("D", last.text);
    fake_sms(4U, PART_WIDE "08" "050003070203" "0045");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("E", last.text);
    fake_sms(4U, PART_WIDE "08" "050003070200" "0046");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("F", last.text);
    fake_sms(4U, PART_WIDE "09" "06050415811581" "0047");
    process(100U);
    TEST_ASSERT_EQUAL_STRING("G", last.text);
    TEST_ASSERT_EQUAL_UINT32(5U, count);
}

static void test_receive_without_the_first_part(void)
{
    begin();
    fake_sms(1U, PART "08" "050003070402" "82");
    fake_sms(2U, PART "08" "050003070404" "84");
    process(595000U);
    TEST_ASSERT_EQUAL_UINT32(0U, count);
    process(10000U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("AB", last.text);
    TEST_ASSERT_FALSE(last.complete);
    TEST_ASSERT_NULL(fake.sms[1]);
    TEST_ASSERT_NULL(fake.sms[2]);
}

/* Somebody else has emptied the card. There is nothing to tell of. */
static void test_receive_parts_that_are_gone(void)
{
    begin();
    fake_sms(1U, PART "08" "050003070201" "82");
    process(100U);
    fake.sms[1] = NULL;
    process(605000U);
    TEST_ASSERT_EQUAL_UINT32(0U, count);

    /* Its row is free, and the next one is not taken for the rest of it. */
    fake_sms(3U, PART "08" "050003070201" "84");
    fake_sms(2U, PART "08" "050003070202" "86");
    process(200U);
    TEST_ASSERT_EQUAL_STRING("BC", last.text);
}

static void test_receive_more_parts_than_rows(void)
{
    static char pdus[CELL_SMS_PARTS + 2U][100];

    begin();

    /* The first part of A, B, C and so on, two of them more than there are rows. */
    for (uint32_t i = 0U; i < (CELL_SMS_PARTS + 2U); i++)
    {
        (void)snprintf(pdus[i], sizeof(pdus[i]), PART_WIDE "08" "050003%02X0201" "00%02X", (unsigned)i,
                       (unsigned)('A' + i));
    }

    for (uint32_t i = 0U; i < (CELL_SMS_PARTS - 1U); i++)
    {
        fake_sms(i + 1U, pdus[i]);
        process(50U);
    }

    /* The rest of A, whose row is for a later one now. So the oldest is not in the first row. */
    fake_sms(CELL_SMS_PARTS, PART_WIDE "08" "050003000202" "0061");
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("Aa", last.text);
    fake_sms(1U, pdus[CELL_SMS_PARTS - 1U]);
    process(50U);
    fake_sms(CELL_SMS_PARTS, pdus[CELL_SMS_PARTS]);
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);

    /* Too many to wait for: B has to go as it is, and only that. */
    fake_sms(CELL_SMS_PARTS + 1U, pdus[CELL_SMS_PARTS + 1U]);
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(2U, count);
    TEST_ASSERT_EQUAL_STRING("B", last.text);
    TEST_ASSERT_FALSE(last.complete);
    TEST_ASSERT_NULL(fake.sms[2]);

    /* The last one has the row of B, and C goes for the rest of it. */
    fake_sms(2U, PART_WIDE "08" "0500030D0202" "006E");
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(4U, count);
    TEST_ASSERT_EQUAL_STRING("Nn", last.text);
    TEST_ASSERT_NULL(fake.sms[3]);
    TEST_ASSERT_TRUE(last.complete);
}

static void test_receive_a_text_that_does_not_fit(void)
{
    static char pdus[4][400];
    char        text[CELL_SMS_SIZE];

    /* 612 characters, and there is room for 511. */
    TEST_ASSERT_EQUAL_UINT32(512U, CELL_SMS_SIZE);
    begin();

    for (uint32_t i = 0U; i < 4U; i++)
    {
        (void)snprintf(pdus[i], sizeof(pdus[i]), PART "A0" "0500030904%02X" "82", (unsigned)(i + 1U));

        for (uint32_t k = 0U; k < 19U; k++)
        {
            /* Eight of the letter A in seven octets. */
            strcat(pdus[i], "C16030180C0683");
        }

        fake_sms(i + 1U, pdus[i]);
    }

    process(1000U);
    memset(text, 'A', sizeof(text));
    text[511] = '\0';
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_UINT32(511U, strlen(last.text));
    TEST_ASSERT_EQUAL_STRING(text, last.text);
    TEST_ASSERT_FALSE(last.complete);
    TEST_ASSERT_NULL(fake.sms[4]);
}

static void test_receive_what_came_before(void)
{
    fake.sms[1] = PLAIN "0141";
    fake.sms[2] = PLAIN "0142";
    fake.sms[0] = PLAIN "0143";
    begin();
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(3U, count);
}

/* One in the last place, that was read before a restart and not deleted. */
static void test_receive_what_was_read_before(void)
{
    fake.sms[FAKE_PLACES - 1U]      = PLAIN "0141";
    fake.sms_stat[FAKE_PLACES - 1U] = 1U;
    begin();
    process(200U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("A", last.text);
}

static void only_one_at_a_time(const cell_sms_t *sms)
{
    /* The callback may use the library, and its message stays as it is meanwhile. */
    fake_sms(7U, PLAIN "0158");
    ASSERT_OK(cell_sms_send(sms->number, "thanks"));
    cell_process();
    TEST_ASSERT_EQUAL_STRING("A", sms->text);
    in_sms = NULL;
}

static void test_receive_and_answer(void)
{
    begin();
    in_sms = only_one_at_a_time;
    fake_sms(1U, PLAIN "0141");
    process(500U);
    TEST_ASSERT_EQUAL_UINT32(1U, fake.sent_count);
    TEST_ASSERT_EQUAL_STRING("X", last.text);
}

static void test_what_is_not_for_the_user(void)
{
    begin();

    /* One that was sent from this card, a report, and an empty place. */
    fake_sms(1U, PLAIN "0141");
    fake.sms_stat[1] = 3U;
    fake_sms(2U, "0006" "4C" FROM AT_NOON AT_NOON "00000000000000");
    fake_say(LINE("+CMTI: \"SM\",5"));
    process(300U);
    TEST_ASSERT_EQUAL_UINT32(0U, count);
    TEST_ASSERT_NOT_NULL(fake.sms[1]);
    TEST_ASSERT_NOT_NULL(fake.sms[2]);
}

static void test_receive_what_is_broken(void)
{
    static const char *const broken[] =
    {
        "", "0", "00", "0004", "0004" FROM, PLAIN, PLAIN "0A" "41", "FF04", "0004FF91", PART "20" "FF0003070201",
        "zz", NULL,
    };

    begin();

    for (uint32_t i = 0U; broken[i] != NULL; i++)
    {
        fake_sms(1U, broken[i]);
        process(50U);
        TEST_ASSERT_EQUAL_UINT32(0U, count);
    }

    /* A header that is longer than the text, or than the message, and one that ends in an element. */
    fake_sms(1U, PART "08" "FF050307020182");
    process(50U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("", last.text);
    fake_sms(1U, PART_WIDE "04" "05000307");
    process(50U);
    TEST_ASSERT_EQUAL_UINT32(2U, count);
    TEST_ASSERT_EQUAL_STRING("", last.text);
    fake_sms(1U, PART_WIDE "00");
    process(50U);
    TEST_ASSERT_EQUAL_UINT32(3U, count);
}

/* Cut anywhere, it is left where it is. */
static void test_receive_one_that_is_cut(void)
{
    static const char *const whole[] = {HELLO_IN, WIDE "04" "00410042", NULL};
    char                     pdu[80];

    begin();

    for (uint32_t i = 0U; whole[i] != NULL; i++)
    {
        for (size_t len = strlen(whole[i]) - 2U; len > 0U; len -= 2U)
        {
            (void)snprintf(pdu, sizeof(pdu), "%.*s", (int)len, whole[i]);
            fake_sms(1U, pdu);
            process(50U);
            TEST_ASSERT_EQUAL_UINT32(i, count);
        }

        fake_sms(1U, whole[i]);
        process(50U);
        TEST_ASSERT_EQUAL_UINT32(i + 1U, count);
    }
}

/* Any digits at all: nothing hangs, and nothing is written where it should not be. */
static void test_receive_noise(void)
{
    static const char digits[] = "0123456789ABCDEF";
    char              pdu[400];
    uint32_t          seed = 1U;
    size_t            len;

    begin();

    for (uint32_t i = 0U; i < 300U; i++)
    {
        strcpy(pdu, ((i % 2U) == 0U) ? PART "9F0500030702" : PART_WIDE "8C0500030702");
        len = strlen(pdu);
        memset(&pdu[len], 'A', 280U);
        pdu[len + 280U] = '\0';

        for (uint32_t k = 0U; k < 12U; k++)
        {
            seed = (seed * 1103515245U) + 12345U;
            pdu[(seed >> 16) % 60U] = digits[(seed >> 8) % 16U];
        }

        fake_sms(1U + (i % 4U), pdu);
        process(30U);
        TEST_ASSERT_TRUE(memchr(cell.priv.sms.text, '\0', CELL_SMS_SIZE) != NULL);
        TEST_ASSERT_TRUE(memchr(cell.priv.sms.number, '\0', CELL_NUMBER_SIZE) != NULL);
        TEST_ASSERT_TRUE(cell.data.on);
    }
}

static void test_receive_when_the_module_is_slow(void)
{
    begin();
    fake_rule("AT+CMGR=1", NULL);
    fake_sms(1U, PLAIN "0141");
    process(11000U);
    TEST_ASSERT_EQUAL_UINT32(1U, count);
    TEST_ASSERT_EQUAL_STRING("A", last.text);

    /* The same with a part. */
    fake_sms(1U, PART_WIDE "08" "050003070201" "0041");
    process(50U);
    fake_rule("AT+CMGR=2", PART_WIDE);
    fake_sms(2U, PART_WIDE "08" "050003070202" "0042");
    process(12000U);
    TEST_ASSERT_EQUAL_UINT32(2U, count);
    TEST_ASSERT_EQUAL_STRING("AB", last.text);

    /* And when they are put together: the part is not lost, and comes alone. */
    fake_sms(1U, PART_WIDE "08" "050003070201" "0041");
    process(50U);
    fake_rule("AT+CMGR=1", NULL);
    fake_sms(2U, PART_WIDE "08" "050003070202" "0042");
    process(12000U);
    TEST_ASSERT_EQUAL_UINT32(3U, count);
    TEST_ASSERT_EQUAL_STRING("B", last.text);
    TEST_ASSERT_FALSE(last.complete);
    process(610000U);
    TEST_ASSERT_EQUAL_UINT32(4U, count);
    TEST_ASSERT_EQUAL_STRING("A", last.text);
}

static void test_a_card_that_needs_time(void)
{
    fake_rules("AT+CPMS=*", LINE("+CMS ERROR: 314"), 10U);
    begin();
}

static void test_a_card_whose_messages_do_not_work(void)
{
    fake_rules("AT+CPMS=*", LINE("+CMS ERROR: 310"), 1000U);
    ASSERT_ERR(CELL_ERR_ERROR, cell_on(NULL));
    TEST_ASSERT_EQUAL_UINT16(310U, cell.data.error);
}

static void test_null_arguments(void)
{
    ASSERT_STOPS(cell_sms_send(NULL, "a"));
    ASSERT_STOPS(cell_sms_send("123", NULL));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_sms(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_send);
    RUN_TEST(test_send_in_ucs2);
    RUN_TEST(test_send_from_the_second_table);
    RUN_TEST(test_send_what_is_not_utf8);
    RUN_TEST(test_send_nothing);
    RUN_TEST(test_send_long_ones);
    RUN_TEST(test_send_long_ones_in_ucs2);
    RUN_TEST(test_send_does_not_split_a_character);
    RUN_TEST(test_send_numbers_its_long_ones);
    RUN_TEST(test_send_refuses);
    RUN_TEST(test_send_more_than_255_parts);
    RUN_TEST(test_send_that_fails);
    RUN_TEST(test_receive);
    RUN_TEST(test_receive_the_zone);
    RUN_TEST(test_receive_the_alphabet);
    RUN_TEST(test_receive_an_escape_that_means_nothing);
    RUN_TEST(test_receive_other_alphabets);
    RUN_TEST(test_receive_from_a_name);
    RUN_TEST(test_receive_parts_in_any_order);
    RUN_TEST(test_receive_a_part_twice);
    RUN_TEST(test_receive_two_long_ones_at_once);
    RUN_TEST(test_receive_other_headers);
    RUN_TEST(test_receive_without_the_first_part);
    RUN_TEST(test_receive_parts_that_are_gone);
    RUN_TEST(test_receive_more_parts_than_rows);
    RUN_TEST(test_receive_a_text_that_does_not_fit);
    RUN_TEST(test_receive_what_came_before);
    RUN_TEST(test_receive_what_was_read_before);
    RUN_TEST(test_receive_and_answer);
    RUN_TEST(test_what_is_not_for_the_user);
    RUN_TEST(test_receive_what_is_broken);
    RUN_TEST(test_receive_one_that_is_cut);
    RUN_TEST(test_receive_noise);
    RUN_TEST(test_receive_when_the_module_is_slow);
    RUN_TEST(test_a_card_that_needs_time);
    RUN_TEST(test_a_card_whose_messages_do_not_work);
}

#endif /* CELL_USE_SMS */
