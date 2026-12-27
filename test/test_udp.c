/**
 * @file        test_udp.c
 * @brief       Packets over UDP.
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

#if (CELL_USE_UDP != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define OPEN    (IS_SIM800 ? "AT+CIPSTART=*" : IS_SIM7600 ? "AT+CIPOPEN=*" : "AT+QIOPEN=*")
#define SEND    (IS_QUECTEL ? "AT+QISEND=*" : "AT+CIPSEND=*")
#define CLOSE   (IS_QUECTEL ? "AT+QICLOSE=*" : "AT+CIPCLOSE=*")

#define PACKETS 8U

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* The packets that came to the servers: how long, and over which connection. */
static size_t   packet_len[PACKETS];
static uint32_t packet_id[PACKETS];
static uint32_t packets;

static uint8_t bytes[1500];
static uint8_t back[1500];

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

static uint8_t open_to(const char *host, uint16_t port)
{
    uint8_t id = 0xFFU;

    ASSERT_OK(cell_udp_open(&id, host, port));
    TEST_ASSERT_TRUE(id < CELL_TCP_COUNT);
    TEST_ASSERT_TRUE(fake.connections[id].open);
    TEST_ASSERT_TRUE(fake.connections[id].udp);

    return id;
}

static void count_packet(uint32_t id, const uint8_t *data, size_t len)
{
    (void)data;
    TEST_ASSERT_TRUE(packets < PACKETS);
    packet_id[packets]  = id;
    packet_len[packets] = len;
    packets++;
}

static void answer(uint32_t id, const uint8_t *data, size_t len)
{
    (void)data;
    (void)len;
    fake_send(id, "pong\0\r\nOK\r\n", 11U);
}

/* The server that gets the packets of a connection. */
static void assert_to(uint8_t id, const char *host, uint32_t port)
{
    ASSERT_OK(cell_udp_send(id, "hello", 5U));
    TEST_ASSERT_EQUAL_STRING(host, fake.connections[id].host);
    TEST_ASSERT_EQUAL_UINT32(port, fake.connections[id].port);
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_open_and_close(void)
{
    const uint8_t *got;
    size_t        len;
    uint8_t       id;

    start_online();
    id = open_to("example.com", 5683U);
    assert_to(id, IS_SIM7600 ? FAKE_ADDRESS : "example.com", 5683U);
    got = fake_got(&len);
    TEST_ASSERT_EQUAL_UINT32(5U, len);
    TEST_ASSERT_EQUAL_MEMORY("hello", got, 5U);

    ASSERT_OK(cell_udp_close(id));
    TEST_ASSERT_FALSE(fake.connections[id].open);
    ASSERT_HEARD(1U, CLOSE);
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_close(id));
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send(id, "a", 1U));
}

static void test_open_refuses(void)
{
    uint8_t id;

    ASSERT_ERR(CELL_ERR_OFF, cell_udp_open(&id, "example.com", 80U));
    start();
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_open(&id, "exam\"ple", 80U));
    ASSERT_ERR(CELL_ERR_NETWORK, cell_udp_open(&id, "example.com", 80U));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_open_that_is_refused(void)
{
    uint8_t id;

    start_online();
    fake.refuse = 5U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_udp_open(&id, "example.com", 80U));
    TEST_ASSERT_EQUAL_UINT16(IS_SIM800 ? 0U : 5U, cell.data.error);

    /* Its number is free again. */
    fake.refuse = 0U;

    for (uint32_t i = 0U; i < CELL_TCP_COUNT; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(i, open_to("example.com", 80U));
    }

    ASSERT_ERR(CELL_ERR_BUSY, cell_udp_open(&id, "example.com", 80U));
}

static void test_open_that_never_ends(void)
{
    uint8_t  id;
    uint32_t began;

    start_online();
    fake_rule(OPEN, LINE("OK"));
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_udp_open(&id, "example.com", 80U));
    TEST_ASSERT_UINT32_WITHIN(2000U, 160000U, fake_now() - began);
    ASSERT_HEARD(1U, CLOSE);
    TEST_ASSERT_EQUAL_UINT8(0U, open_to("example.com", 80U));
}

/* What goes in together goes out together. */
static void test_a_send_is_a_packet(void)
{
    const uint8_t *got;
    size_t        len;
    uint8_t       id;

    for (uint32_t i = 0U; i < sizeof(bytes); i++)
    {
        bytes[i] = (uint8_t)(i * 7U);
    }

    packets = 0U;
    start_online();
    id = open_to("example.com", 80U);
    fake_set_server(count_packet);
    ASSERT_OK(cell_udp_send(id, bytes, 1U));
    ASSERT_OK(cell_udp_send(id, &bytes[1], 1460U));
    TEST_ASSERT_EQUAL_UINT32(2U, packets);
    TEST_ASSERT_EQUAL_UINT32(1U, packet_len[0]);
    TEST_ASSERT_EQUAL_UINT32(1460U, packet_len[1]);
    got = fake_got(&len);
    TEST_ASSERT_EQUAL_UINT32(1461U, len);
    TEST_ASSERT_EQUAL_MEMORY(bytes, got, 1461U);

    /* One that would not go as one does not go. */
    fake_forget();
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send(id, bytes, 1461U));
    ASSERT_ERR(CELL_ERR_INVALID, cell_udp_send(id, bytes, 0U));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_receive(void)
{
    uint8_t  id;
    uint16_t len;
    uint32_t began;

    start_online();
    id = open_to("example.com", 80U);
    fake_set_server(answer);
    ASSERT_OK(cell_udp_send(id, "ping", 4U));
    ASSERT_OK(cell_udp_receive(id, back, sizeof(back), &len, 5000U));
    TEST_ASSERT_EQUAL_UINT16(11U, len);
    TEST_ASSERT_EQUAL_MEMORY("pong\0\r\nOK\r\n", back, 11U);

    /* None came, or it got lost on the way. */
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_udp_receive(id, back, sizeof(back), &len, 3000U));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    TEST_ASSERT_UINT32_WITHIN(30U, 3000U, fake_now() - began);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_udp_receive(id, back, sizeof(back), &len, 0U));
}

/* Each has its own server, TCP between them too. */
static void test_several_at_once(void)
{
    uint8_t  first;
    uint8_t  tcp;
    uint8_t  second;
    uint16_t len;

    packets = 0U;
    start_online();
    first = open_to("10.0.0.1", 1000U);
    ASSERT_OK(cell_tcp_open(&tcp, "example.com", 2000U, false));
    second = open_to("10.0.0.2", 3000U);
    TEST_ASSERT_FALSE(fake.connections[tcp].udp);

    fake_set_server(count_packet);
    assert_to(second, "10.0.0.2", 3000U);
    assert_to(first, "10.0.0.1", 1000U);
    ASSERT_OK(cell_tcp_send(tcp, "a", 1U));
    TEST_ASSERT_EQUAL_UINT32(3U, packets);
    TEST_ASSERT_EQUAL_UINT32(second, packet_id[0]);
    TEST_ASSERT_EQUAL_UINT32(first, packet_id[1]);
    TEST_ASSERT_EQUAL_UINT32(tcp, packet_id[2]);

    fake_send(second, "two", 3U);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_udp_receive(first, back, sizeof(back), &len, 1000U));
    ASSERT_OK(cell_udp_receive(second, back, sizeof(back), &len, 1000U));
    TEST_ASSERT_EQUAL_MEMORY("two", back, 3U);

    /* The number of one is good for the other afterwards. */
    ASSERT_OK(cell_udp_close(first));
    ASSERT_OK(cell_tcp_close(tcp));
    ASSERT_OK(cell_tcp_open(&tcp, "example.com", 2000U, false));
    TEST_ASSERT_EQUAL_UINT8(first, tcp);
    ASSERT_OK(cell_tcp_send(tcp, "a", 1U));
    (void)open_to("10.0.0.3", 1000U);
}

static void test_the_internet_is_gone(void)
{
    uint8_t  id;
    uint16_t len;

    start_online();
    id = open_to("example.com", 80U);
    ASSERT_OK(cell_net_close());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_udp_send(id, "a", 1U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_udp_receive(id, back, sizeof(back), &len, 10000U));
    ASSERT_OK(cell_udp_close(id));
}

#if IS_SIM7600
/* A packet of these needs an address, so a name is asked for first. */
static void test_names_and_addresses(void)
{
    char host[64];

    start_online();
    assert_to(open_to("255.255.255.255", 65535U), "255.255.255.255", 65535U);
    ASSERT_HEARD(0U, "AT+CDNSGIP=*");
    assert_to(open_to("1.pool.ntp.org", 123U), FAKE_ADDRESS, 123U);
    ASSERT_HEARD(1U, "AT+CDNSGIP=\"1.pool.ntp.org\"");

    /* A long one. */
    memset(host, 'a', sizeof(host));
    host[63] = '\0';
    assert_to(open_to(host, 9U), FAKE_ADDRESS, 9U);

    /* Too long for an address. */
    assert_to(open_to("1234567890123456", 7U), FAKE_ADDRESS, 7U);
    ASSERT_HEARD(3U, "AT+CDNSGIP=*");
}

static void test_a_name_that_nobody_knows(void)
{
    uint8_t id;

    start_online();
    fake_rule("AT+CDNSGIP=*", LINE("+CDNSGIP: 0,10") LINE("ERROR"));
    ASSERT_ERR(CELL_ERR_REFUSED, cell_udp_open(&id, "nowhere.example", 80U));
    TEST_ASSERT_EQUAL_UINT16(10U, cell.data.error);
    ASSERT_HEARD(0U, OPEN);
    TEST_ASSERT_EQUAL_UINT8(0U, open_to("example.com", 80U));
}
#endif

static void test_null_arguments(void)
{
    uint8_t  id;
    uint16_t len;

    ASSERT_STOPS(cell_udp_open(NULL, "a", 80U));
    ASSERT_STOPS(cell_udp_open(&id, NULL, 80U));
    ASSERT_STOPS(cell_udp_send(0U, NULL, 1U));
    ASSERT_STOPS(cell_udp_receive(0U, NULL, 1U, &len, 0U));
    ASSERT_STOPS(cell_udp_receive(0U, back, 1U, NULL, 0U));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_udp(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_open_and_close);
    RUN_TEST(test_open_refuses);
    RUN_TEST(test_open_that_is_refused);
    RUN_TEST(test_open_that_never_ends);
    RUN_TEST(test_a_send_is_a_packet);
    RUN_TEST(test_receive);
    RUN_TEST(test_several_at_once);
    RUN_TEST(test_the_internet_is_gone);
#if IS_SIM7600
    RUN_TEST(test_names_and_addresses);
    RUN_TEST(test_a_name_that_nobody_knows);
#endif
}

#endif /* CELL_USE_UDP */
