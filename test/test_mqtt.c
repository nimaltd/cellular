/**
 * @file        test_mqtt.c
 * @brief       Tests of MQTT.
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

#if (CELL_USE_MQTT != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define SERVER_SIZE     30000U

/* Bytes that are written as a text, and may have a 0 in them. */
#define PACKET(text)    (text), (sizeof(text) - 1U)

/*
 * ****************************************************************************************************
 * The server
 * ****************************************************************************************************
*/

static struct
{
    bool     quiet;              /* It answers nothing.                       */
    bool     drops;              /* It closes instead of an answer.           */
    uint8_t  code;               /* In its answer to a new client.            */
    uint8_t  granted;            /* In its answer to one who wants a topic.   */
    uint32_t wrong;              /* So many answers have another number.      */
    uint8_t  in[SERVER_SIZE];    /* What came, not understood yet.            */
    size_t   in_len;
    uint8_t  last[SERVER_SIZE];  /* The last packet.                          */
    size_t   last_len;
    uint32_t count[16];          /* How many came of each kind.               */

} broker;

static uint32_t broker_id(void)
{
    return fake_find(1883U);
}

/* A packet, as the server sends it. */
static void broker_sends(uint8_t head, const void *data, size_t len)
{
    uint8_t  packet[5] = {head};
    uint32_t used      = 1U;
    size_t   left      = len;

    do
    {
        packet[used] = (uint8_t)((left % 128U) | ((left > 127U) ? 0x80U : 0U));
        left        /= 128U;
        used++;
    }
    while (left > 0U);

    fake_send(broker_id(), packet, used);
    fake_send(broker_id(), data, len);
}

static void broker_answers(uint8_t head, const uint8_t *number, int32_t code)
{
    uint8_t answer[3] = {number[0], number[1], (uint8_t)code};

    if (broker.wrong > 0U)
    {
        broker.wrong--;
        answer[1] ^= 0x55U;
        broker_sends(head, answer, (code >= 0) ? 3U : 2U);
        answer[1] ^= 0x55U;
    }

    broker_sends(head, answer, (code >= 0) ? 3U : 2U);
}

static void broker_does(const uint8_t *packet, uint32_t head, uint32_t len)
{
    const uint8_t *body = &packet[head];
    uint8_t       hello[2] = {0U, broker.code};

    broker.count[packet[0] >> 4]++;
    memcpy(broker.last, packet, (size_t)head + len);
    broker.last_len = (size_t)head + len;

    if (broker.drops)
    {
        fake_close(broker_id());
    }
    else if (broker.quiet)
    {
        /* Not a word. */
    }
    else if ((packet[0] >> 4) == 1U)
    {
        broker_sends(0x20U, hello, 2U);
    }
    else if ((packet[0] >> 4) == 3U)
    {
        if ((packet[0] & 0x06U) != 0U)
        {
            broker_answers(0x40U, &body[2U + (((uint32_t)body[0] << 8) | body[1])], -1);
        }
    }
    else if ((packet[0] >> 4) == 8U)
    {
        broker_answers(0x90U, body, broker.granted);
    }
    else if ((packet[0] >> 4) == 10U)
    {
        broker_answers(0xB0U, body, -1);
    }
    else if ((packet[0] >> 4) == 12U)
    {
        broker_sends(0xD0U, NULL, 0U);
    }
    else if ((packet[0] >> 4) == 14U)
    {
        fake_close(broker_id());
    }
    else
    {
        /* An answer to one of its own. */
        TEST_ASSERT_EQUAL_UINT32(4U, packet[0] >> 4);
    }
}

static void broker_gets(uint32_t id, const uint8_t *data, size_t len)
{
    uint32_t head = 1U;
    uint32_t body = 0U;
    bool     whole;

    (void)id;
    TEST_ASSERT_TRUE((broker.in_len + len) <= SERVER_SIZE);
    memcpy(&broker.in[broker.in_len], data, len);
    broker.in_len += len;

    do
    {
        head  = 1U;
        body  = 0U;
        whole = false;

        while (!whole && (head < broker.in_len))
        {
            body  |= (uint32_t)(broker.in[head] & 0x7FU) << (7U * (head - 1U));
            whole  = ((broker.in[head] & 0x80U) == 0U);
            head++;
        }

        whole = whole && ((head + body) <= broker.in_len);

        if (whole)
        {
            broker_does(broker.in, head, body);
            broker.in_len -= head + body;
            memmove(broker.in, &broker.in[head + body], broker.in_len);
        }
    }
    while (whole && (broker.in_len > 0U));
}

/* A message for the client. */
static void broker_publishes(uint8_t flags, const char *topic, uint16_t number, const void *data, size_t len)
{
    static uint8_t body[SERVER_SIZE];
    size_t         used = strlen(topic);

    body[0] = (uint8_t)(used >> 8);
    body[1] = (uint8_t)used;
    memcpy(&body[2], topic, used);
    used += 2U;

    if ((flags & 0x06U) != 0U)
    {
        body[used]      = (uint8_t)(number >> 8);
        body[used + 1U] = (uint8_t)number;
        used           += 2U;
    }

    memcpy(&body[used], data, len);
    broker_sends(0x30U | flags, body, used + len);
}

static void assert_last(const void *packet, size_t len)
{
    TEST_ASSERT_EQUAL_UINT32(len, broker.last_len);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(packet, broker.last, len);
}

/*
 * ****************************************************************************************************
 * The application
 * ****************************************************************************************************
*/

/* What cell_mqtt_cb() was told, "topic=text;" for each piece, and all bytes of it. */
static char     told[1000];
static uint8_t  back[SERVER_SIZE];
static uint32_t back_len;
static uint32_t back_left;
static bool     back_retain;
static void     (*in_message)(void);

void cell_mqtt_cb(const cell_mqtt_message_t *message)
{
    size_t used = strlen(told);

    /* It ends as a text does, and what is there of it fits together. */
    TEST_ASSERT_EQUAL_UINT8(0U, message->data[message->len]);
    TEST_ASSERT_EQUAL_UINT32((message->offset == 0U) ? 0U : back_len, message->offset);
    TEST_ASSERT_TRUE((message->offset == 0U) || (back_left == (message->len + message->left)));

    memcpy(&back[message->offset], message->data, message->len);
    back_len    = message->offset + message->len;
    back_left   = message->left;
    back_retain = message->retain;

    if (message->len < 50U)
    {
        (void)snprintf(&told[used], sizeof(told) - used, "%s=%s;", message->topic, (const char *)message->data);
    }

    if (in_message != NULL)
    {
        in_message();
    }
}

static cell_mqtt_config_t config;

static void begin(void)
{
    start_online();
    memset(&broker, 0, sizeof(broker));
    memset(&config, 0, sizeof(config));
    config.host = "example.com";
    config.port = 1883U;
    config.id   = "dev1";
    told[0]     = '\0';
    back_len    = 0U;
    back_left   = 0U;
    in_message  = NULL;
    fake_set_server(broker_gets);
}

static void connect(void)
{
    begin();
    ASSERT_OK(cell_mqtt_connect(&config));
    TEST_ASSERT_TRUE(cell.data.mqtt);
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_connect(void)
{
    begin();
    ASSERT_OK(cell_mqtt_connect(&config));
    assert_last(PACKET("\x10\x10\0\x04MQTT\x04\x02\0\0\0\x04" "dev1"));
    TEST_ASSERT_TRUE(cell.data.mqtt);
    ASSERT_ERR(CELL_ERR_BUSY, cell_mqtt_connect(&config));

    ASSERT_OK(cell_mqtt_disconnect());
    assert_last(PACKET("\xE0\0"));
    TEST_ASSERT_FALSE(cell.data.mqtt);
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, broker_id());

    /* The user knows, and is not told. */
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("", events);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_disconnect());
    ASSERT_OK(cell_mqtt_connect(&config));
}

static void test_connect_with_everything(void)
{
    begin();
    config.user         = "me";
    config.password     = "pw";
    config.keep_alive   = 300U;
    config.keep_session = true;
    config.will_topic   = "w";
    config.will_text    = "gone";
    config.will_qos     = 1U;
    config.will_retain  = true;
    ASSERT_OK(cell_mqtt_connect(&config));
    assert_last(PACKET("\x10\x21\0\x04MQTT\x04\xEC\x01\x2C\0\x04" "dev1\0\x01w\0\x04gone\0\x02me\0\x02pw"));
    ASSERT_OK(cell_mqtt_disconnect());

    /* A will without a text, a user without a password, and a password without a user. */
    memset(&broker, 0, sizeof(broker));
    config.keep_session = false;
    config.keep_alive   = 0U;
    config.will_text    = NULL;
    config.will_qos     = 0U;
    config.will_retain  = false;
    config.password     = NULL;
    ASSERT_OK(cell_mqtt_connect(&config));
    assert_last(PACKET("\x10\x19\0\x04MQTT\x04\x86\0\0\0\x04" "dev1\0\x01w\0\0\0\x02me"));
    ASSERT_OK(cell_mqtt_disconnect());
    config.will_topic = NULL;
    config.user       = NULL;
    config.password   = "pw";
    ASSERT_OK(cell_mqtt_connect(&config));
    assert_last(PACKET("\x10\x10\0\x04MQTT\x04\x02\0\0\0\x04" "dev1"));
}

static void test_connect_encrypted(void)
{
    begin();
    config.tls = true;
    ASSERT_OK(cell_mqtt_connect(&config));
    TEST_ASSERT_TRUE(fake.connections[broker_id()].tls);
    ASSERT_OK(cell_mqtt_publish("a", "b", 1U, 1U, false));
}

static void test_connect_that_fails(void)
{
    uint32_t began;

    begin();
    broker.code = 5U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_mqtt_connect(&config));
    TEST_ASSERT_EQUAL_UINT16(5U, cell.data.error);
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, broker_id());

    broker.quiet = true;
    began        = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_mqtt_connect(&config));
    TEST_ASSERT_UINT32_WITHIN(1000U, 30000U, fake_now() - began);
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, broker_id());

    broker.drops = true;
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_connect(&config));
    fake.refuse = 2U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_mqtt_connect(&config));
    fake.refuse = 0U;
    TEST_ASSERT_FALSE(cell.data.mqtt);
    process(100U);
    TEST_ASSERT_EQUAL_STRING("", events);

    /* And after all that it still works. */
    memset(&broker, 0, sizeof(broker));
    ASSERT_OK(cell_mqtt_connect(&config));
}

static void test_publish(void)
{
    static uint8_t big[20000];
    uint32_t       sends;

    connect();
    fake_forget();
    ASSERT_OK(cell_mqtt_publish("room/1", "21.5", 4U, 0U, false));
    assert_last(PACKET("\x30\x0C\0\x06room/1" "21.5"));

    /* All of it in one command. */
    sends = fake_count(IS_QUECTEL ? "AT+QISEND=*" : "AT+CIPSEND=*");
    TEST_ASSERT_EQUAL_UINT32(1U, sends);

    ASSERT_OK(cell_mqtt_publish("a", NULL, 5U, 0U, true));
    assert_last(PACKET("\x31\x03\0\x01" "a"));

    /* Semicolons, quotes and zeros are bytes like any other. */
    ASSERT_OK(cell_mqtt_publish("a;b", "{\"x\":1;\0}", 9U, 0U, false));
    assert_last(PACKET("\x30\x0E\0\x03" "a;b{\"x\":1;\0}"));

    ASSERT_OK(cell_mqtt_publish("a", "hi", 2U, 1U, false));
    assert_last(PACKET("\x32\x07\0\x01" "a\0\x01hi"));
    ASSERT_OK(cell_mqtt_publish("a", "hi", 2U, 1U, true));
    assert_last(PACKET("\x33\x07\0\x01" "a\0\x02hi"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_mqtt_publish("a", "hi", 2U, 2U, false));

    /* The length has more bytes when there is more of it. */
    for (uint32_t i = 0U; i < sizeof(big); i++)
    {
        big[i] = (uint8_t)((i * 11U) + (i >> 8));
    }

    ASSERT_OK(cell_mqtt_publish("a", big, 124U, 0U, false));
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\x30\x7F\0\x01" "a", broker.last, 5U);
    ASSERT_OK(cell_mqtt_publish("a", big, 125U, 0U, false));
    TEST_ASSERT_EQUAL_HEX8_ARRAY("\x30\x80\x01\0\x01" "a", broker.last, 6U);
    ASSERT_OK(cell_mqtt_publish("a", big, sizeof(big), 1U, false));
    TEST_ASSERT_EQUAL_UINT32(4U + 5U + sizeof(big), broker.last_len);
    TEST_ASSERT_EQUAL_MEMORY(big, &broker.last[9], sizeof(big));
}

static void test_publish_without_an_answer(void)
{
    uint32_t began;

    connect();

    /* The answer to another one is not that to this one. */
    broker.wrong = 1U;
    ASSERT_OK(cell_mqtt_publish("a", "b", 1U, 1U, false));
    broker.quiet = true;
    broker_sends(0x40U, "\0\x55", 2U);
    began        = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_mqtt_publish("a", "b", 1U, 1U, false));
    TEST_ASSERT_UINT32_WITHIN(1000U, 30000U, fake_now() - began);

    broker.quiet = false;
    broker.drops = true;
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_publish("a", "b", 1U, 1U, false));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_publish("a", "b", 1U, 0U, false));
    process(1U);
    TEST_ASSERT_EQUAL_STRING("MQTT_CLOSED ", events);
}

static void test_subscribe(void)
{
    begin();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_subscribe("a", 0U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_unsubscribe("a"));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_publish("a", "b", 1U, 0U, false));
    ASSERT_OK(cell_mqtt_connect(&config));

    broker.granted = 1U;
    ASSERT_OK(cell_mqtt_subscribe("room/#", 1U));
    assert_last(PACKET("\x82\x0B\0\x01\0\x06room/#\x01"));
    broker.granted = 0U;
    ASSERT_OK(cell_mqtt_subscribe("b", 0U));
    assert_last(PACKET("\x82\x06\0\x02\0\x01" "b\0"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_mqtt_subscribe("b", 2U));

    broker.granted = 0x80U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_mqtt_subscribe("secret", 0U));
    TEST_ASSERT_EQUAL_UINT16(0x80U, cell.data.error);

    ASSERT_OK(cell_mqtt_unsubscribe("b"));
    assert_last(PACKET("\xA2\x05\0\x04\0\x01" "b"));

    /* The numbers begin again after the last one, and none is 0. */
    cell.priv.mqtt_request = 65534U;
    ASSERT_OK(cell_mqtt_unsubscribe("b"));
    assert_last(PACKET("\xA2\x05\xFF\xFF\0\x01" "b"));
    ASSERT_OK(cell_mqtt_unsubscribe("b"));
    assert_last(PACKET("\xA2\x05\0\x01\0\x01" "b"));
}

static void test_messages(void)
{
    connect();
    broker_publishes(0U, "room/1", 0U, "21.5", 4U);
    broker_publishes(1U, "b", 0U, "", 0U);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("room/1=21.5;b=;", told);
    TEST_ASSERT_TRUE(back_retain);
    TEST_ASSERT_EQUAL_UINT32(0U, broker.count[4]);

    /* With qos 1 the server wants to know. */
    broker_publishes(2U, "c", 0x1234U, "x", 1U);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("room/1=21.5;b=;c=x;", told);
    TEST_ASSERT_FALSE(back_retain);
    assert_last(PACKET("\x40\x02\x12\x34"));
}

/* Many at once, cut wherever the network likes it. The second one says its length in four bytes. */
static void test_messages_in_pieces(void)
{
    static const char three[] = "\x30\x07\0\x04" "a/b1x\x30\x85\x80\x80\0\0\x01" "c22\x32\x07\0\x01"
                                "d\0\x05zz\xD0\0";

    connect();

    for (uint32_t i = 0U; i < (sizeof(three) - 1U); i++)
    {
        fake_send(broker_id(), &three[i], 1U);
        process(30U);
    }

    TEST_ASSERT_EQUAL_STRING("a/b1=x;c=22;d=zz;", told);
    TEST_ASSERT_EQUAL_UINT32(1U, broker.count[4]);
    told[0] = '\0';
    fake_send(broker_id(), three, sizeof(three) - 1U);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("a/b1=x;c=22;d=zz;", told);
}

static void test_messages_of_every_size(void)
{
    static uint8_t big[SERVER_SIZE];

    connect();

    for (uint32_t i = 0U; i < sizeof(big); i++)
    {
        big[i] = (uint8_t)((i * 11U) + (i >> 8));
    }

    /* Around all that has room at once, and far more of it. */
    for (uint32_t size = CELL_MQTT_SIZE - 12U; size < (CELL_MQTT_SIZE + 4U); size++)
    {
        memset(back, 0, size);
        broker_publishes(2U, "topic", 7U, big, size);
        broker_publishes(0U, "next", 0U, "n", 1U);
        in_message = NULL;
        told[0]    = '\0';

        /* The big one first. */
        while (told[0] == '\0')
        {
            process(50U);

            if ((back_len == size) && (back_left == 0U))
            {
                TEST_ASSERT_EQUAL_MEMORY(big, back, size);
            }
        }

        TEST_ASSERT_EQUAL_STRING("next=n;", &told[strlen(told) - 7U]);
    }

    TEST_ASSERT_EQUAL_UINT32(16U, broker.count[4]);
    broker_publishes(2U, "topic", 7U, big, 20000U);
    process(20000U);
    TEST_ASSERT_EQUAL_UINT32(20000U, back_len);
    TEST_ASSERT_EQUAL_UINT32(0U, back_left);
    TEST_ASSERT_EQUAL_MEMORY(big, back, 20000U);
    TEST_ASSERT_EQUAL_UINT32(17U, broker.count[4]);
}

/* No room for its topic, or something nobody knows: it is left out, and the next one is there. */
static void test_what_is_left_out(void)
{
    static char topic[1000];

    connect();
    memset(topic, 't', sizeof(topic) - 1U);
    broker_publishes(0U, topic, 0U, "x", 1U);
    broker_sends(0x60U, topic, sizeof(topic));
    broker_sends(0x60U, "\0\x01", 2U);
    broker_sends(0x40U, "\0\x01", 2U);
    broker_sends(0x40U, "", 0U);
    broker_publishes(0U, "a", 0U, "b", 1U);
    process(3000U);
    TEST_ASSERT_EQUAL_STRING("a=b;", told);

    /* One that would leave no room for a single byte, and one that just does. */
    topic[CELL_MQTT_SIZE - ((CELL_MQTT_SIZE > 130U) ? 5U : 4U)] = '\0';
    told[0]                                                    = '\0';
    back_len                                                   = 0U;
    broker_publishes(0U, topic, 0U, "x", 1U);
    process(3000U);
    TEST_ASSERT_EQUAL_UINT32(0U, back_len);
    topic[strlen(topic) - 1U] = '\0';
    broker_publishes(0U, topic, 0U, "xyz", 3U);
    process(3000U);
    TEST_ASSERT_EQUAL_UINT32(3U, back_len);
    TEST_ASSERT_EQUAL_MEMORY("xyz", back, 3U);
    TEST_ASSERT_EQUAL_MEMORY(topic, told, strlen(topic));
    (void)strcpy(told, "a=b;");

    /* A topic that is longer than its packet. */
    broker_sends(0x30U, "\0\x09" "ab", 4U);
    broker_publishes(0U, "a", 0U, "c", 1U);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("a=b;a=c;", told);

    /* A length that never ends is no MQTT. */
    fake_send(broker_id(), PACKET("\x30\xFF\xFF\xFF\xFF\x01"));
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("MQTT_CLOSED ", events);
}

/* What the last connection left behind is not for the next one. */
static void test_connect_after_a_break(void)
{
    static const char *const halves[] =
    {
        "\x30\x07\x01", "\x30\x09" "aa", "\x60\xFF\x7F" "aa", "\x30\x7F\x01\x01" "a", NULL,
    };

    connect();

    for (uint32_t i = 0U; halves[i] != NULL; i++)
    {
        fake_send(broker_id(), halves[i], strlen(halves[i]));
        process(1000U);
        fake_close(broker_id());
        process(1000U);
        TEST_ASSERT_FALSE(cell.data.mqtt);
        ASSERT_OK(cell_mqtt_connect(&config));
        told[0] = '\0';
        broker_publishes(0U, "a", 0U, "b", 1U);
        process(1000U);
        TEST_ASSERT_EQUAL_STRING("a=b;", told);
    }

    /* In the middle of a message, and with a sign of life that has no answer. */
    ASSERT_OK(cell_mqtt_disconnect());
    config.keep_alive = 60U;
    ASSERT_OK(cell_mqtt_connect(&config));
    broker.quiet = true;
    process(35000U);
    TEST_ASSERT_EQUAL_UINT32(1U, broker.count[12]);
    fake_send(broker_id(), PACKET("\x30\x09\0\x01" "abc"));
    process(1000U);
    fake_close(broker_id());
    process(1000U);
    broker.quiet = false;
    ASSERT_OK(cell_mqtt_connect(&config));
    told[0] = '\0';
    broker_publishes(0U, "a", 0U, "c", 1U);
    process(29000U);
    TEST_ASSERT_EQUAL_STRING("a=c;", told);
    TEST_ASSERT_TRUE(cell.data.mqtt);
}

static void test_messages_while_a_call_waits(void)
{
    connect();
    broker_publishes(0U, "a", 0U, "1", 1U);
    ASSERT_OK(cell_mqtt_publish("b", "x", 1U, 1U, false));
    TEST_ASSERT_EQUAL_STRING("a=1;", told);
}

static uint32_t calls;

static void call_everything(void)
{
    calls++;
    ASSERT_ERR(CELL_ERR_BUSY, cell_mqtt_subscribe("a", 0U));
    ASSERT_ERR(CELL_ERR_BUSY, cell_mqtt_unsubscribe("a"));
    ASSERT_ERR(CELL_ERR_BUSY, cell_mqtt_publish("a", "b", 1U, 1U, false));
    ASSERT_ERR(CELL_ERR_BUSY, cell_mqtt_disconnect());
    ASSERT_ERR(CELL_ERR_BUSY, cell_mqtt_connect(&config));
    cell_process();
    ASSERT_OK(cell_mqtt_publish("answer", "ok", 2U, 0U, false));
}

static void test_calls_from_the_callback(void)
{
    connect();
    calls      = 0U;
    in_message = call_everything;
    broker_publishes(0U, "a", 0U, "1", 1U);
    broker_publishes(0U, "a", 0U, "2", 1U);
    process(1000U);
    TEST_ASSERT_EQUAL_UINT32(2U, calls);
    TEST_ASSERT_EQUAL_STRING("a=1;a=2;", told);
    assert_last(PACKET("\x30\x0A\0\x06" "answerok"));

    /* Also while a call waits for the server. */
    broker_publishes(0U, "a", 0U, "3", 1U);
    ASSERT_OK(cell_mqtt_publish("b", "x", 1U, 1U, false));
    TEST_ASSERT_EQUAL_UINT32(3U, calls);
}

static void test_keep_alive(void)
{
    begin();
    config.keep_alive = 60U;
    ASSERT_OK(cell_mqtt_connect(&config));
    process(29000U);
    TEST_ASSERT_EQUAL_UINT32(0U, broker.count[12]);
    process(2000U);
    TEST_ASSERT_EQUAL_UINT32(1U, broker.count[12]);
    assert_last(PACKET("\xC0\0"));

    /* Anything that is sent will do. */
    process(20000U);
    ASSERT_OK(cell_mqtt_publish("a", "b", 1U, 0U, false));
    process(20000U);
    TEST_ASSERT_EQUAL_UINT32(1U, broker.count[12]);
    process(600000U);
    TEST_ASSERT_UINT32_WITHIN(1U, 21U, broker.count[12]);
    TEST_ASSERT_TRUE(cell.data.mqtt);
    TEST_ASSERT_EQUAL_STRING("", events);

    /* The server is gone without a word. */
    broker.quiet = true;
    process(70000U);
    TEST_ASSERT_FALSE(cell.data.mqtt);
    TEST_ASSERT_EQUAL_STRING("MQTT_CLOSED ", events);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_mqtt_publish("a", "b", 1U, 0U, false));
    broker.quiet = false;
    ASSERT_OK(cell_mqtt_connect(&config));
}

static void test_no_keep_alive(void)
{
    connect();
    process(600000U);
    TEST_ASSERT_EQUAL_UINT32(0U, broker.count[12]);
    TEST_ASSERT_TRUE(cell.data.mqtt);
}

static void test_the_connection_is_lost(void)
{
    connect();

    /* What came before the end is told. */
    broker_publishes(0U, "a", 0U, "last", 4U);
    fake_close(broker_id());
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("a=last;", told);
    TEST_ASSERT_EQUAL_STRING("MQTT_CLOSED ", events);
    events[0] = '\0';

    ASSERT_OK(cell_mqtt_connect(&config));
    ASSERT_OK(cell_net_close());
    process(100U);
    TEST_ASSERT_FALSE(cell.data.mqtt);
    TEST_ASSERT_NOT_NULL(strstr(events, "MQTT_CLOSED "));
}

static void reconnect(cell_event_t event)
{
    if (event == CELL_EVENT_MQTT_CLOSED)
    {
        ASSERT_OK(cell_mqtt_connect(&config));
        ASSERT_OK(cell_mqtt_subscribe("a", 0U));
    }
}

/* What an application does, right in the event. */
static void test_connect_from_the_event(void)
{
    connect();
    in_event = reconnect;
    fake_close(broker_id());
    process(1000U);
    TEST_ASSERT_TRUE(cell.data.mqtt);
    TEST_ASSERT_EQUAL_STRING("MQTT_CLOSED ", events);
    broker_publishes(0U, "a", 0U, "b", 1U);
    process(1000U);
    TEST_ASSERT_EQUAL_STRING("a=b;", told);
}

static void test_null_arguments(void)
{
    memset(&config, 0, sizeof(config));
    ASSERT_STOPS(cell_mqtt_connect(NULL));
    config.id = "dev1";
    ASSERT_STOPS(cell_mqtt_connect(&config));
    config.id   = NULL;
    config.host = "example.com";
    ASSERT_STOPS(cell_mqtt_connect(&config));
    ASSERT_STOPS(cell_mqtt_publish(NULL, "a", 1U, 0U, false));
    ASSERT_STOPS(cell_mqtt_subscribe(NULL, 0U));
    ASSERT_STOPS(cell_mqtt_unsubscribe(NULL));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_mqtt(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_connect);
    RUN_TEST(test_connect_with_everything);
    RUN_TEST(test_connect_encrypted);
    RUN_TEST(test_connect_that_fails);
    RUN_TEST(test_publish);
    RUN_TEST(test_publish_without_an_answer);
    RUN_TEST(test_subscribe);
    RUN_TEST(test_messages);
    RUN_TEST(test_messages_in_pieces);
    RUN_TEST(test_messages_of_every_size);
    RUN_TEST(test_what_is_left_out);
    RUN_TEST(test_connect_after_a_break);
    RUN_TEST(test_messages_while_a_call_waits);
    RUN_TEST(test_calls_from_the_callback);
    RUN_TEST(test_keep_alive);
    RUN_TEST(test_no_keep_alive);
    RUN_TEST(test_the_connection_is_lost);
    RUN_TEST(test_connect_from_the_event);
}

#endif /* CELL_USE_MQTT */
