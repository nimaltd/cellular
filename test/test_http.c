/**
 * @file        test_http.c
 * @brief       Tests of HTTP.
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

#if (CELL_USE_HTTP != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define GET_TIME        "GET /time?zone=3 HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n"
#define OK_5            "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\n"
#define CHUNKED         "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"

/*
 * ****************************************************************************************************
 * The server
 * ****************************************************************************************************
*/

/* What it says once a whole request has come, and what the last one was. */
static const uint8_t *reply;
static size_t        reply_len;
static bool          reply_closes;
static char          request[8000];
static uint8_t       big[20000];

static void serve(uint32_t id, const uint8_t *data, size_t len)
{
    size_t     had  = strlen(request);
    const char *end;
    const char *length;
    unsigned   content = 0U;

    TEST_ASSERT_TRUE((had + len) < sizeof(request));
    memcpy(&request[had], data, len);
    request[had + len] = '\0';

    end    = strstr(request, "\r\n\r\n");
    length = strstr(request, "Content-Length: ");

    if (length != NULL)
    {
        (void)sscanf(length, "Content-Length: %u", &content);
    }

    if ((end != NULL) && (strlen(&end[4]) == content))
    {
        /* In pieces, as they come over a network. */
        for (size_t at = 0U; at < reply_len; at += 1000U)
        {
            fake_send(id, &reply[at], ((reply_len - at) < 1000U) ? (reply_len - at) : 1000U);
        }

        if (reply_closes)
        {
            fake_close(id);
        }
    }
}

static void says(const void *data, size_t len, bool closes)
{
    reply        = data;
    reply_len    = len;
    reply_closes = closes;
    request[0]   = '\0';
}

static void begin(void)
{
    start_online();
    fake_set_server(serve);
    says("", 0U, false);
}

/* A page whose server says this, and what has to come of it. */
static void page(const char *raw, bool closes, cell_err_t err, uint16_t code, const char *content)
{
    char     answer[64];
    uint16_t status = 1U;

    says(raw, strlen(raw), closes);
    ASSERT_ERR(err, cell_http_get("http://example.com/time?zone=3", answer, sizeof(answer), &status));
    TEST_ASSERT_EQUAL_UINT16(code, status);
    TEST_ASSERT_EQUAL_STRING(content, answer);

    /* Whatever happened, the connection is given back. */
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(80U));
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_get(void)
{
    begin();
    page(OK_5 "hello", true, CELL_ERR_NONE, 200U, "hello");
    TEST_ASSERT_EQUAL_STRING(GET_TIME, request);

    /* One that does not close. What it has too much is not for the user. */
    page(OK_5 "hello world", false, CELL_ERR_NONE, 200U, "hello");
    page("HTTP/1.1 404 Not Found\r\nContent-Length: 4\r\n\r\ngone", true, CELL_ERR_NONE, 404U, "gone");
    page("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", false, CELL_ERR_NONE, 200U, "");
}

static void test_the_ways_to_write_a_header(void)
{
    begin();
    page("HTTP/1.0 200\r\nCONTENT-LENGTH:3\r\n\r\nabcdef", false, CELL_ERR_NONE, 200U, "abc");
    page("HTTP/1.1 200 OK\ncontent-length:   3  \n\nabcdef", false, CELL_ERR_NONE, 200U, "abc");
    page("HTTP/1.1 200 OK\r\nX-Content-Length: 1\r\nSet-Cookie: "
         "0123456789012345678901234567890123456789Content-Length: 1\r\nContent-Length: 3\r\n\r\nabcdef",
         false, CELL_ERR_NONE, 200U, "abc");
}

static void test_content_in_chunks(void)
{
    begin();
    page(CHUNKED "5\r\nhello\r\n1;name=x\r\n \r\nA\r\n0123456789\r\n"
         "0\r\nX-Later: 1\r\n\r\n", false, CELL_ERR_NONE, 200U, "hello 0123456789");
    page("HTTP/1.1 200 OK\r\ntransfer-encoding: gzip, chunked\r\n\r\n00b\r\nhello\r\nwor\r" "\r\n0\r\n\r\n", false,
         CELL_ERR_NONE, 200U, "hello\r\nwor\r");
    page(CHUNKED "0\r\n\r\n", false, CELL_ERR_NONE, 200U, "");

    /* The next one may have none. */
    page("HTTP/1.1 204 No Content\r\nTransfer-Encoding: chunked\r\n\r\n", false, CELL_ERR_NONE, 204U, "");

    /* One that is not a length, and an end that is missing. */
    page(CHUNKED "3\r\nabc\r\nxyz\r\n", false, CELL_ERR_REFUSED, 200U,
         "abc");
    page(CHUNKED "3\r\nabc\r\n", true, CELL_ERR_CLOSED, 200U, "abc");
    page(OK_5 "hello", false, CELL_ERR_NONE, 200U, "hello");
}

static void test_content_until_the_server_closes(void)
{
    begin();
    page("HTTP/1.1 200 OK\r\n\r\nhello", true, CELL_ERR_NONE, 200U, "hello");
    page("HTTP/1.1 200 OK\r\n\r\n", true, CELL_ERR_NONE, 200U, "");
}

static void test_answers_without_content(void)
{
    begin();
    page("HTTP/1.1 204 No Content\r\n\r\n", false, CELL_ERR_NONE, 204U, "");
    page("HTTP/1.1 304 Not Modified\r\nContent-Length: 50\r\n\r\n", false, CELL_ERR_NONE, 304U, "");
    page("HTTP/1.1 100 Continue\r\nContent-Length: 9\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nab", false,
         CELL_ERR_NONE, 200U, "ab");
}

static void test_content_that_does_not_come(void)
{
    uint32_t began;

    begin();
    page(OK_5 "he", true, CELL_ERR_CLOSED, 200U, "he");
    page("SSH-2.0-OpenSSH\r\n\r\n", false, CELL_ERR_REFUSED, 0U, "");
    page("HTTP/1.1\r\n\r\n", false, CELL_ERR_REFUSED, 0U, "");
    page("HTTP/1.1 200 OK\r\nContent-Le", true, CELL_ERR_CLOSED, 200U, "");
    page("", true, CELL_ERR_CLOSED, 0U, "");

    began = fake_now();
    page("", false, CELL_ERR_TIMEOUT, 0U, "");
    TEST_ASSERT_UINT32_WITHIN(2000U, 30000U, fake_now() - began);
}

static void test_content_that_does_not_fit(void)
{
    static char large[65537];
    char        answer[6];

    begin();
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_get("http://a", answer, 6U, NULL));
    TEST_ASSERT_EQUAL_STRING("hello", answer);
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_ERR(CELL_ERR_SIZE, cell_http_get("http://a", answer, 5U, NULL));
    TEST_ASSERT_EQUAL_STRING("hell", answer);

    /* The same without a length. */
    says("HTTP/1.1 200 OK\r\n\r\nhello", 24U, true);
    ASSERT_OK(cell_http_get("http://a", answer, 6U, NULL));
    TEST_ASSERT_EQUAL_STRING("hello", answer);
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_get("http://a", NULL, 0U, NULL));
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_get("http://a", NULL, 5U, NULL));
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_get("http://a", answer, 0U, NULL));
    TEST_ASSERT_EQUAL_STRING("hello", answer);
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_ERR(CELL_ERR_SIZE, cell_http_get("http://a", answer, 1U, NULL));
    TEST_ASSERT_EQUAL_STRING("", answer);

    /* More room than one read can take. */
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_get("http://a", large, sizeof(large), NULL));
    TEST_ASSERT_EQUAL_STRING("hello", large);

    /* The last byte comes alone, and has its place. */
    says(CHUNKED "4\r\nhell\r\n1\r\no\r\n0\r\n\r\n", strlen(CHUNKED "4\r\nhell\r\n1\r\no\r\n0\r\n\r\n"), false);
    ASSERT_OK(cell_http_get("http://a", answer, 6U, NULL));
    TEST_ASSERT_EQUAL_STRING("hello", answer);
}

static void test_post(void)
{
    uint16_t status;
    char     answer[20];

    begin();
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_post("http://example.com:8080/up", "application/json", "{\"t\":21}", 8U, answer,
                             sizeof(answer), &status));
    TEST_ASSERT_EQUAL_STRING("POST /up HTTP/1.1\r\nHost: example.com:8080\r\nConnection: close\r\nContent-Length: 8\r\n"
                             "Content-Type: application/json\r\n\r\n{\"t\":21}", request);
    TEST_ASSERT_EQUAL_STRING("hello", answer);
    TEST_ASSERT_EQUAL_UINT16(200U, status);

    /* A long one. */
    memset(big, 'x', sizeof(big));
    big[5000] = '\0';
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_post("http://example.com", "text/plain", big, 5000U, NULL, 0U, &status));
    TEST_ASSERT_EQUAL_STRING(big, &strstr(request, "\r\n\r\n")[4]);

    /* A long type, and one that is too long. */
    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_post("http://a", "multipart/form-data; boundary=0123456789012345678901234567", "a", 1U, NULL, 0U,
                             &status));
    TEST_ASSERT_NOT_NULL(strstr(request, "boundary=0123456789012345678901234567\r\n\r\na"));
    big[100] = '\0';
    ASSERT_ERR(CELL_ERR_INVALID, cell_http_post("http://example.com", (const char *)big, "a", 1U, NULL, 0U, NULL));
}

static void test_other_methods(void)
{
    cell_http_t answer;
    uint16_t    len;
    char        data[10];

    begin();
    says("HTTP/1.1 200 OK\r\nContent-Length: 500\r\n\r\n", 40U, false);
    ASSERT_OK(cell_http_open("HEAD", "http://a/b", "X-Key: 1\r\nX-Two: 2\r\n", NULL, 0U, &answer));
    TEST_ASSERT_EQUAL_STRING("HEAD /b HTTP/1.1\r\nHost: a\r\nConnection: close\r\nX-Key: 1\r\nX-Two: 2\r\n\r\n", request);
    TEST_ASSERT_EQUAL_UINT16(200U, answer.status);
    ASSERT_OK(cell_http_read(data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    ASSERT_OK(cell_http_close());

    says("HTTP/1.1 201 Created\r\nContent-Length: 0\r\n\r\n", 43U, false);
    ASSERT_OK(cell_http_open("PUT", "http://a/b", NULL, NULL, 0U, &answer));
    TEST_ASSERT_EQUAL_STRING("PUT /b HTTP/1.1\r\nHost: a\r\nConnection: close\r\nContent-Length: 0\r\n\r\n", request);
    ASSERT_OK(cell_http_close());
    says("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n", 38U, false);
    ASSERT_OK(cell_http_open("DELETE", "http://a/b", NULL, NULL, 0U, &answer));
    TEST_ASSERT_EQUAL_STRING("DELETE /b HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n", request);
    TEST_ASSERT_EQUAL_UINT32(0U, answer.length);
    ASSERT_OK(cell_http_close());
}

static void test_read_in_pieces(void)
{
    static const char head[] = "HTTP/1.1 200 OK\r\nContent-Length: 15000\r\n\r\n";
    static uint8_t    back[15000];
    cell_http_t       answer;
    uint32_t          total = 0U;
    uint16_t          len;

    begin();
    memcpy(big, head, sizeof(head) - 1U);

    for (uint32_t i = 0U; i < 15000U; i++)
    {
        big[(sizeof(head) - 1U) + i] = (uint8_t)((i * 7U) + (i >> 8));
    }

    says(big, (sizeof(head) - 1U) + 15000U, true);
    ASSERT_OK(cell_http_open("GET", "http://a", NULL, NULL, 0U, &answer));
    TEST_ASSERT_EQUAL_UINT32(15000U, answer.length);

    do
    {
        ASSERT_OK(cell_http_read(&back[total], (uint16_t)(((15000U - total) < 777U) ? (15000U - total + 1U) : 777U),
                                 &len));
        total += len;
    }
    while (len > 0U);

    TEST_ASSERT_EQUAL_UINT32(15000U, total);
    TEST_ASSERT_EQUAL_MEMORY(&big[sizeof(head) - 1U], back, 15000U);
    ASSERT_OK(cell_http_close());
}

static void test_one_at_a_time(void)
{
    cell_http_t answer;
    uint16_t    len;
    char        data[10];

    begin();
    ASSERT_ERR(CELL_ERR_INVALID, cell_http_close());
    ASSERT_ERR(CELL_ERR_INVALID, cell_http_read(data, sizeof(data), &len));

    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_open("GET", "http://a", NULL, NULL, 0U, &answer));
    ASSERT_ERR(CELL_ERR_BUSY, cell_http_get("http://b", data, sizeof(data), NULL));
    ASSERT_ERR(CELL_ERR_INVALID, cell_http_read(data, 0U, &len));
    ASSERT_OK(cell_http_read(data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(5U, len);

    /* The end is the end, however often it is asked for. */
    ASSERT_OK(cell_http_read(data, sizeof(data), &len));
    ASSERT_OK(cell_http_read(data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    ASSERT_OK(cell_http_close());
    ASSERT_ERR(CELL_ERR_INVALID, cell_http_close());

    says(CHUNKED "0\r\n\r\n", strlen(CHUNKED "0\r\n\r\n"), false);
    ASSERT_OK(cell_http_open("GET", "http://a", NULL, NULL, 0U, &answer));
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, answer.length);
    ASSERT_OK(cell_http_read(data, sizeof(data), &len));
    ASSERT_OK(cell_http_read(data, sizeof(data), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    ASSERT_OK(cell_http_close());
}

/* Beside a connection of the user's own, and in few commands. */
static void test_beside_another_connection(void)
{
    uint8_t id;

    begin();
    ASSERT_OK(cell_tcp_open(&id, "example.com", 2000U, false));
    fake_forget();
    page(OK_5 "hello", true, CELL_ERR_NONE, 200U, "hello");
    TEST_ASSERT_EQUAL_UINT32(1U, fake_count(IS_QUECTEL ? "AT+QISEND=*" : "AT+CIPSEND=*"));
    ASSERT_OK(cell_tcp_close(id));
}

static void address(const char *url, const char *host, uint32_t port, const char *line, const char *told)
{
    char        text[100];
    cell_http_t answer;
    uint32_t    id;

    says(OK_5 "hello", strlen(OK_5 "hello"), false);
    ASSERT_OK(cell_http_open("GET", url, NULL, NULL, 0U, &answer));
    id = fake_find(port);
    TEST_ASSERT_TRUE(id < FAKE_CONNECTIONS);
    TEST_ASSERT_EQUAL_STRING(host, fake.connections[id].host);
    TEST_ASSERT_EQUAL(strncmp(url, "https", 5U) == 0, fake.connections[id].tls);
    (void)snprintf(text, sizeof(text), "%s HTTP/1.1\r\nHost: %s\r\n", line, told);
    TEST_ASSERT_EQUAL_STRING_LEN(text, request, strlen(text));
    ASSERT_OK(cell_http_close());
}

static void test_addresses(void)
{
    static const char *const bad[] =
    {
        "", "example.com", "ftp://example.com", "http://", "http:///a", "http://a b", "http://a/\r\nX: 1", "http://a:0/",
        "http://a:65536/", "http://a:/", "http://a\"b", "https:/a",
        "http://0123456789012345678901234567890123456789012345678901234567890123", NULL,
    };
    cell_http_t answer;

    begin();
    address("http://example.com", "example.com", 80U, "GET /", "example.com");
    address("https://example.com/", "example.com", 443U, "GET /", "example.com");
    address("http://example.com:81?a=http://b:5", "example.com", 81U, "GET /?a=http://b:5", "example.com:81");
    address("https://10.0.0.1:65535/a/b?c", "10.0.0.1", 65535U, "GET /a/b?c", "10.0.0.1:65535");
    address("http://012345678901234567890123456789012345678901234567890123456789.uk/",
            "012345678901234567890123456789012345678901234567890123456789.uk", 80U, "GET /",
            "012345678901234567890123456789012345678901234567890123456789.uk");
    fake_forget();

    for (uint32_t i = 0U; bad[i] != NULL; i++)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE(CELL_ERR_INVALID, cell_http_open("GET", bad[i], NULL, NULL, 0U, &answer), bad[i]);
    }

    TEST_ASSERT_EQUAL_STRING("", fake_heard());
}

static void test_no_server(void)
{
    char     answer[10] = "old";
    uint16_t status     = 5U;

    begin();
    fake.refuse = 4U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_http_get("http://a", answer, sizeof(answer), &status));
    TEST_ASSERT_EQUAL_UINT16(0U, status);
    TEST_ASSERT_EQUAL_STRING("", answer);
    fake.refuse = 0U;

    /* It is gone in the middle of the request. */
    fake.send_says = IS_SIM800 ? LINE("0, SEND FAIL") : LINE("ERROR");
    ASSERT_ERR(CELL_ERR_ERROR, cell_http_get("http://a", answer, sizeof(answer), &status));
    page(OK_5 "hello", true, CELL_ERR_NONE, 200U, "hello");
}

static void test_null_arguments(void)
{
    cell_http_t answer;
    char        data[10];
    uint16_t    len;

    ASSERT_STOPS(cell_http_get(NULL, data, sizeof(data), NULL));
    ASSERT_STOPS(cell_http_post("http://a", NULL, "a", 1U, data, sizeof(data), NULL));
    ASSERT_STOPS(cell_http_post("http://a", "text/plain", NULL, 1U, data, sizeof(data), NULL));
    ASSERT_STOPS(cell_http_open(NULL, "http://a", NULL, NULL, 0U, &answer));
    ASSERT_STOPS(cell_http_open("GET", "http://a", NULL, NULL, 0U, NULL));
    ASSERT_STOPS(cell_http_read(NULL, 1U, &len));
    ASSERT_STOPS(cell_http_read(data, 1U, NULL));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_http(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_get);
    RUN_TEST(test_the_ways_to_write_a_header);
    RUN_TEST(test_content_in_chunks);
    RUN_TEST(test_content_until_the_server_closes);
    RUN_TEST(test_answers_without_content);
    RUN_TEST(test_content_that_does_not_come);
    RUN_TEST(test_content_that_does_not_fit);
    RUN_TEST(test_post);
    RUN_TEST(test_other_methods);
    RUN_TEST(test_read_in_pieces);
    RUN_TEST(test_one_at_a_time);
    RUN_TEST(test_beside_another_connection);
    RUN_TEST(test_addresses);
    RUN_TEST(test_no_server);
}

#endif /* CELL_USE_HTTP */
