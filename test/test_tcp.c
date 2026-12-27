/**
 * @file        test_tcp.c
 * @brief       Tests of the connections.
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

#define CERTIFICATE     "-----BEGIN CERTIFICATE-----\nMIIDdzCCAl+gAwIBAgIEAgAAuTAN\n-----END CERTIFICATE-----\n"

/* How many the module has at once. */
#define COUNT           ((IS_SIM7600 && secure) ? 2U : CELL_TCP_COUNT)

/* What each of them has for these. */
#define OPEN            (IS_SIM800 ? "AT+CIPSTART=*" : IS_SIM7600 ? (secure ? "AT+CCHOPEN=*" : "AT+CIPOPEN=*") \
                                   : (secure ? "AT+QSSLOPEN=*" : "AT+QIOPEN=*"))
#define SEND            (IS_SIM800 ? "AT+CIPSEND=*" : IS_SIM7600 ? (secure ? "AT+CCHSEND=*" : "AT+CIPSEND=*") \
                                   : (secure ? "AT+QSSLSEND=*" : "AT+QISEND=*"))
#define CLOSE           (IS_SIM800 ? "AT+CIPCLOSE=*" : IS_SIM7600 ? (secure ? "AT+CCHCLOSE=*" : "AT+CIPCLOSE=*") \
                                   : (secure ? "AT+QSSLCLOSE=*" : "AT+QICLOSE=*"))

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

#if !IS_SIM800
/* What the module is told for TLS. */
static const char *const tls_commands[] =
{
#if IS_SIM7600
    "AT+CCHSET=1,1", "AT+CSSLCFG=\"sslversion\",0,4", "AT+CSSLCFG=\"ignorelocaltime\",0,1",
    "AT+CSSLCFG=\"enableSNI\",0,1", "AT+CCHSSLCFG=0,0",
#else
    "AT+QSSLCFG=\"sslversion\",1,4", "AT+QSSLCFG=\"ciphersuite\",1,0XFFFF",
    "AT+QSSLCFG=\"ignorelocaltime\",1,1", "AT+QSSLCFG=\"sni\",1,1",
#endif
    NULL,
};
#endif

/* Every test runs twice, the second time encrypted. */
static bool secure;

static uint8_t bytes[20000];
static uint8_t back[20000];

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

/* Bytes that look like the lines of a module here and there. */
static void make_bytes(void)
{
    static const char text[] = "\r\nOK\r\nERROR\r\n+CME ERROR: 3\r\n0, CLOSED\r\nSEND OK\r\n> +IPCLOSE: 0,1\r\n";
    uint32_t          seed   = 7U;

    for (uint32_t i = 0U; i < sizeof(bytes); i++)
    {
        seed     = (seed * 1103515245U) + 12345U;
        bytes[i] = ((i % 512U) < (sizeof(text) - 1U)) ? (uint8_t)text[i % 512U] : (uint8_t)(seed >> 16);
    }
}

static uint8_t open_to(uint16_t port)
{
    uint8_t id = 0xFFU;

    ASSERT_OK(cell_tcp_open(&id, "example.com", port, secure));
    TEST_ASSERT_TRUE(id < CELL_TCP_COUNT);

    return id;
}

/* Everything until nothing comes for a second. */
static uint32_t receive_all(uint8_t id, uint16_t size, cell_err_t *end)
{
    uint32_t total = 0U;
    uint16_t len;

    do
    {
        TEST_ASSERT_TRUE((total + size) <= sizeof(back));
        *end   = cell_tcp_receive(id, &back[total], size, &len, 1000U);
        total += len;
        TEST_ASSERT_EQUAL((*end == CELL_ERR_NONE), (len > 0U));
    }
    while (*end == CELL_ERR_NONE);

    return total;
}

/*
 * ****************************************************************************************************
 * Tests that run twice
 * ****************************************************************************************************
*/

static void test_open_and_close(void)
{
    uint8_t  id;
    uint32_t there;

    start_online();
    id    = open_to(443U);
    there = fake_find(443U);
    TEST_ASSERT_TRUE(there < FAKE_CONNECTIONS);
    TEST_ASSERT_EQUAL_STRING("example.com", fake.connections[there].host);
    TEST_ASSERT_EQUAL(secure, fake.connections[there].tls);
    TEST_ASSERT_FALSE(secure && fake.tls_checks);
#if !IS_SIM800
    if (secure)
    {
        assert_told(tls_commands);
    }
#endif

    ASSERT_OK(cell_tcp_close(id));
    TEST_ASSERT_FALSE(fake.connections[there].open);
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_close(id));
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_send(id, "a", 1U));
}

/* The server closes at once, and the module says both in one breath. */
static void test_open_and_closed_at_once(void)
{
    uint8_t  id;
    uint16_t len;

    start_online();
    fake_rule(OPEN, IS_SIM800 ? "\r\nOK\r\n\r\n0, CONNECT OK\r\n\r\n0, CLOSED\r\n"
                    : IS_SIM7600 ? (secure ? "\r\nOK\r\n\r\n+CCHOPEN: 0,0\r\n\r\n+CCH_PEER_CLOSED: 0\r\n"
                                           : "\r\nOK\r\n\r\n+CIPOPEN: 0,0\r\n\r\n+IPCLOSE: 0,1\r\n")
                                 : (secure ? "\r\nOK\r\n\r\n+QSSLOPEN: 0,0\r\n\r\n+QSSLURC: \"closed\",0\r\n"
                                           : "\r\nOK\r\n\r\n+QIOPEN: 0,0\r\n\r\n+QIURC: \"closed\",0\r\n"));
    id = open_to(443U);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(id, back, 10U, &len, 5000U));
    ASSERT_OK(cell_tcp_close(id));
}

static void test_open_refuses(void)
{
    uint8_t id;

    start();
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_open(&id, "exam\"ple", 80U, secure));
    ASSERT_ERR(CELL_ERR_NETWORK, cell_tcp_open(&id, "example.com", 80U, secure));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_open_that_is_refused(void)
{
    uint8_t id;

    start_online();
    fake.refuse = 5U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_tcp_open(&id, "example.com", 80U, secure));
    TEST_ASSERT_EQUAL_UINT16(IS_SIM800 ? 0U : 5U, cell.data.error);
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_send(0U, "a", 1U));

    /* Its number is free again, in the module too. */
    fake.refuse = 0U;

    for (uint32_t i = 0U; i < COUNT; i++)
    {
        (void)open_to((uint16_t)(1000U + i));
    }
}

static void test_open_too_many(void)
{
    uint8_t id;

    start_online();

    for (uint32_t i = 0U; i < COUNT; i++)
    {
        (void)open_to((uint16_t)(1000U + i));
    }

    ASSERT_ERR(CELL_ERR_BUSY, cell_tcp_open(&id, "example.com", 80U, secure));
    ASSERT_OK(cell_tcp_close(1U));
    TEST_ASSERT_EQUAL_UINT8(1U, open_to(80U));
}

static void test_open_that_never_ends(void)
{
    uint8_t  id;
    uint32_t began;

    start_online();
    fake_rule(OPEN, LINE("OK"));
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_open(&id, "example.com", 80U, secure));
    TEST_ASSERT_UINT32_WITHIN(2000U, 160000U, fake_now() - began);

    /* The module may be at it still. */
    ASSERT_HEARD(1U, CLOSE);
    TEST_ASSERT_EQUAL_UINT8(0U, open_to(80U));
}

static void test_send(void)
{
    const uint8_t *got;
    size_t        len;
    uint8_t       id;

    make_bytes();
    start_online();
    id = open_to(80U);
    ASSERT_OK(cell_tcp_send(id, "hello", 5U));
    got = fake_got(&len);
    TEST_ASSERT_EQUAL_UINT32(5U, len);
    TEST_ASSERT_EQUAL_MEMORY("hello", got, 5U);
    ASSERT_OK(cell_tcp_send(id, "", 0U));
    ASSERT_HEARD(1U, SEND);

    /* In pieces that a module takes. */
    ASSERT_OK(cell_tcp_send(id, bytes, 1460U));
    ASSERT_HEARD(2U, SEND);
    ASSERT_OK(cell_tcp_send(id, &bytes[1460], 3000U));
    ASSERT_HEARD(5U, SEND);
    got = fake_got(&len);
    TEST_ASSERT_EQUAL_UINT32(4465U, len);
    TEST_ASSERT_EQUAL_MEMORY(bytes, &got[5], 4460U);
}

static void test_receive(void)
{
    uint8_t    id;
    uint32_t   there;
    cell_err_t end;

    make_bytes();
    start_online();
    id    = open_to(80U);
    there = fake_find(80U);
    TEST_ASSERT_EQUAL_UINT32(0U, receive_all(id, 100U, &end));
    ASSERT_ERR(CELL_ERR_TIMEOUT, end);

    fake_send(there, bytes, 9000U);
    TEST_ASSERT_EQUAL_UINT32(9000U, receive_all(id, 5000U, &end));
    ASSERT_ERR(CELL_ERR_TIMEOUT, end);
    TEST_ASSERT_EQUAL_MEMORY(bytes, back, 9000U);

    /* And one after the other. */
    fake_send(there, bytes, 40U);
    TEST_ASSERT_EQUAL_UINT32(40U, receive_all(id, 1U, &end));
    TEST_ASSERT_EQUAL_MEMORY(bytes, back, 40U);
}

static void test_receive_stays_in_its_room(void)
{
    uint8_t  room[12];
    uint16_t len;
    uint8_t  id;

    make_bytes();
    start_online();
    id = open_to(80U);
    memset(room, 0x5A, sizeof(room));
    fake_send(fake_find(80U), bytes, 30U);
    ASSERT_OK(cell_tcp_receive(id, room, 10U, &len, 1000U));
    TEST_ASSERT_EQUAL_UINT16(10U, len);
    TEST_ASSERT_EQUAL_MEMORY(bytes, room, 10U);
    TEST_ASSERT_EQUAL_HEX8(0x5AU, room[10]);

    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_receive(id, room, 0U, &len, 0U));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    ASSERT_ERR(CELL_ERR_INVALID, cell_tcp_receive(CELL_TCP_COUNT, room, 1U, &len, 0U));
}

static uint32_t send_at;

static void send_later(void)
{
    if ((send_at != 0U) && (fake_now() >= send_at))
    {
        send_at = 0U;
        fake_send(fake_find(80U), "later", 5U);
    }
}

static void test_receive_waits(void)
{
    uint16_t len;
    uint8_t  id;
    uint32_t began;

    start_online();
    id    = open_to(80U);
    began = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_receive(id, back, 100U, &len, 3000U));
    TEST_ASSERT_UINT32_WITHIN(30U, 3000U, fake_now() - began);

    /* Without a time it does not wait, and does not ask the module over and over. */
    fake_forget();
    began = fake_now();

    for (uint32_t i = 0U; i < 50U; i++)
    {
        ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_receive(id, back, 100U, &len, 0U));
    }

    TEST_ASSERT_TRUE((fake_now() - began) < 60U);
    TEST_ASSERT_TRUE(fake_count("*") <= 2U);

    /* It is there as soon as the module says so. */
    send_at       = fake_now() + 700U;
    fake.on_pause = send_later;
    began         = fake_now();
    ASSERT_OK(cell_tcp_receive(id, back, 100U, &len, 10000U));
    TEST_ASSERT_UINT32_WITHIN(60U, 740U, fake_now() - began);
    TEST_ASSERT_EQUAL_UINT16(5U, len);
}

/* The line that says that bytes are there has got lost. */
static void test_receive_what_nobody_told_of(void)
{
    uint16_t len;
    uint8_t  id;
    uint32_t there;
    uint32_t began;

    start_online();
    id    = open_to(80U);
    there = fake_find(80U);
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_receive(id, back, 100U, &len, 1000U));
    fake.connections[there].told = true;
    fake_send(there, "silent", 6U);
    began = fake_now();
    ASSERT_OK(cell_tcp_receive(id, back, 100U, &len, 5000U));
    TEST_ASSERT_TRUE((fake_now() - began) < 700U);
    TEST_ASSERT_EQUAL_UINT16(6U, len);
}

static void test_the_server_closes(void)
{
    uint8_t    id;
    uint32_t   there;
    cell_err_t end;

    make_bytes();
    start_online();
    id    = open_to(80U);
    there = fake_find(80U);
    fake_send(there, bytes, 3000U);
    fake_close(there);
    process(300U);

    /* What came before the end is there. */
    TEST_ASSERT_EQUAL_UINT32(3000U, receive_all(id, 1000U, &end));
    TEST_ASSERT_EQUAL_MEMORY(bytes, back, 3000U);
    ASSERT_ERR(CELL_ERR_CLOSED, end);
    fake_forget();
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_send(id, "a", 1U));
    ASSERT_HEARD(0U, SEND);

    /* Its number stays the user's until this. */
    ASSERT_OK(cell_tcp_close(id));
    TEST_ASSERT_EQUAL_UINT8(id, open_to(81U));
}

static void close_it(uint32_t id, const uint8_t *data, size_t len)
{
    (void)data;
    (void)len;
    fake_close(id);
}

static void test_the_server_closes_while_sending(void)
{
    uint8_t id;

    make_bytes();
    start_online();
    id = open_to(80U);
    fake_set_server(close_it);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_send(id, bytes, 5000U));
    fake_set_server(NULL);
    ASSERT_OK(cell_tcp_close(id));
}

static void test_the_internet_is_gone(void)
{
    uint8_t  id;
    uint16_t len;

    start_online();
    id = open_to(80U);
    ASSERT_OK(cell_net_close());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_send(id, "a", 1U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(id, back, 10U, &len, 10000U));
    fake_forget();
    ASSERT_OK(cell_tcp_close(id));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());

    /* The same when the module goes off. */
    ASSERT_OK(cell_net_open("internet", NULL, NULL));
    id = open_to(80U);
    ASSERT_OK(cell_off());
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_send(id, "a", 1U));
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_receive(id, back, 10U, &len, 10000U));
    ASSERT_OK(cell_tcp_close(id));
}

static void test_two_at_once(void)
{
    uint8_t    first;
    uint8_t    second;
    uint16_t   len;
    uint32_t   began;
    cell_err_t end;

    start_online();
    first  = open_to(80U);
    second = open_to(81U);
    TEST_ASSERT_TRUE(first != second);

    /* The line that says so is for the second one, which is asked at once. */
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_receive(second, back, 10U, &len, 600U));
    fake_send(fake_find(81U), "now", 3U);
    began = fake_now();
    ASSERT_OK(cell_tcp_receive(second, back, 10U, &len, 1000U));
    TEST_ASSERT_TRUE((fake_now() - began) < 100U);

    fake_send(fake_find(81U), "second", 6U);
    fake_send(fake_find(80U), "first", 5U);
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(5U, receive_all(first, 100U, &end));
    TEST_ASSERT_EQUAL_MEMORY("first", back, 5U);
    fake_close(fake_find(80U));
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(0U, receive_all(first, 100U, &end));
    ASSERT_ERR(CELL_ERR_CLOSED, end);
    TEST_ASSERT_EQUAL_UINT32(6U, receive_all(second, 100U, &end));
    TEST_ASSERT_EQUAL_MEMORY("second", back, 6U);
    ASSERT_ERR(CELL_ERR_TIMEOUT, end);
    ASSERT_OK(cell_tcp_close(first));
    ASSERT_OK(cell_tcp_send(second, "a", 1U));
    fake_close(fake_find(81U));
    process(100U);
    TEST_ASSERT_EQUAL_UINT32(0U, receive_all(second, 100U, &end));
    ASSERT_ERR(CELL_ERR_CLOSED, end);
}

static uint32_t close_at;

static void close_first(void)
{
    if ((close_at != 0U) && (fake_now() >= close_at))
    {
        close_at = 0U;
        fake_close(fake_find(80U));
    }
}

/* The end of one comes while another one is on its way. */
static void test_open_while_another_closes(void)
{
    uint8_t    first;
    cell_err_t end;

    start_online();
    first         = open_to(80U);
    fake.net_us   = 1000000U;
    close_at      = fake_now() + 200U;
    fake.on_pause = close_first;
    TEST_ASSERT_EQUAL_UINT8(1U, open_to(81U));
    TEST_ASSERT_EQUAL_UINT32(0U, close_at);
    (void)receive_all(first, 10U, &end);
    ASSERT_ERR(CELL_ERR_CLOSED, end);
}

/* The module stops in the middle of what it has to say. */
static void test_the_module_hangs_while_it_gives(void)
{
    uint8_t  id;
    uint16_t len;

    start_online();
    id = open_to(80U);

    if (IS_SIM7600)
    {
        fake_send(fake_find(80U), "abcdefghij", 10U);
    }
    else
    {
        fake_say(IS_SIM800 ? LINE("+CIPRXGET: 1,0") : secure ? LINE("+QSSLURC: \"recv\",0") : LINE("+QIURC: \"recv\",0"));
    }

    fake_rule(IS_SIM800 ? "AT+CIPRXGET=2,*" : IS_SIM7600 ? (secure ? "AT+CCHRECV=*" : "AT+CIPRXGET=2,*")
                        : (secure ? "AT+QSSLRECV=*" : "AT+QIRD=*"),
              IS_SIM800 ? "\r\n+CIPRXGET: 2,0,10,0\r\nabc"
              : IS_SIM7600 ? (secure ? "\r\nOK\r\n\r\n+CCHRECV: DATA,0,10\r\nabc" : "\r\n+CIPRXGET: 2,0,10,0\r\nabc")
                           : (secure ? "\r\n+QSSLRECV: 10\r\nabc" : "\r\n+QIRD: 10\r\nabc"));
    memset(back, 0x5A, 20U);
    ASSERT_ERR(CELL_ERR_LOST, cell_tcp_receive(id, back, 100U, &len, 1000U));
    TEST_ASSERT_EQUAL_UINT16(0U, len);

    /* What comes later goes nowhere near the user's room. */
    memset(back, 0x5A, 20U);
    fake_say("defghij\r\nOK\r\n");
    fake_say(IS_SIM800 ? "\r\n+CIPRXGET: 2,0,5,0\r\nabcde\r\nOK\r\n"
             : IS_SIM7600 ? (secure ? "\r\n+CCHRECV: DATA,0,5\r\nabcde\r\n" : "\r\n+CIPRXGET: 2,0,5,0\r\nabcde\r\nOK\r\n")
                          : (secure ? "\r\n+QSSLRECV: 5\r\nabcde\r\nOK\r\n" : "\r\n+QIRD: 5\r\nabcde\r\nOK\r\n"));
    process(100U);
    TEST_ASSERT_EACH_EQUAL_HEX8(0x5AU, back, 20U);
}

/*
 * ****************************************************************************************************
 * Tests of what only some of them do
 * ****************************************************************************************************
*/

#if !IS_SIM800
static void full_again(uint32_t id, const uint8_t *data, size_t len)
{
    (void)id;
    (void)data;
    (void)len;
    fake.full = 100U;
}

static void test_a_module_that_is_full(void)
{
    const uint8_t *got;
    size_t        len;
    uint8_t       id;
    uint32_t      began;

    secure = false;
    make_bytes();
    start_online();
    id        = open_to(80U);
    fake.full = 3U;
    ASSERT_OK(cell_tcp_send(id, bytes, 3000U));
    got = fake_got(&len);
    TEST_ASSERT_EQUAL_UINT32(3000U, len);
    TEST_ASSERT_EQUAL_MEMORY(bytes, got, 3000U);
    ASSERT_HEARD(6U, SEND);

    /* For ever. */
    fake.full = UINT32_MAX;
    began     = fake_now();
    fake_forget();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_tcp_send(id, bytes, 10U));
    TEST_ASSERT_UINT32_WITHIN(1000U, 60000U, fake_now() - began);

    /* It is left some time between the tries. */
    TEST_ASSERT_UINT32_WITHIN(20U, 200U, fake_count(SEND));

    /* The time is for one piece, and a slow network may need more for all of them. */
    fake.full = 0U;
    fake_set_server(full_again);
    began = fake_now();
    ASSERT_OK(cell_tcp_send(id, bytes, 4U * 1460U));
    TEST_ASSERT_TRUE((fake_now() - began) > 80000U);
}
#endif

#if IS_SIM7600
static void test_a_module_that_takes_a_part(void)
{
    const uint8_t *got;
    size_t        len;
    uint8_t       id;

    secure = false;
    make_bytes();
    start_online();
    id         = open_to(80U);
    fake.takes = 700U;
    ASSERT_OK(cell_tcp_send(id, bytes, 3000U));
    got = fake_got(&len);
    TEST_ASSERT_EQUAL_UINT32(3000U, len);
    TEST_ASSERT_EQUAL_MEMORY(bytes, got, 3000U);

    /* -1 is for one that is over. */
    fake.send_says = LINE("OK") LINE("+CIPSEND: 0,10,-1");
    ASSERT_ERR(CELL_ERR_CLOSED, cell_tcp_send(id, bytes, 10U));
}
#endif

#if IS_SIM800
static void test_firmware_without_tls(void)
{
    uint8_t id;

    secure            = false;
    fake.firmware_old = true;
    start_online();
    ASSERT_ERR(CELL_ERR_UNSUPPORTED, cell_tcp_open(&id, "example.com", 443U, true));
    (void)open_to(80U);
}

static void test_a_send_that_fails(void)
{
    uint8_t id;

    secure = false;
    start_online();
    id = open_to(80U);
    fake.send_says = LINE("0, SEND FAIL");
    ASSERT_ERR(CELL_ERR_ERROR, cell_tcp_send(id, "a", 1U));
}
#endif

#if IS_SIM7600
/* It says why. */
static void test_a_send_that_fails(void)
{
    uint8_t id;

    secure = true;
    start_online();
    id             = open_to(443U);
    fake.send_says = LINE("OK") LINE("+CCHSEND: 0,9");
    ASSERT_ERR(CELL_ERR_REFUSED, cell_tcp_send(id, "a", 1U));
    TEST_ASSERT_EQUAL_UINT16(9U, cell.data.error);
}
#endif

static void test_trust(void)
{
    static char  longer[10242];
    uint8_t      id;
    fake_file_t  *file;

    secure = true;
    start_online();
    ASSERT_OK(cell_tls_trust(CERTIFICATE));
    file = fake_file(IS_SIM800 ? "cell_ca.crt" : "cell_ca.pem", false);
    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_EQUAL_UINT32(strlen(CERTIFICATE), file->size);
    TEST_ASSERT_EQUAL_MEMORY(CERTIFICATE, file->data, file->size);
    id = open_to(443U);
    TEST_ASSERT_TRUE(fake.tls_checks);
    ASSERT_OK(cell_tcp_close(id));

    /* Another one in its place, then none. */
    ASSERT_OK(cell_tls_trust("-----BEGIN"));
    TEST_ASSERT_EQUAL_UINT32(10U, fake_file(IS_SIM800 ? "cell_ca.crt" : "cell_ca.pem", false)->size);
    ASSERT_OK(cell_tls_trust(NULL));
    (void)open_to(443U);
    TEST_ASSERT_FALSE(fake.tls_checks);

    ASSERT_ERR(CELL_ERR_INVALID, cell_tls_trust(""));
    memset(longer, 'a', sizeof(longer) - 1U);
    memcpy(longer, "-----BEGIN", 10U);
    ASSERT_ERR(CELL_ERR_INVALID, cell_tls_trust(longer));
    longer[10240] = '\0';
    ASSERT_OK(cell_tls_trust(longer));

    /* To check no more needs no module. */
    ASSERT_OK(cell_off());
    ASSERT_ERR(CELL_ERR_OFF, cell_tls_trust(CERTIFICATE));
    ASSERT_OK(cell_tls_trust(NULL));
}

static void test_trust_that_fails(void)
{
    uint8_t id;

    secure = true;
    start_online();
    fake_rule(IS_SIM800 ? "AT+SSLSETCERT=*" : IS_SIM7600 ? "AT+CCERTDOWN=*" : "AT+QFUPL=*",
              IS_SIM800 ? LINE("OK") LINE("+SSLSETCERT: 1") : LINE("ERROR"));
    ASSERT_ERR(IS_SIM800 ? CELL_ERR_REFUSED : CELL_ERR_ERROR, cell_tls_trust(CERTIFICATE));

    /* No connection is better than one that nobody checked. */
#if IS_SIM800
    fake.refuse = 1U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_tcp_open(&id, "example.com", 443U, true));
    TEST_ASSERT_TRUE(fake.tls_checks);
#else
    ASSERT_ERR(CELL_ERR_ERROR, cell_tcp_open(&id, "example.com", 443U, true));
    ASSERT_HEARD(0U, OPEN);
#endif
}

/* The least memory that is allowed holds up too. */
static void test_with_little_memory(void)
{
    uint8_t    id;
    cell_err_t end;

    secure = false;
    ASSERT_OK(cell_init(&fake_uart, memory, CELL_MEMORY_MIN));
    make_bytes();
    start_online();
    id = open_to(80U);
    fake_send(fake_find(80U), bytes, 5000U);
    TEST_ASSERT_EQUAL_UINT32(5000U, receive_all(id, 1460U, &end));
    TEST_ASSERT_EQUAL_MEMORY(bytes, back, 5000U);
}

static void test_null_arguments(void)
{
    uint8_t  id;
    uint16_t len;

    ASSERT_STOPS(cell_tcp_open(NULL, "a", 80U, false));
    ASSERT_STOPS(cell_tcp_open(&id, NULL, 80U, false));
    ASSERT_STOPS(cell_tcp_send(0U, NULL, 1U));
    ASSERT_STOPS(cell_tcp_receive(0U, NULL, 1U, &len, 0U));
    ASSERT_STOPS(cell_tcp_receive(0U, back, 1U, NULL, 0U));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_tcp(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);

    for (uint32_t i = 0U; i < 2U; i++)
    {
        secure = (i == 1U);
        RUN_TEST(test_open_and_close);
        RUN_TEST(test_open_and_closed_at_once);
        RUN_TEST(test_open_refuses);
        RUN_TEST(test_open_that_is_refused);
        RUN_TEST(test_open_too_many);
        RUN_TEST(test_open_that_never_ends);
        RUN_TEST(test_send);
        RUN_TEST(test_receive);
        RUN_TEST(test_receive_stays_in_its_room);
        RUN_TEST(test_receive_waits);
        RUN_TEST(test_receive_what_nobody_told_of);
        RUN_TEST(test_the_server_closes);
        RUN_TEST(test_the_server_closes_while_sending);
        RUN_TEST(test_the_internet_is_gone);
        RUN_TEST(test_two_at_once);
        RUN_TEST(test_open_while_another_closes);
        RUN_TEST(test_the_module_hangs_while_it_gives);
    }

#if IS_SIM800
    RUN_TEST(test_firmware_without_tls);
    RUN_TEST(test_a_send_that_fails);
#else
    RUN_TEST(test_a_module_that_is_full);
#endif
#if IS_SIM7600
    RUN_TEST(test_a_module_that_takes_a_part);
#endif
#if IS_SIM7600
    RUN_TEST(test_a_send_that_fails);
#endif
    RUN_TEST(test_trust);
    RUN_TEST(test_trust_that_fails);
    RUN_TEST(test_with_little_memory);
}

#endif /* CELL_USE_TCP */
