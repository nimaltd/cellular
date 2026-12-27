/**
 * @file        test_listen.c
 * @brief       Being a server: clients over TCP, and packets from anybody.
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

#if (CELL_USE_TCP != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* What each of them has for these. */
#define LISTEN  (IS_SIM800 ? "AT+CIPSERVER=1,5000" : IS_SIM7600 ? "AT+SERVERSTART=5000,0" \
                           : "AT+QIOPEN=1,11,\"TCP LISTENER\",\"127.0.0.1\",0,5000,0")
#define STOP    (IS_SIM800 ? "AT+CIPSERVER=0" : IS_SIM7600 ? "AT+SERVERSTOP=0" : "AT+QICLOSE=11")
#define CLOSE   (IS_QUECTEL ? "AT+QICLOSE=*" : "AT+CIPCLOSE=*")

/* A module that says no. */
#define REFUSAL (IS_SIM800 ? LINE("+CME ERROR: 3") : IS_SIM7600 ? LINE("+CIPERROR: 9") LINE("ERROR") \
                           : LINE("OK") LINE("+QIOPEN: 11,563"))

/* A SIM800 does not say which port a client comes from. */
#define PORT(port)  (IS_SIM800 ? 0U : (port))

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

static uint8_t  back[1500];
static uint32_t come_at;

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

static void start_listening(void)
{
    start_online();
    ASSERT_OK(cell_tcp_listen(5000U));
    TEST_ASSERT_EQUAL_UINT32(5000U, fake.listens);
}

static uint8_t take_client(const char *address, uint16_t port)
{
    cell_peer_t from;
    uint8_t     id = 0xFFU;

    ASSERT_OK(cell_tcp_accept(&id, &from, 1000U));
    TEST_ASSERT_TRUE(id < CELL_TCP_COUNT);
    TEST_ASSERT_EQUAL_STRING(address, from.address);
    TEST_ASSERT_EQUAL_UINT16(port, from.port);

    return id;
}

/* What is sent at one end comes out at the other. */
static void assert_joined(uint8_t id, uint32_t there)
{
    char          text[8];
    const uint8_t *got;
    size_t        before;
    size_t        after;
    uint16_t      len;

    (void)snprintf(text, sizeof(text), "to %u", (unsigned)there);
    fake_send(there, text, strlen(text));
    ASSERT_OK(cell_tcp_receive(id, back, sizeof(back), &len, 1000U));
    TEST_ASSERT_EQUAL_UINT16(strlen(text), len);
    TEST_ASSERT_EQUAL_MEMORY(text, back, len);

    (void)fake_got(&before);
    ASSERT_OK(cell_tcp_send(id, "back", 4U));
    got = fake_got(&after);
    TEST_ASSERT_EQUAL_UINT32(4U, after - before);
    TEST_ASSERT_EQUAL_MEMORY("back", &got[before], 4U);
}

static void come_later(void)
{
    if ((come_at != 0U) && (fake_now() >= come_at))
    {
        come_at = 0U;
        (void)fake_client("10.76.40.73", 57202U);
    }
}

/*
 * ****************************************************************************************************
 * Tests of clients
 * ****************************************************************************************************
*/

static void test_a_client(void)
{
    uint8_t  id;
    uint16_t len;
    uint32_t there;

    start_listening();
    there = fake_client("255.255.255.255", 65535U);
    id    = take_client("255.255.255.255", PORT(65535U));
    assert_joined(id, there);

    /* It is one like those you open yourself. */
    fake_send(there, "bye", 3U);
    fake_close(there);
    ASSERT_OK(cell_tcp_receive(id, back, sizeof(back), &len, 1000U));
    TEST_ASSERT_EQUAL_MEMORY("bye", back, 3U);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(id, back, sizeof(back), &len, 1000U));
    ASSERT_OK(cell_tcp_close(id));
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_send(id, "a", 1U));

    /* Closed from this side. */
    there = fake_client("10.0.0.1", 1U);
    ASSERT_OK(cell_tcp_accept(&id, NULL, 1000U));
    ASSERT_OK(cell_tcp_close(id));
    TEST_ASSERT_FALSE(fake.connections[there].open);
}

static void test_accept_waits(void)
{
    uint8_t  id;
    uint32_t began;

    start_listening();
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_accept(&id, NULL, 3000U));
    TEST_ASSERT_UINT32_WITHIN(30U, 3000U, fake_now() - began);

    /* Without a time it does not, and it never asks the module. */
    fake_forget();
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_accept(&id, NULL, 0U));
    TEST_ASSERT_TRUE((fake_now() - began) < 3U);
    TEST_ASSERT_EQUAL_STRING("", fake_heard());

    /* It is there as soon as the module says so. */
    come_at       = fake_now() + 700U;
    fake.on_pause = come_later;
    began         = fake_now();
    ASSERT_OK(cell_tcp_accept(&id, NULL, 10000U));
    TEST_ASSERT_UINT32_WITHIN(60U, 720U, fake_now() - began);
}

/* It said what it had to say while nobody looked. */
static void test_a_client_in_a_hurry(void)
{
    uint8_t  id;
    uint16_t len;
    uint32_t there;

    start_listening();
    there = fake_client("10.76.40.73", 57202U);
    fake_send(there, "quick", 5U);
    fake_close(there);
    process(100U);
    id = take_client("10.76.40.73", PORT(57202U));
    ASSERT_OK(cell_tcp_receive(id, back, sizeof(back), &len, 0U));
    TEST_ASSERT_EQUAL_UINT16(5U, len);
    TEST_ASSERT_EQUAL_MEMORY("quick", back, 5U);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(id, back, sizeof(back), &len, 10000U));
    ASSERT_OK(cell_tcp_close(id));

    /* Its number is free again, and the next one with it is not closed. */
    there = fake_client("10.76.40.74", 57203U);
    fake_send(there, "first", 5U);
    process(100U);
    id = take_client("10.76.40.74", PORT(57203U));
    ASSERT_OK(cell_tcp_receive(id, back, sizeof(back), &len, 0U));
    TEST_ASSERT_EQUAL_MEMORY("first", back, 5U);
    assert_joined(id, there);
}

/* A line that got broken on its way is no client, and nothing is written for it. */
static void test_a_number_that_cannot_be(void)
{
    static const char *const lines[] =
    {
#if IS_SIM800
        LINE("6, REMOTE IP: 10.0.0.1"), LINE("4000000, REMOTE IP: 10.0.0.1"),
#elif IS_SIM7600
        LINE("+CLIENT: 10,0,10.0.0.1:1001"), LINE("+CLIENT:"), LINE("+CLIENT: 4000000,0,10.0.0.1:1001"),
#else
        LINE("+QIURC: \"incoming\",11,11,\"10.0.0.1\",1001"), LINE("+QIURC: \"incoming\",,11"),
        LINE("+QIURC: \"incoming full\""),
#endif
        NULL,
    };
    uint8_t id;

    start_listening();

    for (uint32_t i = 0U; lines[i] != NULL; i++)
    {
        fake_say(lines[i]);
        ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_accept(&id, NULL, 100U));
    }

    TEST_ASSERT_EQUAL_UINT16(5000U, cell.priv.listen);
}

static void test_listen_refuses(void)
{
    uint8_t id;

    ASSERT_ERR(CELL_ERR_OFF, cell_tcp_listen(5000U));
    ASSERT_ERR(CELL_ERR_OFF, cell_tcp_accept(&id, NULL, 1000U));
    start();
    ASSERT_ERR(CELL_ERR_NETWORK, cell_tcp_listen(5000U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_accept(&id, NULL, 1000U));
    ASSERT_OK(cell_tcp_listen(0U));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());

    ASSERT_OK(cell_net_open("internet", NULL, NULL));
    ASSERT_OK(cell_tcp_listen(5000U));
    ASSERT_ERR(CELL_ERR_BUSY, cell_tcp_listen(5001U));
    fake.lock_answer = OSAL_ERR_TIMEOUT;
    ASSERT_ERR(CELL_ERR_MUTEX, cell_tcp_listen(0U));
    ASSERT_ERR(CELL_ERR_MUTEX, cell_tcp_accept(&id, NULL, 1000U));
    fake.lock_answer = OSAL_ERR_NONE;
    ASSERT_ERR(CELL_ERR_BUSY, cell_tcp_listen(5000U));
    TEST_ASSERT_EQUAL_UINT32(5000U, fake.listens);
}

static void test_the_module_does_not_listen(void)
{
    uint8_t id;

    start_online();
    fake_rule(LISTEN, REFUSAL);
    ASSERT_ERR(IS_SIM800 ? CELL_ERR_ERROR : CELL_ERR_REFUSED, cell_tcp_listen(5000U));
    TEST_ASSERT_EQUAL_UINT16(IS_SIM800 ? 3U : IS_SIM7600 ? 9U : 563U, cell.data.error);
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_accept(&id, NULL, 1000U));

    /* Nothing of it is left. */
    ASSERT_OK(cell_tcp_listen(5000U));
    TEST_ASSERT_EQUAL_UINT32(5000U, fake.listens);
}

/* The numbers in the module are shared, and it gives the clients theirs. */
static void test_clients_and_servers(void)
{
    uint8_t  own;
    uint8_t  other;
    uint8_t  client;
    uint32_t there;
    uint32_t waits;

    start_listening();
    ASSERT_OK(cell_tcp_open(&own, "example.com", 80U, false));
    there = fake_client("10.0.0.1", 1001U);
    waits = fake_client("10.0.0.2", 1002U);
    fake_spend(100U);

    /* This one gets none of those two, taken or not. */
    ASSERT_OK(cell_tcp_open(&other, "example.com", 81U, false));
    client = take_client((there < waits) ? "10.0.0.1" : "10.0.0.2", PORT((there < waits) ? 1001U : 1002U));
    assert_joined(client, (there < waits) ? there : waits);
    client = take_client((there < waits) ? "10.0.0.2" : "10.0.0.1", PORT((there < waits) ? 1002U : 1001U));
    assert_joined(client, (there < waits) ? waits : there);
    assert_joined(own, fake_find(80U));
    assert_joined(other, fake_find(81U));

    ASSERT_OK(cell_tcp_close(own));
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(80U));
    ASSERT_OK(cell_tcp_close(client));
    assert_joined(other, fake_find(81U));
}

/* A client may have the number a connection of ours would have, and that one the number of the next. */
static void test_numbers_that_move_on(void)
{
    uint8_t  own;
    uint8_t  other;
    uint32_t there;

    start_listening();
    there = fake_client("10.0.0.1", 1001U);
    fake_spend(100U);
    ASSERT_OK(cell_tcp_open(&own, "example.com", 80U, false));
    ASSERT_OK(cell_tcp_open(&other, "example.com", 81U, false));
    assert_joined(take_client("10.0.0.1", PORT(1001U)), there);
    assert_joined(own, fake_find(80U));
    assert_joined(other, fake_find(81U));
}

/* All numbers in use, and all connections. */
static void test_too_many(void)
{
    uint8_t  ids[CELL_TCP_COUNT];
    uint8_t  id;
    uint32_t i;

    start_listening();

    for (i = 0U; i < CELL_LINK_COUNT; i++)
    {
        (void)fake_client("10.0.0.1", 1000U + i);
    }

    /* A connection would be free, but no number. */
    fake_spend(100U);
    ASSERT_ERR(CELL_ERR_BUSY, cell_tcp_open(&id, "example.com", 80U, false));

    for (i = 0U; i < CELL_TCP_COUNT; i++)
    {
        ASSERT_OK(cell_tcp_accept(&ids[i], NULL, 0U));
        TEST_ASSERT_EQUAL_UINT8(i, ids[i]);
    }

#if IS_SIM800
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_accept(&id, NULL, 0U));
#else
    /* The next one goes on waiting. */
    ASSERT_ERR(CELL_ERR_BUSY, cell_tcp_accept(&id, NULL, 60000U));
    ASSERT_ERR(CELL_ERR_BUSY, cell_tcp_listen(0U));
    ASSERT_OK(cell_tcp_close(ids[3]));
    ASSERT_OK(cell_tcp_accept(&id, NULL, 0U));
    TEST_ASSERT_EQUAL_UINT8(ids[3], id);
#endif
}

#if !IS_QUECTEL
/* These two give a number away again as soon as its connection is over. */
static void test_a_number_that_is_used_again(void)
{
    uint8_t  old;
    uint8_t  id;
    uint16_t len;
    uint32_t there;

    start_listening();
    there = fake_client("10.0.0.1", 1001U);
    old   = take_client("10.0.0.1", PORT(1001U));
    fake_close(there);
    TEST_ASSERT_EQUAL_UINT32(there, fake_client("10.0.0.2", 1002U));
    id = take_client("10.0.0.2", PORT(1002U));
    fake_send(there, "new", 3U);

    /* The old one neither gets that nor closes the new one. */
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(old, back, sizeof(back), &len, 1000U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_send(old, "a", 1U));
    fake_forget();
    ASSERT_OK(cell_tcp_close(old));
    ASSERT_HEARD(0U, CLOSE);
    ASSERT_OK(cell_tcp_receive(id, back, sizeof(back), &len, 1000U));
    TEST_ASSERT_EQUAL_MEMORY("new", back, 3U);
    assert_joined(id, there);

    /* The same with bytes that nobody read, and when nobody heard of the end of it. */
    fake_send(there, "old", 3U);
    process(100U);
    fake.connections[there].open = false;
    TEST_ASSERT_EQUAL_UINT32(there, fake_client("10.0.0.3", 1003U));
    process(100U);
    fake_forget();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(id, back, sizeof(back), &len, 1000U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_send(id, "a", 1U));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    assert_joined(take_client("10.0.0.3", PORT(1003U)), there);
}
#endif

#if !IS_SIM800
/* Encrypted ones are counted apart. What the module says of a client with the same number is not for
   them. */
static void test_the_number_of_an_encrypted_one(void)
{
    uint8_t  id;
    uint16_t len;

    start_listening();
    ASSERT_OK(cell_tcp_open(&id, "example.com", 443U, true));
    fake_say(IS_QUECTEL ? LINE("+QIURC: \"closed\",0") : LINE("+IPCLOSE: 0,1"));
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_receive(id, back, sizeof(back), &len, 100U));
    assert_joined(id, fake_find(443U));
    ASSERT_OK(cell_tcp_close(id));
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(443U));
}
#endif

static void test_the_internet_was_gone(void)
{
    uint8_t  id;
    uint8_t  client;
    uint16_t len;
    uint32_t there;

    start_listening();
    (void)fake_client("10.0.0.1", 1001U);
    client = take_client("10.0.0.1", PORT(1001U));
    (void)fake_client("10.0.0.2", 1002U);
    fake_spend(100U);
    ASSERT_OK(cell_net_close());
    ASSERT_ERR(CELL_ERR_NETWORK, cell_tcp_accept(&id, NULL, 1000U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(client, back, sizeof(back), &len, 1000U));
    ASSERT_OK(cell_tcp_close(client));

    /* They can come again, and those from before are gone. */
    ASSERT_OK(cell_net_open("internet", NULL, NULL));
    TEST_ASSERT_EQUAL_UINT32(5000U, fake.listens);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_accept(&id, NULL, 1000U));
    there = fake_client("10.0.0.3", 1003U);
    assert_joined(take_client("10.0.0.3", PORT(1003U)), there);

    /* Told once, it stays so also when the module does not want to at first. */
    ASSERT_OK(cell_net_close());
    fake_rule(LISTEN, REFUSAL);
    ASSERT_OK(cell_net_open("internet", NULL, NULL));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.listens);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_accept(&id, NULL, 0U));
    TEST_ASSERT_EQUAL_UINT32(5000U, fake.listens);

    /* And not once it was told to stop. */
    ASSERT_OK(cell_net_close());
    ASSERT_OK(cell_tcp_listen(0U));
    ASSERT_OK(cell_net_open("internet", NULL, NULL));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.listens);
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_accept(&id, NULL, 0U));
}

static void test_stop(void)
{
    uint8_t  id;
    uint8_t  own;
    uint32_t there;
    uint32_t waits;

    start_listening();
    ASSERT_OK(cell_tcp_open(&own, "example.com", 80U, false));
    there = fake_client("10.0.0.1", 1001U);
    ASSERT_OK(cell_tcp_accept(&id, NULL, 1000U));
    waits = fake_client("10.0.0.2", 1002U);
    fake_spend(100U);

#if IS_SIM7600
    /* These do not stop before the last client is gone. */
    ASSERT_ERR(CELL_ERR_REFUSED, cell_tcp_listen(0U));
    TEST_ASSERT_EQUAL_UINT16(4U, cell.data.error);
    TEST_ASSERT_EQUAL_UINT32(5000U, fake.listens);
    TEST_ASSERT_FALSE(fake.connections[waits].open);
    assert_joined(id, there);
    waits = fake_client("10.0.0.2", 1002U);
    fake_spend(100U);
#endif

    ASSERT_OK(cell_tcp_close(id));
    TEST_ASSERT_FALSE(fake.connections[there].open);
    ASSERT_OK(cell_tcp_listen(0U));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.listens);
    TEST_ASSERT_FALSE(fake.connections[waits].open);
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_accept(&id, NULL, 1000U));
    assert_joined(own, fake_find(80U));

    /* Twice is no more than once, and it can begin again. */
    fake_forget();
    ASSERT_OK(cell_tcp_listen(0U));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    ASSERT_OK(cell_tcp_close(own));
    ASSERT_OK(cell_tcp_listen(5001U));
    TEST_ASSERT_EQUAL_UINT32(5001U, fake.listens);

    /* Those that were turned away have left no connection in use. */
    for (uint32_t i = 0U; i < CELL_TCP_COUNT; i++)
    {
        ASSERT_OK(cell_tcp_open(&id, "example.com", 80U, false));
    }
}

/* A module that does not say yes to the end is still one that listens. */
static void test_a_stop_that_fails(void)
{
    uint8_t id;

    start_listening();
    fake_rule(STOP, LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_ERROR, cell_tcp_listen(0U));
    (void)fake_client("10.0.0.1", 1001U);
    ASSERT_OK(cell_tcp_accept(&id, NULL, 1000U));
    ASSERT_OK(cell_tcp_close(id));
    ASSERT_OK(cell_tcp_listen(0U));
    TEST_ASSERT_EQUAL_UINT32(0U, fake.listens);
}

#if (CELL_USE_UDP != 0)
/*
 * ****************************************************************************************************
 * Tests of packets
 * ****************************************************************************************************
*/

/* These two do not say who sent a packet. */
#define NAMELESS    IS_SIM7600

static uint8_t start_getting(uint16_t port)
{
    uint8_t id = 0xFFU;

    start_online();
    ASSERT_OK(cell_udp_listen(&id, port));
    TEST_ASSERT_TRUE(id < CELL_TCP_COUNT);

    return id;
}

/* A packet comes, and shows who sent it. */
static cell_peer_t assert_packet(uint8_t id, const char *address, uint16_t port, const char *text)
{
    cell_peer_t from;
    uint16_t    len;

    memset(&from, 'x', sizeof(from));
    ASSERT_OK(cell_udp_receive_from(id, &from, back, sizeof(back), &len, 1000U));
    TEST_ASSERT_EQUAL_UINT16(strlen(text), len);
    TEST_ASSERT_EQUAL_MEMORY(text, back, len);
    TEST_ASSERT_EQUAL_STRING(NAMELESS ? "" : address, from.address);
    TEST_ASSERT_EQUAL_UINT16(NAMELESS ? 0U : port, from.port);

    return from;
}

static void test_packets_from_anybody(void)
{
    static const cell_peer_t second = {"10.0.0.2", 7002U};
    const uint8_t            *got;
    cell_peer_t              from;
    size_t                   size;
    uint16_t                 len;
    uint8_t                  id = start_getting(5683U);

    fake_packet(5683U, "255.255.255.255", 65535U, "one\r\nOK\r\n", 9U);
    from = assert_packet(id, "255.255.255.255", 65535U, "one\r\nOK\r\n");
    fake_packet(5683U, "10.0.0.2", 7002U, "two", 3U);
    (void)assert_packet(id, "10.0.0.2", 7002U, "two");

    /* None came, and nobody sent it. */
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_udp_receive_from(id, &from, back, sizeof(back), &len, 100U));
    TEST_ASSERT_EQUAL_STRING("", from.address);
    TEST_ASSERT_EQUAL_UINT16(0U, from.port);
    TEST_ASSERT_EQUAL_UINT16(0U, len);

    /* An answer goes to one of them, and the next to another. */
    ASSERT_OK(cell_udp_send_to(id, &second, "answer", 6U));
    TEST_ASSERT_EQUAL_STRING("10.0.0.2", fake.connections[id].host);
    TEST_ASSERT_EQUAL_UINT32(7002U, fake.connections[id].port);
    (void)strcpy(from.address, "255.255.255.255");
    from.port = 65535U;
    ASSERT_OK(cell_udp_send_to(id, &from, "more", 4U));
    TEST_ASSERT_EQUAL_STRING("255.255.255.255", fake.connections[id].host);
    TEST_ASSERT_EQUAL_UINT32(65535U, fake.connections[id].port);
    got = fake_got(&size);
    TEST_ASSERT_EQUAL_UINT32(10U, size);
    TEST_ASSERT_EQUAL_MEMORY("answermore", got, 10U);

    /* Without asking who it was. */
    fake_packet(5683U, "10.0.0.2", 7002U, "plain", 5U);
    ASSERT_OK(cell_udp_receive(id, back, sizeof(back), &len, 1000U));
    TEST_ASSERT_EQUAL_MEMORY("plain", back, 5U);
    ASSERT_OK(cell_udp_close(id));
    TEST_ASSERT_FALSE(fake.connections[id].open);
}

#if !NAMELESS
/* Two that wait stay two. */
static void test_packets_stay_apart(void)
{
    uint8_t id = start_getting(5683U);

    fake_packet(5683U, "10.0.0.1", 7001U, "one", 3U);
    fake_packet(5683U, "10.0.0.2", 7002U, "second", 6U);
    fake_packet(5683U, "10.0.0.1", 7001U, "3", 1U);
    (void)assert_packet(id, "10.0.0.1", 7001U, "one");
    (void)assert_packet(id, "10.0.0.2", 7002U, "second");
    (void)assert_packet(id, "10.0.0.1", 7001U, "3");
}
#endif

/* Nothing is written behind the room there is. */
static void test_a_packet_longer_than_its_room(void)
{
    uint8_t     room[6] = {0x5AU, 0x5AU, 0x5AU, 0x5AU, 0x5AU, 0x5AU};
    cell_peer_t from;
    uint16_t    len;
    uint8_t     id = start_getting(5683U);

    fake_packet(5683U, "10.0.0.1", 7001U, "123456789", 9U);
    ASSERT_OK(cell_udp_receive_from(id, &from, room, 5U, &len, 1000U));
    TEST_ASSERT_EQUAL_UINT16(5U, len);
    TEST_ASSERT_EQUAL_MEMORY("12345", room, 5U);
    TEST_ASSERT_EQUAL_HEX8(0x5AU, room[5]);

    /* A Quectel gives the whole of it at once, and what had no room is lost. */
    if (IS_QUECTEL)
    {
        ASSERT_ERR(CELL_ERR_TIMEOUT, cell_udp_receive(id, room, 5U, &len, 1000U));
    }
    else
    {
        (void)assert_packet(id, "10.0.0.1", 7001U, "6789");
    }
}

static void test_who_can_send_where(void)
{
    static const cell_peer_t good = {"10.0.0.1", 7001U};
    static const cell_peer_t bad[] =
    {
        {"example.com", 7001U}, {"", 7001U}, {"10.0.0.1", 0U}, {"10.0.0.1\"", 7001U},
    };
    uint8_t id    = start_getting(5683U);
    uint8_t plain = 0U;

    ASSERT_OK(cell_udp_open(&plain, "10.0.0.9", 9U));
    fake_forget();
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send(id, "a", 1U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send_to(plain, &good, "a", 1U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send_to(CELL_TCP_COUNT, &good, "a", 1U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send_to(id, &good, back, 0U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send_to(id, &good, back, 1461U));

    for (uint32_t i = 0U; i < 4U; i++)
    {
        ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send_to(id, &bad[i], "a", 1U));
    }

    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    ASSERT_OK(cell_udp_send_to(id, &good, back, 1460U));
}

static void test_getting_refuses(void)
{
    uint8_t id;

    ASSERT_ERR(CELL_ERR_OFF, cell_udp_listen(&id, 5683U));
    start();
    ASSERT_ERR(CELL_ERR_NETWORK, cell_udp_listen(&id, 5683U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_listen(&id, 0U));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
    ASSERT_OK(cell_net_open("internet", NULL, NULL));

    for (uint32_t i = 0U; i < CELL_TCP_COUNT; i++)
    {
        ASSERT_OK(cell_udp_listen(&id, (uint16_t)(5000U + i)));
        TEST_ASSERT_EQUAL_UINT8(i, id);
    }

    ASSERT_ERR(CELL_ERR_BUSY, cell_udp_listen(&id, 80U));
}

static void test_getting_that_is_refused(void)
{
    uint8_t id;

    start_online();
    fake.refuse = 5U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_udp_listen(&id, 5683U));
    fake.refuse = 0U;
    ASSERT_OK(cell_udp_listen(&id, 5683U));
    TEST_ASSERT_EQUAL_UINT8(0U, id);
}

/* A number that anybody could send to is one for a single server afterwards. */
static void test_one_server_again(void)
{
    uint8_t id = start_getting(5683U);

    ASSERT_OK(cell_udp_close(id));
    ASSERT_OK(cell_udp_open(&id, "10.0.0.9", 9U));
#if !IS_SIM7600
    TEST_ASSERT_FALSE(fake.connections[id].anybody);
#endif
    TEST_ASSERT_TRUE(fake.connections[id].local != 5683U);
    ASSERT_OK(cell_udp_send(id, "a", 1U));
    TEST_ASSERT_EQUAL_STRING("10.0.0.9", fake.connections[id].host);
}

/* Clients and packets at the same port, as the two have nothing to do with each other. */
static void test_both_at_once(void)
{
    uint8_t  id;
    uint8_t  client;
    uint32_t there;

    start_listening();
    ASSERT_OK(cell_udp_listen(&id, 5000U));
    there  = fake_client("10.0.0.1", 1001U);
    client = take_client("10.0.0.1", PORT(1001U));
    fake_packet(5000U, "10.0.0.2", 7002U, "packet", 6U);
    assert_joined(client, there);
    (void)assert_packet(id, "10.0.0.2", 7002U, "packet");
}

#if IS_SIM800
static void test_firmware_without_modes(void)
{
    uint8_t id;

    fake.firmware_old = true;
    start_online();
    ASSERT_ERR(CELL_ERR_ERROR, cell_udp_listen(&id, 5683U));
    TEST_ASSERT_FALSE(fake.connections[0].open);

    /* It can do this one all the same. */
    ASSERT_OK(cell_udp_open(&id, "10.0.0.9", 9U));
    ASSERT_OK(cell_udp_send(id, "a", 1U));
}
#endif
#endif

static void test_null_arguments(void)
{
#if (CELL_USE_UDP != 0)
    static const cell_peer_t peer = {"10.0.0.1", 7001U};
    cell_peer_t              from;
    uint16_t                 len;
    uint8_t                  id;

    ASSERT_STOPS(cell_udp_listen(NULL, 80U));
    ASSERT_STOPS(cell_udp_send_to(0U, NULL, "a", 1U));
    ASSERT_STOPS(cell_udp_send_to(0U, &peer, NULL, 1U));
    ASSERT_STOPS(cell_udp_receive_from(0U, NULL, &id, 1U, &len, 0U));
    ASSERT_STOPS(cell_udp_receive_from(0U, &from, NULL, 1U, &len, 0U));
    ASSERT_STOPS(cell_udp_receive_from(0U, &from, &id, 1U, NULL, 0U));
#endif
    ASSERT_STOPS(cell_tcp_accept(NULL, NULL, 0U));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_listen(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_a_client);
    RUN_TEST(test_accept_waits);
    RUN_TEST(test_a_client_in_a_hurry);
    RUN_TEST(test_a_number_that_cannot_be);
    RUN_TEST(test_listen_refuses);
    RUN_TEST(test_the_module_does_not_listen);
    RUN_TEST(test_clients_and_servers);
    RUN_TEST(test_numbers_that_move_on);
    RUN_TEST(test_too_many);
#if !IS_QUECTEL
    RUN_TEST(test_a_number_that_is_used_again);
#endif
#if !IS_SIM800
    RUN_TEST(test_the_number_of_an_encrypted_one);
#endif
    RUN_TEST(test_the_internet_was_gone);
    RUN_TEST(test_stop);
    RUN_TEST(test_a_stop_that_fails);
#if (CELL_USE_UDP != 0)
    RUN_TEST(test_packets_from_anybody);
#if !NAMELESS
    RUN_TEST(test_packets_stay_apart);
#endif
    RUN_TEST(test_a_packet_longer_than_its_room);
    RUN_TEST(test_who_can_send_where);
    RUN_TEST(test_getting_refuses);
    RUN_TEST(test_getting_that_is_refused);
    RUN_TEST(test_one_server_again);
    RUN_TEST(test_both_at_once);
#if IS_SIM800
    RUN_TEST(test_firmware_without_modes);
#endif
#endif
}

#endif /* CELL_USE_TCP */
