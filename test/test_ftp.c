/**
 * @file        test_ftp.c
 * @brief       Tests of FTP.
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

#if (CELL_USE_FTP != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define DATA_PORT       5001U       /* 19 * 256 + 137 */
#define FILE_SIZE       9000U

/*
 * ****************************************************************************************************
 * The server
 * ****************************************************************************************************
*/

static struct
{
    const char *hello;           /* What it says to a new client.                     */
    const char *command;         /* A command that gets another answer, and that one. */
    const char *answer;
    char       asked[1000];      /* The commands, a line each.                        */
    char       line[200];        /* The one that is coming in.                        */
    bool       greeted;
    bool       storing;          /* A file comes in, until its connection is closed.  */
    uint8_t    file[FILE_SIZE];  /* Its only file.                                    */
    uint8_t    in[FILE_SIZE];
    size_t     in_len;

} ftpd;

static void ftpd_says(const char *text)
{
    fake_send(fake_find(21U), text, strlen(text));
}

static bool ftpd_is(const char *command)
{
    return strncmp(ftpd.line, command, strlen(command)) == 0;
}

static void ftpd_does(void)
{
    if ((ftpd.command != NULL) && ftpd_is(ftpd.command))
    {
        ftpd_says(ftpd.answer);
    }
    else if (ftpd_is("USER "))
    {
        ftpd_says("331 And the password?\r\n");
    }
    else if (ftpd_is("PASS "))
    {
        ftpd_says("230-Welcome\r\n 230 is not the end\r\nNor is this\r\n2300 neither\r\n230 In\r\n");
    }
    else if (ftpd_is("TYPE I\r\n"))
    {
        ftpd_says("200 Binary\r\n");
    }
    else if (ftpd_is("PASV\r\n"))
    {
        ftpd_says("227 Entering Passive Mode (192,168,1,2,19,137).\r\n");
    }
    else if (ftpd_is("RETR "))
    {
        /* The address in the answer above is that of a network behind a router. */
        TEST_ASSERT_EQUAL_STRING("example.com", fake.connections[fake_find(DATA_PORT)].host);
        TEST_ASSERT_FALSE(fake.connections[fake_find(DATA_PORT)].tls);
        ftpd_says("150 Here it comes\r\n226 That was it\r\n");
        fake_send(fake_find(DATA_PORT), ftpd.file, FILE_SIZE);
        fake_close(fake_find(DATA_PORT));
    }
    else if (ftpd_is("STOR ") || ftpd_is("APPE "))
    {
        ftpd_says("150 Go on\r\n");
        ftpd.storing = true;
    }
    else if (ftpd_is("SIZE "))
    {
        ftpd_says("213 9000\r\n");
    }
    else if (ftpd_is("DELE ") || ftpd_is("MKD "))
    {
        ftpd_says("250 Done\r\n");
    }
    else if (ftpd_is("QUIT\r\n"))
    {
        ftpd_says("221 Bye\r\n");
    }
    else
    {
        TEST_FAIL_MESSAGE(ftpd.line);
    }
}

static void ftpd_gets(uint32_t id, const uint8_t *data, size_t len)
{
    size_t had = strlen(ftpd.line);
    size_t asked;

    if (fake.connections[id].port == DATA_PORT)
    {
        TEST_ASSERT_TRUE(ftpd.storing);
        TEST_ASSERT_TRUE((ftpd.in_len + len) <= FILE_SIZE);
        memcpy(&ftpd.in[ftpd.in_len], data, len);
        ftpd.in_len += len;
    }
    else
    {
        /* One command at a time. */
        TEST_ASSERT_TRUE((had + len) < sizeof(ftpd.line));
        memcpy(&ftpd.line[had], data, len);
        ftpd.line[had + len] = '\0';

        if (ftpd.line[(had + len) - 1U] == '\n')
        {
            asked = strlen(ftpd.asked);
            TEST_ASSERT_TRUE((asked + had + len) < sizeof(ftpd.asked));
            memcpy(&ftpd.asked[asked], ftpd.line, had + len + 1U);
            ftpd_does();
            ftpd.line[0] = '\0';
        }
    }
}

/* What it does by itself. */
static void ftpd_runs(void)
{
    if (!ftpd.greeted && (fake_find(21U) < FAKE_CONNECTIONS))
    {
        ftpd.greeted = true;
        ftpd_says(ftpd.hello);
    }

    if (ftpd.storing && (fake_find(DATA_PORT) == FAKE_CONNECTIONS))
    {
        ftpd.storing = false;
        ftpd_says("226 I have it\r\n");
    }
}

static void ftpd_begin(void)
{
    memset(&ftpd, 0, sizeof(ftpd));
    ftpd.hello = "220 Ready\r\n";

    for (uint32_t i = 0U; i < FILE_SIZE; i++)
    {
        ftpd.file[i] = (uint8_t)((i * 13U) + (i >> 8));
    }

    fake_set_server(ftpd_gets);
    fake.on_pause = ftpd_runs;
}

static void begin(void)
{
    start_online();
    ftpd_begin();
}

static void log_in(void)
{
    begin();
    ASSERT_OK(cell_ftp_open("example.com", 21U, "me", "secret"));
    TEST_ASSERT_EQUAL_STRING("USER me\r\nPASS secret\r\nTYPE I\r\n", ftpd.asked);
    TEST_ASSERT_FALSE(fake.connections[fake_find(21U)].tls);
    ftpd.asked[0] = '\0';
}

/* No connection is left behind. */
static void all_closed(void)
{
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(21U));
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(DATA_PORT));
}

/*
 * ****************************************************************************************************
 * Tests
 * ****************************************************************************************************
*/

static void test_open_and_close(void)
{
    log_in();
    ASSERT_ERR(CELL_ERR_BUSY, cell_ftp_open("example.com", 21U, "me", "secret"));
    ftpd.command = "QUIT";
    ftpd.answer  = "221\r\n500 And more\r\n";
    ASSERT_OK(cell_ftp_close());
    TEST_ASSERT_EQUAL_STRING("QUIT\r\n", ftpd.asked);
    all_closed();
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_close());

    /* What the first one said too much is not for the next. */
    ftpd_begin();
    ASSERT_OK(cell_ftp_open("example.com", 21U, "me", "secret"));
}

static void test_open_without_a_password(void)
{
    begin();
    ftpd.command = "USER ";
    ftpd.answer  = "230 In already\r\n";
    ASSERT_OK(cell_ftp_open("example.com", 21U, "anonymous", ""));
    TEST_ASSERT_EQUAL_STRING("USER anonymous\r\nTYPE I\r\n", ftpd.asked);
    ASSERT_OK(cell_ftp_close());
}

static void test_open_that_is_refused(void)
{
    char host[70];

    begin();
    ftpd.command = "PASS ";
    ftpd.answer  = "530 Not you\r\n";
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ftp_open("example.com", 21U, "me", "wrong"));
    TEST_ASSERT_EQUAL_UINT16(530U, cell.data.error);
    all_closed();

    ftpd_begin();
    ftpd.command = "USER ";
    ftpd.answer  = "530 Not you\r\n";
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ftp_open("example.com", 21U, "me", "secret"));
    TEST_ASSERT_EQUAL_STRING("USER me\r\n", ftpd.asked);
    all_closed();

    /* Too many are there already. */
    ftpd_begin();
    ftpd.hello = "421 Later\r\n";
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ftp_open("example.com", 21U, "me", "secret"));
    TEST_ASSERT_EQUAL_UINT16(421U, cell.data.error);
    TEST_ASSERT_EQUAL_STRING("", ftpd.asked);
    all_closed();

    fake.refuse = 3U;
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ftp_open("example.com", 21U, "me", "secret"));
    fake.refuse = 0U;

    /* A line end would be a command of its own. */
    ftpd_begin();
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_open("example.com", 21U, "me\r\nDELE a", "secret"));
    TEST_ASSERT_EQUAL_STRING("", ftpd.asked);
    all_closed();

    memset(host, 'a', sizeof(host) - 1U);
    host[sizeof(host) - 1U] = '\0';
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_open(host, 21U, "me", "secret"));
    host[sizeof(cell.priv.ftp_host)] = '\0';
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_open(host, 21U, "me", "secret"));
    ftpd.greeted = false;
    ASSERT_OK(cell_ftp_open("example.com", 21U, "me", "secret"));
}

static void test_a_server_that_says_nothing(void)
{
    uint32_t began;

    begin();
    ftpd.hello = "220-Rea";
    began      = fake_now();
    ASSERT_ERR(CELL_ERR_TIMEOUT, cell_ftp_open("example.com", 21U, "me", "secret"));
    TEST_ASSERT_UINT32_WITHIN(2000U, 30000U, fake_now() - began);
    all_closed();
}

static void test_get(void)
{
    static uint8_t back[FILE_SIZE + 1000U];
    uint32_t       total = 0U;
    uint16_t       len;

    log_in();
    ASSERT_OK(cell_ftp_get("/logs/today.csv"));
    TEST_ASSERT_EQUAL_STRING("PASV\r\nRETR /logs/today.csv\r\n", ftpd.asked);

    /* No other command meanwhile. */
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_command("DELE", "a"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_get("b"));

    do
    {
        ASSERT_OK(cell_ftp_read(&back[total], 1000U, &len));
        total += len;
    }
    while (len > 0U);

    TEST_ASSERT_EQUAL_UINT32(FILE_SIZE, total);
    TEST_ASSERT_EQUAL_MEMORY(ftpd.file, back, FILE_SIZE);
    ASSERT_OK(cell_ftp_end());
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(DATA_PORT));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_end());
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_read(back, 10U, &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);

    /* The next command gets its own answer. */
    ftpd.asked[0] = '\0';
    ASSERT_OK(cell_ftp_command("DELE", "a"));
    TEST_ASSERT_EQUAL_STRING("DELE a\r\n", ftpd.asked);
}

static void test_get_that_is_refused(void)
{
    log_in();
    ftpd.command = "RETR ";
    ftpd.answer  = "550 There is none\r\n";

    /* The module has something to say as well. The server's reason is the one that counts. */
    fake_rule(IS_QUECTEL ? "AT+QICLOSE=*" : "AT+CIPCLOSE=*", "\r\n+CME ERROR: 3\r\n");
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ftp_get("none"));
    fake.connections[fake_find(DATA_PORT)].open = false;
    TEST_ASSERT_EQUAL_UINT16(550U, cell.data.error);
    TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(DATA_PORT));
    ftpd.command = NULL;
    ASSERT_OK(cell_ftp_get("one"));
    ASSERT_OK(cell_ftp_close());
    all_closed();
}

/* The server says that the file broke off. */
static void test_get_that_breaks(void)
{
    uint8_t  back[100];
    uint16_t len;

    log_in();
    ftpd.command = "RETR ";
    ftpd.answer  = "125 Now\r\n426 It broke\r\n";
    ASSERT_OK(cell_ftp_get("one"));
    fake_send(fake_find(DATA_PORT), "half", 4U);
    fake_close(fake_find(DATA_PORT));
    ASSERT_OK(cell_ftp_read(back, sizeof(back), &len));
    TEST_ASSERT_EQUAL_UINT16(4U, len);
    ASSERT_OK(cell_ftp_read(back, sizeof(back), &len));
    TEST_ASSERT_EQUAL_UINT16(0U, len);
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ftp_end());
    TEST_ASSERT_EQUAL_UINT16(426U, cell.data.error);
}

static void test_passive_answers(void)
{
    static const char *const bad[] =
    {
        "227 Entering Passive Mode\r\n", "227 (1,2,3,4,5)\r\n", "227 (1,2,3,4,0,0)\r\n", "502 What?\r\n", NULL,
    };

    log_in();
    ftpd.command = "PASV";

    for (uint32_t i = 0U; bad[i] != NULL; i++)
    {
        ftpd.answer = bad[i];
        TEST_ASSERT_EQUAL_INT_MESSAGE(CELL_ERR_REFUSED, cell_ftp_get("one"), bad[i]);
        TEST_ASSERT_EQUAL_UINT32(FAKE_CONNECTIONS, fake_find(DATA_PORT));
    }

    /* And one without words. */
    ftpd.answer = "227 (10,0,0,1,19,137)\r\n";
    ASSERT_OK(cell_ftp_get("one"));
}

static void test_put(void)
{
    log_in();
    ASSERT_OK(cell_ftp_put("/new.txt", false));
    TEST_ASSERT_EQUAL_STRING("PASV\r\nSTOR /new.txt\r\n", ftpd.asked);
    ASSERT_OK(cell_ftp_write(ftpd.file, 1U));
    ASSERT_OK(cell_ftp_write(&ftpd.file[1], 5000U));
    ASSERT_OK(cell_ftp_write(&ftpd.file[5001], FILE_SIZE - 5001U));
    ASSERT_OK(cell_ftp_end());
    TEST_ASSERT_EQUAL_UINT32(FILE_SIZE, ftpd.in_len);
    TEST_ASSERT_EQUAL_MEMORY(ftpd.file, ftpd.in, FILE_SIZE);
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_write("a", 1U));

    ftpd.asked[0] = '\0';
    ftpd.in_len   = 0U;
    ASSERT_OK(cell_ftp_put("/new.txt", true));
    TEST_ASSERT_EQUAL_STRING("PASV\r\nAPPE /new.txt\r\n", ftpd.asked);

    /* To leave ends it too. */
    ASSERT_OK(cell_ftp_write("more", 4U));
    ASSERT_OK(cell_ftp_close());
    TEST_ASSERT_EQUAL_UINT32(4U, ftpd.in_len);
    TEST_ASSERT_FALSE(ftpd.storing);
    all_closed();
}

static void test_commands(void)
{
    uint32_t size;

    begin();
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_command("DELE", "a"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_size("a", &size));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_get("a"));
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_put("a", false));
    TEST_ASSERT_EQUAL_STRING("", fake_heard());

    ASSERT_OK(cell_ftp_open("example.com", 21U, "me", "secret"));
    ftpd.asked[0] = '\0';
    ASSERT_OK(cell_ftp_command("MKD", "/a b"));
    TEST_ASSERT_EQUAL_STRING("MKD /a b\r\n", ftpd.asked);
    ASSERT_OK(cell_ftp_size("a", &size));
    TEST_ASSERT_EQUAL_UINT32(9000U, size);
    ASSERT_ERR(CELL_ERR_INVALID, cell_ftp_command("DELE", "a\nDELE b"));
    ftpd.command = "SIZE ";
    ftpd.answer  = "550 There is none\r\n";
    ASSERT_ERR(CELL_ERR_REFUSED, cell_ftp_size("a", &size));
    TEST_ASSERT_EQUAL_UINT32(0U, size);
    TEST_ASSERT_EQUAL_UINT16(550U, cell.data.error);
}

/* The server is gone, as after some minutes without a word. */
static void test_the_server_closes(void)
{
    log_in();
    fake_close(fake_find(21U));
    process(100U);
    ASSERT_ERR(CELL_ERR_CLOSED, cell_ftp_command("DELE", "a"));
    ASSERT_OK(cell_ftp_close());
    ftpd.greeted  = false;
    ftpd.asked[0] = '\0';
    ASSERT_OK(cell_ftp_open("example.com", 21U, "me", "secret"));
}

static void test_null_arguments(void)
{
    uint32_t size;
    uint16_t len;

    ASSERT_STOPS(cell_ftp_open(NULL, 21U, "a", "b"));
    ASSERT_STOPS(cell_ftp_open("a", 21U, NULL, "b"));
    ASSERT_STOPS(cell_ftp_open("a", 21U, "a", NULL));
    ASSERT_STOPS(cell_ftp_command(NULL, "a"));
    ASSERT_STOPS(cell_ftp_command("DELE", NULL));
    ASSERT_STOPS(cell_ftp_size(NULL, &size));
    ASSERT_STOPS(cell_ftp_size("a", NULL));
    ASSERT_STOPS(cell_ftp_get(NULL));
    ASSERT_STOPS(cell_ftp_read(NULL, 1U, &len));
    ASSERT_STOPS(cell_ftp_read(&size, 1U, NULL));
    ASSERT_STOPS(cell_ftp_put(NULL, false));
    ASSERT_STOPS(cell_ftp_write(NULL, 1U));
}

/*
 * ****************************************************************************************************
 * All of them
 * ****************************************************************************************************
*/

void run_ftp(void)
{
    UnitySetTestFile(__FILE__);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_open_and_close);
    RUN_TEST(test_open_without_a_password);
    RUN_TEST(test_open_that_is_refused);
    RUN_TEST(test_a_server_that_says_nothing);
    RUN_TEST(test_get);
    RUN_TEST(test_get_that_is_refused);
    RUN_TEST(test_get_that_breaks);
    RUN_TEST(test_passive_answers);
    RUN_TEST(test_put);
    RUN_TEST(test_commands);
    RUN_TEST(test_the_server_closes);
}

#endif /* CELL_USE_FTP */
