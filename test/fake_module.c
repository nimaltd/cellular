/**
 * @file        fake_module.c
 * @brief       An STM32 with its clock, UART and power pin, and a module with its SIM card, its files and
 *              the servers behind it, all played on the PC.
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

#include "fake_module.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* One character at 115200 baud, in microseconds. */
#define CHAR_US             87U

#define COMING_SIZE         200000U
#define HEARD_SIZE          200000U
#define GOT_SIZE            200000U
#define RULES               32U
#define NEVER               UINT64_MAX

/* Where the encrypted connections of SIM7600 are among the others. */
#define TLS_FIRST           10U

/* How long the key is held at least, by the makers' hardware manuals. */
#define KEY_ON_MS           (IS_SIM800 ? 1000U : IS_QUECTEL ? 2000U : 100U)
#define KEY_OFF_MS          (IS_SIM800 ? 1500U : IS_QUECTEL ? 3000U : 2500U)

/* The Ctrl-Z that ends a message. */
#define CTRL_Z              0x1AU

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/* An answer a test wants to its command. */
typedef struct
{
    const char *command;
    const char *reply;
    uint32_t   times;    /* 0 for a free row. */

} rule_t;

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

fake_t             fake;
UART_HandleTypeDef fake_uart;
GPIO_TypeDef       fake_port;

/* The clock in microseconds, and the tick it begins with: one that soon goes round. */
static uint64_t now;
static uint32_t tick_base;
static uint32_t primask;
static bool     in_isr;

/* The sender. */
static const uint8_t *tx_data;
static uint16_t      tx_size;
static uint16_t      tx_done;
static uint64_t      tx_start;

/* The receiver. */
static uint8_t  *rx_data;
static uint64_t rx_quiet_at;

/* What is on its way from the module. */
static uint8_t  coming[COMING_SIZE];
static uint64_t coming_at[COMING_SIZE];
static uint32_t coming_in;
static uint32_t coming_out;

/* The module: the command it is being told, and the bytes it waits for. */
static char     told[2000];
static uint32_t told_len;
static uint8_t  given[20000];
static uint32_t given_len;
static uint32_t wanted;            /* 0 for none, UINT32_MAX until Ctrl-Z. */
static void     (*wanted_done)(void);
static uint32_t wait_us;           /* Until the line that is said next.    */
static uint32_t number;            /* What the command was about.          */
static char     name[64];
static uint32_t opened;            /* A file, for the bytes to come.       */
static uint32_t offset;
static bool     drive;             /* SIM7600 was told which one.          */
static char     call_line[100];
static uint64_t started_at;
static uint64_t boot_at;
static uint64_t off_at;
static uint64_t pressed_at;
static uint64_t pin_at;            /* When the card has thought about it.  */

/* Its Bluetooth. */
static uint64_t bt_ready_at;       /* When it takes commands.              */
static uint32_t bt_asking;         /* Whom it has asked about, to pair.    */
static uint32_t bt_calling;        /* And who wants to connect.            */
static bool     bt_ours;           /* We have asked that one to pair.      */
static bool     bt_heard_word;     /* What comes is told.                  */
static bool     bt_serves;         /* Others can connect.                  */
static unsigned bt_mode;           /* What it has to ask with.             */
static unsigned bt_next_mode;      /* The same, and the PIN, once it has   */
static char     bt_next_pin[8];    /* been off.                            */

static char     heard[HEARD_SIZE];
static uint32_t heard_len;
static rule_t   rules[RULES];

static fake_server_t server;
static uint8_t       got[GOT_SIZE];
static size_t        got_len;

/* The RTOS. */
static uint32_t cell_depth;
static uint32_t atc_depth;
static bool     cell_made;
static bool     atc_made;

/*
 * ****************************************************************************************************
 * What the module says
 * ****************************************************************************************************
*/

static void say_byte(uint8_t byte, uint32_t delay_us)
{
    uint64_t at = now + delay_us;

    if ((coming_out < coming_in) && (coming_at[coming_in - 1U] > at))
    {
        at = coming_at[coming_in - 1U];
    }

    TEST_ASSERT_TRUE_MESSAGE(coming_in < COMING_SIZE, "the module says too much for the test");
    coming[coming_in]    = byte;
    coming_at[coming_in] = at + CHAR_US;
    coming_in++;
}

static void say_bytes(const void *data, size_t len)
{
    for (size_t i = 0U; i < len; i++)
    {
        say_byte(((const uint8_t *)data)[i], wait_us);
    }
}

static void say(const char *text)
{
    say_bytes(text, strlen(text));
}

/* A line with its ends. */
static void line(const char *format, ...)
{
    char    text[1000];
    va_list args;

    va_start(args, format);
    (void)vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    say("\r\n");
    say(text);
    say("\r\n");
}

/* The last line of most answers. */
static void ends(bool good)
{
    line("%s", good ? "OK" : "ERROR");
}

/* What comes next needs the network. */
static void slowly(void)
{
    wait_us = fake.net_us;
}

/*
 * ****************************************************************************************************
 * The module's power
 * ****************************************************************************************************
*/

/* No clients and nobody else any more. */
static void drop_connections(uint32_t end)
{
    for (uint32_t i = 0U; i < end; i++)
    {
        fake.connections[i].open = false;
    }

    fake.listens = 0U;
}

static void go_off(void)
{
    fake.on     = false;
    fake.online = false;
    fake.calls  = "";
    off_at      = NEVER;
    boot_at     = NEVER;
    wanted      = 0U;
    told_len    = 0U;

    drop_connections(FAKE_CONNECTIONS);
    fake.bt_on     = false;
    fake.bt_linked = FAKE_NEAR;
}

/* It runs from now on, with everything as it was saved. */
static void go_on(void)
{
    fake.on         = true;
    fake.hangs      = false;
    fake.echo       = true;
    fake.creg_mode  = fake.saved_creg ? 1U : 0U;

    /* Somebody has saved it so. */
    fake.sms_as_text = true;
    fake.sms_told    = false;
    fake.cereg_mode = 0U;
    fake.tls_on     = false;
    fake.gives      = false;
    fake.recording  = false;
    fake.playing    = false;
    fake.starts++;
    drive           = false;
    boot_at         = NEVER;
    pin_at          = NEVER;
    started_at      = now;
    wait_us         = 0U;

    line("%s", IS_SIM800 ? "Call Ready" : "RDY");
}

/* The power pin has changed. */
static void power(bool on)
{
#if (CELL_POWER == CELL_POWER_KEY)
    uint64_t pressed = (now - pressed_at) / 1000U;

    if (on)
    {
        pressed_at = now;
    }
    else if (fake.pin_on)
    {
        fake.presses++;

        if (fake.on && (pressed >= KEY_OFF_MS))
        {
            line("%s", IS_QUECTEL ? "POWERED DOWN" : "NORMAL POWER DOWN");
            go_off();
        }
        else if (!fake.on && !fake.dead && (pressed >= KEY_ON_MS))
        {
            boot_at = now + (fake.boot_ms * 1000ULL);
        }
        else
        {
            /* Too short to mean something. */
        }
    }
    else
    {
        /* It was up already. */
    }
#elif (CELL_POWER == CELL_POWER_SWITCH)
    if (!on)
    {
        go_off();
    }
    else if (!fake.pin_on && !fake.dead)
    {
        boot_at = now + (fake.boot_ms * 1000ULL);
    }
    else
    {
        /* It has its supply already. */
    }
#else
    TEST_FAIL_MESSAGE("no pin should be touched");
#endif

    fake.pin_on = on;
}

/*
 * ****************************************************************************************************
 * The module's files
 * ****************************************************************************************************
*/

fake_file_t* fake_file(const char *file_name, bool make)
{
    fake_file_t *found = NULL;

    for (uint32_t i = 0U; (i < FAKE_FILES) && (found == NULL); i++)
    {
        found = (strcmp(fake.files[i].name, file_name) == 0) ? &fake.files[i] : NULL;
    }

    for (uint32_t i = 0U; make && (i < FAKE_FILES) && (found == NULL); i++)
    {
        if (fake.files[i].name[0] == '\0')
        {
            found       = &fake.files[i];
            found->size = 0U;
            (void)snprintf(found->name, sizeof(found->name), "%s", file_name);
        }
    }

    return found;
}

/* The bytes of one have come. */
static void file_given(void)
{
    fake_file_t *file = fake_file(name, true);

    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_TRUE((offset + given_len) <= sizeof(file->data));
    memcpy(&file->data[offset], given, given_len);

    /* SIM800 writes over a file, and what that had more of stays. */
    file->size = (IS_SIM800 && (file->size > (offset + given_len))) ? file->size : (offset + given_len);

    if (IS_QUECTEL)
    {
        line("+QFUPL: %lu,3f3f", (unsigned long)given_len);
    }

    ends(true);
}

static bool file_delete(const char *file_name)
{
    fake_file_t *file = fake_file(file_name, false);

    if (file != NULL)
    {
        file->name[0] = '\0';
    }

    return (file != NULL);
}

/*
 * ****************************************************************************************************
 * The module's connections
 * ****************************************************************************************************
*/

/* It says that bytes are there, once until they are read. */
static void tell_bytes(uint32_t id)
{
    fake_connection_t *connection = &fake.connections[id];
    unsigned          shown       = (unsigned)((IS_SIM7600 && (id >= TLS_FIRST)) ? (id - TLS_FIRST) : id);

    if (connection->open && (connection->in_len > 0U) && !connection->told)
    {
        connection->told = true;

        if (IS_QUECTEL)
        {
            line("+%s: \"recv\",%u", connection->tls ? "QSSLURC" : "QIURC", shown);
        }
        else if (id >= TLS_FIRST)
        {
            line("+CCHEVENT: %u,RECV EVENT", shown);
        }
        else if (fake.says_sender && connection->anybody)
        {
            line("+CIPRXGET: 1,%u,%s:%u", shown, connection->packets[0].from,
                 (unsigned)connection->packets[0].port);
        }
        else
        {
            line("+CIPRXGET: 1,%u", shown);
        }
    }
}

static void take_bytes(uint32_t id, uint32_t count)
{
    fake_connection_t *connection = &fake.connections[id];

    connection->in_len -= count;
    connection->told    = (connection->in_len > 0U);
    memmove(connection->in, &connection->in[count], connection->in_len);

    while ((count > 0U) && (connection->packet_count > 0U))
    {
        uint32_t part = (count < connection->packets[0].len) ? count : connection->packets[0].len;

        connection->packets[0].len -= part;
        count                      -= part;

        if (connection->packets[0].len == 0U)
        {
            connection->packet_count--;
            memmove(connection->packets, &connection->packets[1],
                    connection->packet_count * sizeof(connection->packets[0]));
        }
    }
}

#if IS_SIM7600
/* Clients of the one that listens that are still there. */
static uint32_t clients(void)
{
    uint32_t count = 0U;

    for (uint32_t i = 0U; i < FAKE_CONNECTIONS; i++)
    {
        count += (fake.connections[i].open && fake.connections[i].client) ? 1U : 0U;
    }

    return count;
}
#endif

/* Packets go somewhere else from here on. */
static void send_to(uint32_t id, const char *host, uint32_t port)
{
    (void)snprintf(fake.connections[id].host, sizeof(fake.connections[id].host), "%s", host);
    fake.connections[id].port = port;
}

/* The bytes for a server have come. */
static void server_given(void)
{
    uint32_t len = given_len;

    if (fake.send_says != NULL)
    {
        say(fake.send_says);
        fake.send_says = NULL;
        len            = 0U;
    }
    else if ((fake.full > 0U) && IS_QUECTEL)
    {
        fake.full--;
        line("SEND FAIL");
        len = 0U;
    }
    else if (IS_SIM7600 && (number < TLS_FIRST))
    {
        /* It says how much of it was taken. */
        len        = (fake.full > 0U) ? 0U : len;
        len        = ((fake.takes > 0U) && (fake.takes < len)) ? fake.takes : len;
        fake.full -= (fake.full > 0U) ? 1U : 0U;
        ends(true);
        line("+CIPSEND: %lu,%lu,%lu", (unsigned long)number, (unsigned long)given_len, (unsigned long)len);
    }
    else if (IS_SIM7600)
    {
        ends(true);
        line("+CCHSEND: %lu,0", (unsigned long)(number - TLS_FIRST));
    }
    else if (IS_SIM800)
    {
        slowly();
        line("%lu, SEND OK", (unsigned long)number);
    }
    else
    {
        line("SEND OK");
    }

    TEST_ASSERT_TRUE((got_len + len) <= GOT_SIZE);
    memcpy(&got[got_len], given, len);
    got_len += len;

    if ((server != NULL) && (len > 0U))
    {
        slowly();
        server(number, given, len);
    }
}

/* A new connection, with 0 or the reason there is none. */
static uint32_t connect_to(uint32_t id, const char *host, uint32_t port, bool tls, bool udp)
{
    fake_connection_t *connection = &fake.connections[id];

    TEST_ASSERT_FALSE_MESSAGE(connection->open, "a number that is in use");
    TEST_ASSERT_TRUE_MESSAGE(fake.gives || IS_QUECTEL || tls, "bytes would come without being asked for");
    TEST_ASSERT_FALSE_MESSAGE(tls && udp, "packets are never encrypted");
    memset(connection, 0, sizeof(*connection));
    connection->open = (fake.refuse == 0U) || IS_QUECTEL;
    connection->tls  = tls;
    connection->udp  = udp;
    connection->port = port;
    (void)snprintf(connection->host, sizeof(connection->host), "%s", host);

    return fake.refuse;
}

#if !IS_SIM7600
/* TCP or UDP, and nothing else. */
static bool is_udp(const char *kind)
{
    bool udp = (strcmp(kind, "UDP") == 0);

    TEST_ASSERT_TRUE_MESSAGE(udp || (strcmp(kind, "TCP") == 0), "neither TCP nor UDP");

    return udp;
}
#endif

/*
 * ****************************************************************************************************
 * The module's commands
 * ****************************************************************************************************
*/

/* The command begins with this. */
static bool is(const char *command)
{
    return (strncmp(told, command, strlen(command)) == 0);
}

static bool is_all(const char *command)
{
    return (strcmp(told, command) == 0);
}

static bool is_one(const char *const *list)
{
    bool found = false;

    for (; (*list != NULL) && !found; list++)
    {
        found = is_all(*list);
    }

    return found;
}

/* It takes bytes now. */
static void want(uint32_t count, void (*done)(void))
{
    wanted      = count;
    wanted_done = done;
    given_len   = 0U;
}

/* The bytes of a message to send, as digits with Ctrl-Z behind them. */
static void message_given(void)
{
    char     *text = fake.sent[fake.sent_count % FAKE_SENT];
    uint32_t len   = given_len;

    TEST_ASSERT_TRUE(len < sizeof(fake.sent[0]));
    memcpy(text, given, len);
    text[len] = '\0';

    /* The length does not count the centre, which is one octet here. */
    TEST_ASSERT_EQUAL_UINT32(number, (len / 2U) - 1U);
    fake.sent_count++;
    slowly();
    line("+CMGS: %lu", (unsigned long)fake.sent_count);
    ends(true);
}

/* What every module does. */
static bool obey_all(void)
{
    static const char *const good[] =
    {
        "AT", "AT+CMEE=1", "AT+CSCS=\"IRA\"", NULL,
    };
    bool     done = true;
    bool     home = (fake.creg == 1U) || (fake.creg == 5U) || (fake.cereg == 1U) || (fake.cereg == 5U);
    unsigned a;
    unsigned b;
    char     text[64];

    if (is_one(good))
    {
        ends(true);
    }
    else if (is_all("ATE0"))
    {
        fake.echo = false;
        ends(true);
    }
    else if (sscanf(told, "AT+CREG=%u", &a) == 1)
    {
        fake.creg_mode = a;
        ends(true);
    }
    else if (is_all("AT+CREG?"))
    {
        line("+CREG: %lu,%lu", (unsigned long)fake.creg_mode, (unsigned long)fake.creg);
        ends(true);
    }
    else if (!IS_SIM800 && (sscanf(told, "AT+CEREG=%u", &a) == 1))
    {
        fake.cereg_mode = a;
        ends(true);
    }
    else if (!IS_SIM800 && is_all("AT+CEREG?"))
    {
        line("+CEREG: %lu,%lu", (unsigned long)fake.cereg_mode, (unsigned long)fake.cereg);
        ends(true);
    }
    else if (is_all("AT+CPIN?"))
    {
        if ((fake.sim == NULL) || (now < (started_at + (fake.sim_ms * 1000ULL))))
        {
            line("+CME ERROR: 10");
        }
        else
        {
            line("+CPIN: %s", fake.sim);
            ends(true);
        }
    }
    else if (sscanf(told, "AT+CPIN=\"%63[^\"]\"", text) == 1)
    {
        if (strcmp(text, fake.pin) == 0)
        {
            pin_at = now + 500000U;
            ends(true);
        }
        else
        {
            fake.pins_wrong++;
            fake.sim = (fake.pins_wrong >= 3U) ? "SIM PUK" : fake.sim;
            line("+CME ERROR: 16");
        }
    }
    else if (is_all("AT+CGMM"))
    {
        line("%s", IS_SIM800 ? "SIMCOM_SIM800C" : IS_A7670 ? "A7670E" : IS_SIM7600 ? "SIMCOM_SIM7600E" : "EC25");
        ends(true);
    }
    else if (is_all("AT+CGMR"))
    {
        line("%s", IS_SIM7600 ? "+CGMR: LE20B04SIM7600M22" : "EC25EFAR02A09M4G");
        ends(true);
    }
    else if (is_all("AT+CGSN"))
    {
        line("861234567890123");
        ends(true);
    }
    else if (is_all("AT+CIMI"))
    {
        line("432113456789012");
        ends(true);
    }
    else if (is_all("AT+CSQ"))
    {
        line("+CSQ: %lu,0", (unsigned long)fake.csq);
        ends(true);
    }
    else if (is_all("AT+COPS?"))
    {
        line(!home ? "+COPS: 0" : IS_SIM800 ? "+COPS: 0,0,\"IR-MCI\"" : "+COPS: 0,0,\"IR-MCI\",7");
        ends(true);
    }
    else if (is_all("AT+CCLK?"))
    {
        line("+CCLK: \"%s\"", fake.clock);
        ends(true);
    }
    else if (is_all("AT+CPMS=\"SM\",\"SM\",\"SM\""))
    {
        a = 0U;

        for (b = 0U; b < FAKE_PLACES; b++)
        {
            a += (fake.sms[b] != NULL) ? 1U : 0U;
        }

        line("+CPMS: %u,%u,%u,%u,%u,%u", a, FAKE_PLACES - 1U, a, FAKE_PLACES - 1U, a, FAKE_PLACES - 1U);
        ends(true);
    }
    else if (is_all("AT+CMGF=0"))
    {
        fake.sms_as_text = false;
        ends(true);
    }
    else if (is_all("AT+CNMI=2,1,0,0,0"))
    {
        fake.sms_told = true;
        ends(true);
    }
    else if (fake.sms_as_text && (is("AT+CMGR=") || is("AT+CMGS=")))
    {
        TEST_FAIL_MESSAGE("a message as text");
    }
    else if (sscanf(told, "AT+CMGR=%u", &a) == 1)
    {
        if ((a < FAKE_PLACES) && (fake.sms[a] != NULL))
        {
            line("+CMGR: %lu,,%u", (unsigned long)fake.sms_stat[a], (unsigned)(strlen(fake.sms[a]) / 2U));
            say(fake.sms[a]);
            say("\r\n");
            ends(true);
        }
        else if (IS_QUECTEL || (a >= FAKE_PLACES))
        {
            line("+CMS ERROR: 321");
        }
        else
        {
            ends(true);
        }
    }
    else if (sscanf(told, "AT+CMGD=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE(a < FAKE_PLACES);
        fake.sms[a] = NULL;
        ends(true);
    }
    else if (sscanf(told, "AT+CMGS=%u", &a) == 1)
    {
        number = a;
        say("\r\n> ");
        want(UINT32_MAX, message_given);
    }
    else if (is("ATD") && (told[told_len - 1U] == ';'))
    {
        (void)snprintf(call_line, sizeof(call_line), LINE("+CLCC: 1,0,2,0,0,\"%.*s\",145,\"\""),
                       (int)(told_len - 4U), &told[3]);
        fake.calls = call_line;
        ends(true);
    }
    else if (is_all("ATA"))
    {
        fake.calls = LINE("+CLCC: 1,1,0,0,0,\"+10000000000\",145,\"\"");
        ends(true);
    }
    else if (is_all(IS_SIM800 ? "ATH" : "AT+CHUP"))
    {
        fake.calls = "";
        ends(true);
    }
    else if (is_all("AT+CLCC"))
    {
        say(fake.calls);
        ends(true);
    }
    else if (is("AT+VTS=\"") && (told_len == 10U))
    {
        ends(fake.calls[0] != '\0');
    }
    else
    {
        done = false;
    }

    return done;
}

/*
 * ****************************************************************************************************
 * The module's Bluetooth
 * ****************************************************************************************************
*/

/* It takes commands. It does not at once when it was turned on. */
static bool bt_ready(void)
{
    return fake.bt_on && (now >= bt_ready_at);
}

static void bt_power(bool on)
{
    fake.bt_on     = on;
    fake.bt_linked = FAKE_NEAR;
    bt_ready_at    = now + 700000U;
    bt_asking      = FAKE_NEAR;
    bt_calling     = FAKE_NEAR;

    if (on)
    {
        /* These two count from now on. */
        (void)snprintf(fake.bt_pin, sizeof(fake.bt_pin), "%s", bt_next_pin);
        bt_mode = bt_next_mode;
    }
}

/* An address as the module writes it. */
static const char *bt_address(uint32_t near)
{
    static char text[18];
    size_t      len = 0U;

    for (const char *c = fake.near[near].address; *c != '\0'; c++)
    {
        if ((*c != ':') || !IS_QUECTEL)
        {
            text[len++] = (char)((IS_SIM7600 || (*c < 'A') || (*c > 'F')) ? *c : (*c + 0x20));
        }
    }

    text[len] = '\0';

    return text;
}

/* Its number among those that have paired, 0 for none. */
static uint32_t bt_place(uint32_t near)
{
    uint32_t place = 0U;

    for (uint32_t i = 0U; i < fake.bt_paired_count; i++)
    {
        place = (fake.bt_paired[i] == near) ? (i + 1U) : place;
    }

    return place;
}

/* The devices that are near, one of them twice, over some ten seconds. */
static void bt_search(void)
{
    if (IS_QUECTEL)
    {
        line("+QBTINQSTATE: 1");
    }

    for (uint32_t i = 0U; i <= fake.near_count; i++)
    {
        uint32_t    near = (i < fake.near_count) ? i : 0U;
        const char *text = fake.near[near].name;

        wait_us += 1500000U;

        if ((fake.near_count == 0U) || fake.near[near].away)
        {
            /* Nobody. */
        }
        else if (IS_SIM800)
        {
            line("+BTSCAN: 0,%u,\"%s\",%s,-55", (unsigned)(near + 1U), text, bt_address(near));
        }
        else if (IS_A7670)
        {
            line("+BTSCAN: 0,%u,%s,%s,178", (unsigned)(near + 1U), text, bt_address(near));
        }
        else if (IS_SIM7600)
        {
            line("+BTSCAN: 0, %u, %s, %s, 186", (unsigned)(near + 1U), text, bt_address(near));
        }
        else
        {
            line("+QBTINQUIRY: \"%s\",50,%s", bt_address(near), text);
        }
    }

    wait_us += 2500000U;

    if (!fake.bt_endless)
    {
        line("%s", IS_QUECTEL ? "+QBTINQSTATE: 0" : fake.bt_ok_late ? "+BTSCAN:1" : "+BTSCAN: 1");
    }
}

/* Both have made up their mind. */
static void bt_pair(uint32_t near, bool good)
{
    if (good && (bt_place(near) == 0U))
    {
        fake.bt_paired[fake.bt_paired_count] = near;
        fake.bt_paired_count++;
    }

    if (IS_QUECTEL)
    {
        line("+QBTBONDSTATE: \"%s\",%u", bt_address(near), good ? 2U : 0U);
    }
    else if (!good)
    {
        line("+BTPAIR: 0");
    }
    else if (IS_SIM800)
    {
        line("+BTPAIR: %lu,\"%s\",%s", (unsigned long)bt_place(near), fake.near[near].name, bt_address(near));
    }
    else
    {
        line(IS_A7670 ? "+BTPAIR: 1,%s,%s" : "+BTPAIR: 1, %s, %s", fake.near[near].name, bt_address(near));
    }
}

/* A connection is there, or could not be made. */
static void bt_link(uint32_t near, bool good, bool ours)
{
    fake.bt_linked = good ? near : FAKE_NEAR;
    bt_heard_word  = ours || !IS_SIM800 || fake.bt_plain;

    if (IS_QUECTEL)
    {
        if (good)
        {
            line("+QBTSPPSCON: \"%s\"", bt_address(near));
        }
    }
    else if (IS_SIM800)
    {
        if (good)
        {
            line("+BTCONNECT: 1,\"%s\",%s,\"SPP\"", fake.near[near].name, bt_address(near));
        }
        else
        {
            line("+BTCONNECT: 0");
        }
    }
    else if (good)
    {
        line(IS_A7670 ? "+BTSPPCONN: 1,990,%s" : "+BTSPPCONN: 1, 990, %s", bt_address(near));
    }
    else
    {
        line("%s", IS_A7670 ? "+BTSPPCONN: 1,7" : "+BTSPPCONN: 0");
    }
}

/* One that has paired wants to connect. */
static void bt_call(uint32_t near)
{
    if (IS_SIM800)
    {
        bt_calling = near;
        line("+BTCONNECTING: \"%s\",\"SPP\"", bt_address(near));
    }
    else
    {
        bt_link(near, true, false);
    }
}

static void bt_unlink(void)
{
    uint32_t near = fake.bt_linked;

    fake.bt_linked = FAKE_NEAR;

    if (IS_SIM800)
    {
        line("+BTDISCONN: \"%s\",%s,\"SPP\"", fake.near[near].name, bt_address(near));
    }
    else if (IS_SIM7600)
    {
        line("+BTSPPCONN: 0");
    }
    else
    {
        line("+QBTSPPSDCON: \"%s\"", bt_address(near));
    }
}

#if !IS_QUECTEL
/* We begin to pair with a device, and it may ask for something first. */
static void bt_meet(uint32_t near)
{
    const fake_near_t *device = &fake.near[near];

    slowly();

    if (IS_SIM800)
    {
        bt_asking = near;
        bt_ours   = true;
        line((device->pin != NULL) ? "+BTPAIRING: \"%s\",%s" : "+BTPAIRING: \"%s\",%s,263153", device->name,
             bt_address(near));
    }
    else if (device->pin != NULL)
    {
        /* A7670 has nothing for a PIN. */
        if (IS_A7670)
        {
            bt_pair(near, false);
        }
        else
        {
            bt_asking = near;
            bt_ours   = true;
            line("+BTPAIRING: 6, %s, %s", device->name, bt_address(near));
        }
    }
    else
    {
        /* Without a display and without keys it just works. */
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(3U, bt_mode, "it would ask for a code");
        bt_pair(near, !device->shy);
    }
}

/* The STM32 has said yes or no to a device. */
static void bt_decide(bool yes, const char *pin)
{
    uint32_t near = bt_asking;

    ends(near != FAKE_NEAR);

    if (near != FAKE_NEAR)
    {
        const fake_near_t *device = &fake.near[near];
        bool              good    = yes && !device->shy &&
                                    ((device->pin == NULL) || (strcmp(device->pin, pin) == 0));

        bt_asking = FAKE_NEAR;
        slowly();
        bt_pair(near, good);

        if (good && !bt_ours)
        {
            bt_call(near);
        }
    }
}
#endif

#if IS_SIM800
/* The bytes for the other device have come. */
static void bt_given(void)
{
    if (fake.send_says != NULL)
    {
        say(fake.send_says);
        fake.send_says = NULL;
    }
    else
    {
        TEST_ASSERT_TRUE((fake.bt_got_len + given_len) <= sizeof(fake.bt_got));
        memcpy(&fake.bt_got[fake.bt_got_len], given, given_len);
        fake.bt_got_len += given_len;
        line("SEND OK");
    }
}

static bool obey_bt(void)
{
    bool     done = is("AT+BT");
    unsigned a;
    unsigned b;
    char     text[64];

    if (!done || fake.bt_none)
    {
        if (done)
        {
            ends(false);
        }
    }
    else if (is_all("AT+BTSTATUS?"))
    {
        line("+BTSTATUS: %d", fake.bt_on ? (!bt_ready() ? 2 : (fake.bt_linked != FAKE_NEAR) ? 12 : 5)
                                         : ((now < bt_ready_at) ? 1 : 0));

        for (a = 0U; bt_ready() && (a < fake.bt_paired_count); a++)
        {
            line("P: %u,\"%s\",%s", a + 1U, fake.near[fake.bt_paired[a]].name, bt_address(fake.bt_paired[a]));
        }

        ends(true);
    }
    else if (sscanf(told, "AT+BTPOWER=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE_MESSAGE((a == 1U) != fake.bt_on, "it is so already");
        TEST_ASSERT_TRUE_MESSAGE(now >= bt_ready_at, "it is still at the last one");
        ends(true);
        bt_power(a == 1U);
    }
    else if (sscanf(told, "AT+BTHOST=%63[^\"]", text) == 1)
    {
        TEST_ASSERT_TRUE(strlen(text) <= 18U);
        (void)snprintf(fake.bt_name, sizeof(fake.bt_name), "%s", text);
        ends(bt_ready());
    }
    else if (is_all("AT+BTPAIRCFG=0") || (sscanf(told, "AT+BTPAIRCFG=1,%7[0-9]", text) == 1))
    {
        if (!fake.firmware_old)
        {
            (void)snprintf(bt_next_pin, sizeof(bt_next_pin), "%.7s", is_all("AT+BTPAIRCFG=0") ? "" : text);
        }

        ends(!fake.firmware_old);
    }
    else if (is_all("AT+BTVIS=1") || is_all("AT+BTSPPGET=0"))
    {
        fake.bt_visible = fake.bt_visible || is_all("AT+BTVIS=1");
        ends(bt_ready());
    }
    else if (is_all("AT+BTSCAN=1,10"))
    {
        ends(bt_ready());
        bt_search();
    }
    else if (is_all("AT+BTSCAN=0"))
    {
        ends(true);
        line("+BTSCAN: 2");
    }
    else if (sscanf(told, "AT+BTPAIR=0,%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a > 0U) && (a <= fake.near_count));
        ends(bt_place(a - 1U) == 0U);
        bt_meet(a - 1U);
    }
    else if (sscanf(told, "AT+BTPAIR=1,%u", &a) == 1)
    {
        TEST_ASSERT_TRUE(a <= 1U);
        bt_decide(a == 1U, "");
    }
    else if (sscanf(told, "AT+BTPAIR=2,%63s", text) == 1)
    {
        bt_decide(true, text);
    }
    else if (is_all("AT+BTUNPAIR=0"))
    {
        fake.bt_paired_count = 0U;
        ends(true);
    }
    else if (sscanf(told, "AT+BTCONNECT=%u,%u", &a, &b) == 2)
    {
        TEST_ASSERT_EQUAL_UINT32(4U, b);
        TEST_ASSERT_TRUE((a > 0U) && (a <= fake.bt_paired_count));
        ends(fake.bt_linked == FAKE_NEAR);
        slowly();
        a = fake.bt_paired[a - 1U];
        bt_link(a, !fake.near[a].away && !fake.near[a].closed, true);
    }
    else if (sscanf(told, "AT+BTACPT=%u", &a) == 1)
    {
        ends(true);

        if (bt_calling != FAKE_NEAR)
        {
            b          = bt_calling;
            bt_calling = FAKE_NEAR;
            slowly();

            if (a == 1U)
            {
                bt_link(b, true, false);
            }
        }
    }
    else if (sscanf(told, "AT+BTDISCONN=%u", &a) == 1)
    {
        TEST_ASSERT_EQUAL_UINT32(1U, a);
        ends(fake.bt_linked != FAKE_NEAR);
        slowly();
        bt_unlink();
    }
    else if (sscanf(told, "AT+BTSPPSEND=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a > 0U) && (a <= 1024U));

        if ((fake.bt_linked != FAKE_NEAR) && bt_heard_word)
        {
            say("\r\n> ");
            want(a, bt_given);
        }
        else
        {
            ends(false);
        }
    }
    else
    {
        done = false;
    }

    return done;
}
#elif IS_QUECTEL
static bool obey_bt(void)
{
    bool        done = is("AT+QBT");
    unsigned    a;
    uint32_t    near = FAKE_NEAR;
    const char *text = strchr(told, '"');

    if (!done || fake.bt_none)
    {
        if (done)
        {
            ends(false);
        }
    }
    else if (is_all("AT+QBTPWR?"))
    {
        line("+QBTPWR: %u", fake.bt_on ? 4U : 0U);
        ends(true);
    }
    else if (sscanf(told, "AT+QBTPWR=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a == 0U) || (a == 4U));
        fake.bt_visible = false;
        bt_power(a == 4U);

        /* It answers once that is done. */
        bt_ready_at = now;
        wait_us     = 700000U;
        ends(true);
    }
    else if (is("AT+QBTNAME=0,\"") && (told[told_len - 1U] == '"'))
    {
        (void)snprintf(fake.bt_name, sizeof(fake.bt_name), "%.*s", (int)(told_len - 15U), &text[1]);
        ends(bt_ready());
    }
    else if (is_all("AT+QBTSCANMODE=3"))
    {
        fake.bt_visible = true;
        ends(bt_ready());
    }
    else if (is_all("AT+QBTINQUIRY=1"))
    {
        ends(bt_ready());
        bt_search();
    }
    else if (is_all("AT+QBTINQUIRY=0"))
    {
        ends(true);
    }
    else if (is("AT+QBTSPPCONN=\"") && (told_len == 28U))
    {
        for (a = 0U; a < fake.near_count; a++)
        {
            near = (strncmp(&text[1], bt_address(a), 12U) == 0) ? a : near;
        }

        ends(fake.bt_linked == FAKE_NEAR);
        slowly();

        if ((near != FAKE_NEAR) && !fake.near[near].away)
        {
            bt_pair(near, !fake.near[near].shy);
            bt_link(near, !fake.near[near].shy && !fake.near[near].closed, true);
        }
    }
    else if (is_all("AT+QBTSPPDISCONN"))
    {
        ends(fake.bt_linked != FAKE_NEAR);
        bt_unlink();
    }
    else if (is("AT+QBTSPPSENDDATA=\"") && (told[told_len - 1U] == '"'))
    {
        given_len = told_len - 20U;
        TEST_ASSERT_TRUE((given_len > 0U) && (given_len <= 255U));
        TEST_ASSERT_TRUE(strchr(&text[1], '"') == &told[told_len - 1U]);
        memcpy(&fake.bt_got[fake.bt_got_len], &text[1], given_len);
        fake.bt_got_len += (fake.bt_linked != FAKE_NEAR) ? given_len : 0U;
        ends(fake.bt_linked != FAKE_NEAR);
    }
    else
    {
        done = false;
    }

    return done;
}
#else
static void bt_forget(uint32_t place)
{
    fake.bt_paired_count--;
    memmove(&fake.bt_paired[place - 1U], &fake.bt_paired[place],
            (fake.bt_paired_count + 1U - place) * sizeof(fake.bt_paired[0]));
}

/* Two hexadecimal digits, or the test fails. */
static uint8_t bt_hex(const char *text)
{
    unsigned byte;

    TEST_ASSERT_EQUAL_INT(1, sscanf(text, "%2x", &byte));

    return (uint8_t)byte;
}

static bool obey_bt(void)
{
    bool        done = is("AT+BT");
    unsigned    a;
    unsigned    b;
    char        text[64] = "";
    const char *next;

    if (!done || fake.bt_none)
    {
        if (done)
        {
            ends(false);
        }
    }
    else if (is_all("AT+BTPOWER?"))
    {
        line("+BTPOWER: %d", fake.bt_on ? 1 : 0);
        ends(true);
    }
    else if (sscanf(told, "AT+BTPOWER=%u", &a) == 1)
    {
        ends(true);
        bt_power(a == 1U);
        fake.bt_visible = (a == 1U);
    }
    else if (sscanf(told, IS_A7670 ? "AT+BTHOST=%63[^\"]" : "AT+BTHOST=\"%63[^\"]\"", text) == 1)
    {
        /* A7670 takes it at any time, but not for now. */
        TEST_ASSERT_TRUE(!IS_A7670 || !fake.bt_on);
        (void)snprintf(fake.bt_name, sizeof(fake.bt_name), "%s", text);
        ends(IS_A7670 || bt_ready());
    }
    else if (sscanf(told, "AT+BTIOCAP=%u", &bt_next_mode) == 1)
    {
        TEST_ASSERT_TRUE(!IS_A7670 || !fake.bt_on);
        bt_mode = IS_A7670 ? bt_mode : bt_next_mode;
        line("+BTIOCAP: 1");
        ends(IS_A7670 || bt_ready());
    }
    else if (is_all("AT+BTSPPSRV=1"))
    {
        bt_serves = bt_ready();

        if (IS_A7670 && bt_serves)
        {
            line("+BTSPPSRV: 1");
        }

        ends(bt_serves);

        if (!IS_A7670 && bt_serves)
        {
            slowly();
            line("+BTSPPSRV: 1");
        }
    }
    else if (is_all("AT+BTSCAN=1,0,10"))
    {
        if (!fake.bt_ok_late)
        {
            ends(bt_ready());
        }

        bt_search();

        if (fake.bt_ok_late)
        {
            ends(bt_ready());
        }
    }
    else if (is_all("AT+BTSCAN=0"))
    {
        ends(true);
    }
    else if (sscanf(told, "AT+BTPAIR=0,%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a > 0U) && (a <= fake.near_count));
        ends(true);
        bt_meet(a - 1U);
    }
    else if (sscanf(told, "AT+BTPAIR=%u,%u,%63s", &a, &b, text) >= 2)
    {
        TEST_ASSERT_TRUE((a <= 3U) || (a == 6U));
        bt_decide(b == 1U, text);
    }
    else if (is_all("AT+BTPAIRED?"))
    {
        ends(true);
        slowly();

        for (a = 0U; a < fake.bt_paired_count; a++)
        {
            line(IS_A7670 ? "+BTPAIRED: %u,%u,%s,%s" : "+BTPAIRED: %u, %u, %s, %s",
                 (unsigned)fake.bt_paired_count, a + 1U, fake.near[fake.bt_paired[a]].name,
                 bt_address(fake.bt_paired[a]));
        }
    }
    else if (sscanf(told, "AT+BTUNPAIR=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a > 0U) && (a <= fake.bt_paired_count) && (fake.bt_linked == FAKE_NEAR));
        bt_forget(a);
        ends(true);
        line("+BTUNPAIR: 1");
    }
    else if (sscanf(told, "AT+BTSPPCONN=1,%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a > 0U) && (a <= fake.bt_paired_count));
        ends(fake.bt_linked == FAKE_NEAR);
        slowly();
        a = fake.bt_paired[a - 1U];
        bt_link(a, !fake.near[a].away && !fake.near[a].closed, true);
    }
    else if (is_all("AT+BTSPPCONN=0"))
    {
        ends(fake.bt_linked != FAKE_NEAR);
        slowly();
        bt_unlink();
    }
    else if (is(IS_A7670 ? "AT+BTSPPSEND={non-ascii}\"" : "AT+BTSPPSEND="))
    {
        next = &told[IS_A7670 ? 25 : 13];
        a    = IS_A7670 ? 2U : 4U;
        b    = (unsigned)strspn(next, "0123456789ABCDEF") / a;
        TEST_ASSERT_TRUE((b > 0U) && ((b * a) <= 400U));
        TEST_ASSERT_EQUAL_STRING(IS_A7670 ? "\"" : "", &next[b * a]);

        for (; (fake.bt_linked != FAKE_NEAR) && (b > 0U); b--)
        {
            TEST_ASSERT_TRUE(IS_A7670 || (bt_hex(next) == 0U));
            fake.bt_got[fake.bt_got_len] = bt_hex(&next[a - 2U]);
            fake.bt_got_len++;
            next = &next[a];
        }

        ends(fake.bt_linked != FAKE_NEAR);

        if (fake.bt_linked != FAKE_NEAR)
        {
            slowly();
            line("+BTSPPSEND: 1");
        }
    }
    else
    {
        done = false;
    }

    return done;
}
#endif

uint32_t fake_near(const char *near_name, const char *address, const char *pin)
{
    fake_near_t *device = &fake.near[fake.near_count];

    TEST_ASSERT_TRUE(fake.near_count < FAKE_NEAR);
    device->name    = near_name;
    device->address = address;
    device->pin     = pin;
    fake.near_count++;

    return fake.near_count - 1U;
}

void fake_bt_connect(uint32_t near, const char *pin)
{
    wait_us = 0U;
    TEST_ASSERT_TRUE_MESSAGE(bt_ready() && fake.bt_visible && (IS_SIM800 || IS_QUECTEL || bt_serves),
                             "nobody can see it");

    if (bt_place(near) != 0U)
    {
        bt_call(near);
    }
    else if (IS_SIM800 && (fake.bt_pin[0] == '\0'))
    {
        /* It wants to know whether that is right. */
        bt_asking = near;
        bt_ours   = false;
        line("+BTPAIRING: \"%s\",%s,263153", fake.near[near].name, bt_address(near));
    }
    else
    {
        bool good = (pin == NULL) ? (fake.bt_pin[0] == '\0') : (strcmp(pin, fake.bt_pin) == 0);

        bt_pair(near, good);

        if (good)
        {
            bt_call(near);
        }
    }
}

void fake_bt_send(const void *data, size_t len)
{
    const uint8_t *bytes = data;
    size_t        most   = IS_A7670 ? 200U : IS_SIM7600 ? 50U : IS_QUECTEL ? 255U : 1000U;

    wait_us = 0U;
    TEST_ASSERT_TRUE(fake.bt_linked != FAKE_NEAR);

    if (!bt_heard_word)
    {
        /* Until then it takes everything for commands, and tells nobody. */
        bt_heard_word = (len == strlen(FAKE_WORD)) && (memcmp(data, FAKE_WORD, len) == 0);
        len           = bt_heard_word ? len : 0U;
    }

    while (len > 0U)
    {
        size_t part = (len < most) ? len : most;

        if (IS_SIM800 || IS_A7670)
        {
            char head[32];

            (void)snprintf(head, sizeof(head), IS_SIM800 ? "\r\n+BTSPPDATA: 1,%u," : "\r\n+BTSPPRECV: %u,",
                           (unsigned)part);
            say(head);
            say_bytes(bytes, part);
            say("\r\n");
        }
        else if (IS_SIM7600)
        {
            char text[256];
            int  used = snprintf(text, sizeof(text), "\r\n+BTSPPRECV: %u, ", (unsigned)(part * 2U));

            for (size_t i = 0U; i < part; i++)
            {
                used += snprintf(&text[used], sizeof(text) - (size_t)used, "%04X", bytes[i]);
            }

            say(text);
            say("\r\n");
        }
        else
        {
            say("\r\n+QBTSPPREVDATA: \"");
            say_bytes(bytes, part);
            say("\"\r\n");
        }

        bytes = &bytes[part];
        len  -= part;
    }
}

void fake_bt_close(void)
{
    wait_us = 0U;
    bt_unlink();
}

#if (CELL_MODULE == CELL_MODULE_SIM800)
static bool obey_module(void)
{
    static const char *const good[] =
    {
        "AT+CIPMUX=1", "AT+DDET=0", "AT+DDET=1", "AT+CGATT=1", "AT+SAPBR=1,1", "AT+SAPBR=0,1",
        "AT+CNTPCID=1", NULL,
    };
    bool        done = true;
    unsigned    a;
    unsigned    b;
    unsigned    c;
    char        text[64];
    char        kind[4];
    fake_file_t *file;

    if (is_one(good) || is("AT+CSTT=\"") || is("AT+SAPBR=3,1,\"") || is("AT+CNTP=\""))
    {
        ends(true);
    }
    else if (is_all("AT+CLTS?"))
    {
        line("+CLTS: %d", fake.saved_clts ? 1 : 0);
        ends(true);
    }
    else if (is_all("AT+CLTS=1"))
    {
        ends(true);
    }
    else if (is_all("AT&W"))
    {
        fake.saved_clts = true;
        fake.saved_creg = (fake.creg_mode != 0U);
        ends(true);
    }
    else if (is_all("AT+CPOWD=1"))
    {
        slowly();
        line("NORMAL POWER DOWN");
        off_at = now + wait_us + 1000000U;
    }
    else if (is_all("AT+CNTP"))
    {
        ends(true);
        slowly();
        line("+CNTP: 1");
    }
    else if (is_all("AT+CIPSHUT"))
    {
        drop_connections(FAKE_CONNECTIONS);
        fake.online = false;
        line("SHUT OK");
    }
    else if (is_all("AT+CIPRXGET=1"))
    {
        fake.gives = true;
        ends(true);
    }
    else if (is_all("AT+CIICR"))
    {
        slowly();
        ends(!fake.online);
        fake.online = true;
    }
    else if (is_all("AT+CIFSR"))
    {
        line("%s", fake.online ? "10.7.157.1" : "ERROR");
    }
    else if ((sscanf(told, "AT+CIPSSL=%u", &a) == 1) || (sscanf(told, "AT+SSLOPT=0,%u", &a) == 1))
    {
        if (is("AT+SSLOPT"))
        {
            fake.tls_checks = (a == 0U);
        }
        else
        {
            fake.tls_on = (a == 1U);
        }

        ends(!fake.firmware_old);
    }
    else if (sscanf(told, "AT+CIPSTART=%u,\"%3s\",\"%63[^\"]\",%u", &a, kind, text, &b) == 4)
    {
        TEST_ASSERT_TRUE(a <= 5U);
        ends(fake.online);

        if (fake.online)
        {
            slowly();
            b = connect_to(a, text, b, fake.tls_on, is_udp(kind));

            if (is_udp(kind))
            {
                fake.connections[a].anybody = (fake.udp_mode[a] == 1U);
                fake.connections[a].local   = fake.udp_port[a];
            }

            line("%u, CONNECT %s", a, (b == 0U) ? "OK" : "FAIL");
        }
    }
    else if (sscanf(told, "AT+CIPUDPMODE=%u,2,\"%15[0-9.]\",%u", &a, text, &b) == 3)
    {
        if (fake.connections[a].open && fake.connections[a].anybody)
        {
            send_to(a, text, b);
            ends(true);
        }
        else
        {
            line("+CME ERROR: 3");
        }
    }
    else if ((sscanf(told, "AT+CIPUDPMODE=%u,%u", &a, &b) == 2) && (b < 2U))
    {
        TEST_ASSERT_TRUE((a <= 5U) && !fake.connections[a].open);
        fake.udp_mode[a] = fake.firmware_old ? 0U : b;
        ends(!fake.firmware_old);
    }
    else if (sscanf(told, "AT+CLPORT=%u,\"UDP\",%u", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE((a <= 5U) && !fake.connections[a].open);
        fake.udp_port[a] = b;
        ends(true);
    }
    else if (is_all("AT+CIPSRIP=1"))
    {
        fake.says_sender = true;
        ends(true);
    }
    else if (sscanf(told, "AT+CIPSERVER=1,%u", &a) == 1)
    {
        /* Not once there is a connection. */
        for (c = 0U; (c < 6U) && !fake.connections[c].open; c++)
        {
        }

        if (fake.online && (fake.listens == 0U) && (c == 6U))
        {
            fake.listens = a;
            ends(true);
            line("SERVER OK");
        }
        else
        {
            line("+CME ERROR: 3");
        }
    }
    else if (is_all("AT+CIPSERVER=0"))
    {
        ends(fake.listens != 0U);

        if (fake.listens != 0U)
        {
            fake.listens = 0U;
            line("SERVER CLOSE");
        }
    }
    else if (sscanf(told, "AT+CIPSEND=%u,%u", &a, &b) == 2)
    {
        if (fake.connections[a].open)
        {
            TEST_ASSERT_TRUE((b > 0U) && (b <= 1460U));
            number = a;
            say("\r\n> ");
            want(b, server_given);
        }
        else
        {
            line("+CME ERROR: 3");
        }
    }
    else if (sscanf(told, "AT+CIPRXGET=2,%u,%u", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE((b > 0U) && (b <= 1460U));

        if (fake.connections[a].open || (fake.connections[a].in_len > 0U))
        {
            b = (fake.connections[a].in_len < b) ? fake.connections[a].in_len : b;

            if (fake.connections[a].packet_count > 0U)
            {
                /* A packet at a time, as each has a sender. */
                b = (fake.connections[a].packets[0].len < b) ? fake.connections[a].packets[0].len : b;
            }

            c = (unsigned)(fake.connections[a].in_len - b);

            if (fake.says_sender && (fake.connections[a].packet_count > 0U))
            {
                line("+CIPRXGET: 2,%u,%u,%u,%s:%u", a, b, c, fake.connections[a].packets[0].from,
                     (unsigned)fake.connections[a].packets[0].port);
            }
            else
            {
                line("+CIPRXGET: 2,%u,%u,%u", a, b, c);
            }

            say_bytes(fake.connections[a].in, b);
            take_bytes(a, b);
            ends(true);
        }
        else
        {
            line("+CME ERROR: 3");
        }
    }
    else if (sscanf(told, "AT+CIPCLOSE=%u,1", &a) == 1)
    {
        if (fake.connections[a].open)
        {
            fake.connections[a].open = false;
            line("%u, CLOSE OK", a);
        }
        else
        {
            line("+CME ERROR: 3");
        }
    }
    else if (sscanf(told, "AT+SSLSETCERT=\"C:\\User\\%63[^\"]\"", text) == 1)
    {
        file = fake_file(text, false);
        ends(true);
        line("+SSLSETCERT: %d", ((file != NULL) && (memcmp(file->data, "-----BEGIN", 10U) == 0)) ? 0 : 1);
    }
    else if (sscanf(told, "AT+FSDEL=C:\\User\\%63s", text) == 1)
    {
        ends(file_delete(text));
    }
    else if (sscanf(told, "AT+FSCREATE=C:\\User\\%63s", text) == 1)
    {
        ends(fake_file(text, true) != NULL);
    }
    else if (sscanf(told, "AT+FSWRITE=C:\\User\\%63[^,],0,%u,%u", name, &a, &b) == 3)
    {
        offset = 0U;
        say("\r\n>");
        want(a, file_given);
    }
    else if (sscanf(told, "AT+FSFLSIZE=C:\\User\\%63s", text) == 1)
    {
        file = fake_file(text, false);

        if (file != NULL)
        {
            line("+FSFLSIZE: %lu", (unsigned long)file->size);
        }

        ends(file != NULL);
    }
    else if (sscanf(told, "AT+FSREAD=C:\\User\\%63[^,],1,%u,%u", text, &a, &b) == 3)
    {
        file = fake_file(text, false);
        TEST_ASSERT_NOT_NULL(file);
        TEST_ASSERT_TRUE((a > 0U) && ((a + b) <= file->size));
        say(fake.front ? "\r\n" : "");
        say_bytes(&file->data[b], a);
        ends(true);
    }
    else if (sscanf(told, "AT+CREC=1,\"C:\\User\\%63[^\"]\",%u", text, &a) == 2)
    {
        fake.recording = true;
        ends(true);
    }
    else if (is_all("AT+CREC=2"))
    {
        TEST_ASSERT_TRUE(fake.recording);
        fake.recording = false;
        ends(true);
        line("+CREC: 2,3,4096");
    }
    else if (sscanf(told, "AT+CREC=4,\"C:\\User\\%63[^\"]\",0,%u", text, &c) == 2)
    {
        fake.playing = true;
        ends(true);
    }
    else if (is_all("AT+CREC=5"))
    {
        TEST_ASSERT_TRUE(fake.playing);
        fake.playing = false;
        ends(true);
        line("+CREC: 0");
    }
    else
    {
        done = false;
    }

    return done;
}
#elif (CELL_MODULE == CELL_MODULE_QUECTEL)
static bool obey_module(void)
{
    static const char *const good[] =
    {
        "AT+QURCCFG=\"urcport\",\"uart1\"", "AT+CTZU=3", "AT+QTONEDET=1",
        "AT+QSSLCFG=\"sslversion\",1,4", "AT+QSSLCFG=\"ciphersuite\",1,0XFFFF",
        "AT+QSSLCFG=\"ignorelocaltime\",1,1", "AT+QSSLCFG=\"sni\",1,1", NULL,
    };
    bool        done = true;
    bool        tls  = is("AT+QSSL");
    unsigned    a;
    unsigned    b;
    unsigned    c;
    char        text[64];
    char        kind[4] = "TCP";
    fake_file_t *file;

    if (is_one(good) || is("AT+QICSGP=1,1,\""))
    {
        ends(true);
    }
    else if (is_all("AT+QPOWD=1"))
    {
        ends(true);
        slowly();
        line("POWERED DOWN");
        off_at = now + wait_us + 1000000U;
    }
    else if (sscanf(told, "AT+QNTP=1,\"%63[^\"]\",123,1", text) == 1)
    {
        ends(true);
        slowly();
        line("+QNTP: 0,\"2026/12/27,10:35:33+14\"");
    }
    else if (is_all("AT+QIDEACT=1") || is_all("AT+QIACT=1"))
    {
        slowly();
        ends(is_all("AT+QIDEACT=1") || !fake.online);
        fake.online = is_all("AT+QIACT=1");
        drop_connections(FAKE_CONNECTIONS);
    }
    else if (is_all("AT+QIACT?"))
    {
        if (fake.online)
        {
            line("+QIACT: 1,1,1,\"10.7.157.1\"");
        }

        ends(true);
    }
    else if (sscanf(told, "AT+QSSLCFG=\"seclevel\",1,%u", &a) == 1)
    {
        fake.tls_checks = (a == 1U);
        ends(true);
    }
    else if (sscanf(told, "AT+QSSLCFG=\"cacert\",1,\"%63[^\"]\"", text) == 1)
    {
        ends(fake_file(text, false) != NULL);
    }
    else if ((sscanf(told, "AT+QIOPEN=1,%u,\"%3s\",\"%63[^\"]\",%u,0,0", &a, kind, text, &b) == 4) ||
             (sscanf(told, "AT+QSSLOPEN=1,1,%u,\"%63[^\"]\",%u,0", &a, text, &b) == 3))
    {
        TEST_ASSERT_TRUE(a <= 11U);
        ends(fake.online);

        if (fake.online)
        {
            slowly();
            b = connect_to(a, text, b, tls, is_udp(kind));
            line("+%s: %u,%u", tls ? "QSSLOPEN" : "QIOPEN", a, b);
        }
    }
    else if (sscanf(told, "AT+QIOPEN=1,%u,\"UDP SERVICE\",\"127.0.0.1\",0,%u,0", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE((a <= 11U) && (b > 0U));
        ends(fake.online);

        if (fake.online)
        {
            c                           = connect_to(a, "", 0U, false, true);
            fake.connections[a].anybody = true;
            fake.connections[a].local   = b;
            line("+QIOPEN: %u,%u", a, c);
        }
    }
    else if (sscanf(told, "AT+QIOPEN=1,%u,\"TCP LISTENER\",\"127.0.0.1\",0,%u,0", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE((a == 11U) && (b > 0U));
        TEST_ASSERT_FALSE_MESSAGE(fake.connections[a].open, "a number that is in use");
        ends(fake.online);

        if (fake.online)
        {
            /* It is taken, and not one of those that bytes come from. */
            memset(&fake.connections[a], 0, sizeof(fake.connections[a]));
            fake.connections[a].open = true;
            fake.listens             = (fake.refuse == 0U) ? b : 0U;
            line("+QIOPEN: %u,%lu", a, (unsigned long)fake.refuse);
        }
    }
    else if ((sscanf(told, "AT+QISEND=%u,%u", &a, &b) == 2) ||
             (sscanf(told, "AT+QSSLSEND=%u,%u", &a, &b) == 2))
    {
        c = 0U;
        TEST_ASSERT_EQUAL_MESSAGE(sscanf(told, "AT+QISEND=%u,%u,\"%15[0-9.]\",%u", &a, &b, text, &c) == 4,
                                  fake.connections[a].anybody, "where to, or an address it knows");

        if (c > 0U)
        {
            send_to(a, text, c);
        }

        if (fake.connections[a].open && (fake.connections[a].tls == tls) && !fake.connections[a].over)
        {
            TEST_ASSERT_TRUE((b > 0U) && (b <= 1460U));
            number = a;
            say("\r\n> ");
            want(b, server_given);
        }
        else
        {
            ends(false);
        }
    }
    else if ((sscanf(told, "AT+QIRD=%u,%u", &a, &b) == 2) || (sscanf(told, "AT+QSSLRECV=%u,%u", &a, &b) == 2))
    {
        TEST_ASSERT_TRUE((b > 0U) && (b <= 1500U));
        TEST_ASSERT_FALSE_MESSAGE(fake.connections[a].anybody, "this one gives whole packets");

        if (fake.connections[a].open && (fake.connections[a].tls == tls))
        {
            b = (fake.connections[a].in_len < b) ? fake.connections[a].in_len : b;
            line("+%s: %u", tls ? "QSSLRECV" : "QIRD", b);
            say_bytes(fake.connections[a].in, b);
            take_bytes(a, b);
            ends(true);
        }
        else
        {
            ends(false);
        }
    }
    else if (sscanf(told, "AT+QIRD=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE_MESSAGE(fake.connections[a].anybody, "this one wants to know how much");

        if (fake.connections[a].packet_count > 0U)
        {
            b = fake.connections[a].packets[0].len;
            line("+QIRD: %u,\"%s\",%u", b, fake.connections[a].packets[0].from,
                 (unsigned)fake.connections[a].packets[0].port);
            say_bytes(fake.connections[a].in, b);
            take_bytes(a, b);
        }
        else
        {
            line("+QIRD: 0");
        }

        ends(fake.connections[a].open);
    }
    else if ((sscanf(told, "AT+QICLOSE=%u", &a) == 1) || (sscanf(told, "AT+QSSLCLOSE=%u", &a) == 1))
    {
        fake.listens             = (a == 11U) ? 0U : fake.listens;
        fake.connections[a].open = false;
        ends(true);
    }
    else if (sscanf(told, "AT+QFDEL=\"%63[^\"]\"", text) == 1)
    {
        if (file_delete(text))
        {
            ends(true);
        }
        else
        {
            line("+CME ERROR: 418");
        }
    }
    else if (sscanf(told, "AT+QFUPL=\"%63[^\"]\",%u,%u", name, &a, &b) == 3)
    {
        TEST_ASSERT_NULL_MESSAGE(fake_file(name, false), "it is there already");
        offset = 0U;
        line("CONNECT");
        want(a, file_given);
    }
    else if (sscanf(told, "AT+QFLST=\"%63[^\"]\"", text) == 1)
    {
        file = fake_file(text, false);

        if (file != NULL)
        {
            line("+QFLST: \"UFS:%s\",%lu", text, (unsigned long)file->size);
            ends(true);
        }
        else
        {
            line("+CME ERROR: 418");
        }
    }
    else if (sscanf(told, "AT+QFOPEN=\"%63[^\"]\",2", name) == 1)
    {
        TEST_ASSERT_NOT_NULL(fake_file(name, false));
        TEST_ASSERT_EQUAL_UINT32(0U, opened);
        opened = 1027U;
        offset = 0U;
        line("+QFOPEN: %lu", (unsigned long)opened);
        ends(true);
    }
    else if (sscanf(told, "AT+QFSEEK=%u,%u,0", &a, &b) == 2)
    {
        offset = b;
        ends(a == opened);
    }
    else if (sscanf(told, "AT+QFREAD=%u,%u", &a, &b) == 2)
    {
        file = fake_file(name, false);
        TEST_ASSERT_EQUAL_UINT32(opened, a);
        TEST_ASSERT_TRUE((offset + b) <= file->size);
        line("CONNECT %u", b);
        say_bytes(&file->data[offset], b);
        ends(true);
    }
    else if (sscanf(told, "AT+QFCLOSE=%u", &a) == 1)
    {
        ends(a == opened);
        opened = 0U;
    }
    else if (sscanf(told, "AT+QAUDRD=1,\"%63[^\"]\",%u,%u", text, &a, &b) == 3)
    {
        TEST_ASSERT_TRUE((a == 3U) || (a == 13U));
        TEST_ASSERT_NULL_MESSAGE(fake_file(text, false), "it is there already");
        fake.recording = true;
        ends(true);
    }
    else if (is_all("AT+QAUDRD=0"))
    {
        TEST_ASSERT_TRUE(fake.recording);
        fake.recording = false;
        ends(true);
    }
    else if (sscanf(told, "AT+QPSND=1,\"%63[^\"]\",0,%u,%u", text, &b, &c) == 3)
    {
        fake.playing = true;
        ends(true);
    }
    else if (is_all("AT+QPSND=0"))
    {
        TEST_ASSERT_TRUE(fake.playing);
        fake.playing = false;
        ends(true);
        line("+QPSND: 0");
    }
    else
    {
        done = false;
    }

    return done;
}
#else
/* What SIM7600 and A7670 call the drive with the files. */
#define DRIVE   (IS_A7670 ? 'C' : 'E')

static bool obey_module(void)
{
    static const char *const good[] =
    {
        "AT+CTZU=1", "AT+CSSLCFG=\"sslversion\",0,4", "AT+CSSLCFG=\"ignorelocaltime\",0,1",
        "AT+CSSLCFG=\"enableSNI\",0,1", "AT+CCHSSLCFG=0,0", "AT+CCHSSLCFG=1,0", "AT+CGAUTH=1,0", NULL,
    };
    bool        done = true;
    unsigned    a;
    unsigned    b;
    unsigned    c;
    char        letter;
    char        text[64];
    fake_file_t *file;

    if (is_one(good) || is("AT+CGDCONT=1,\"IP\",\"") || is("AT+CGAUTH=1,1,\"") || is("AT+CNTP=\""))
    {
        ends(true);
    }
    else if (is_all("AT+CPOF"))
    {
        ends(true);
        off_at = now + 2000000U;
    }
    else if (is_all("AT+CNTP"))
    {
        ends(true);
        slowly();
        line("+CNTP: 0");
    }
    else if (is_all("AT+CIPRXGET=1"))
    {
        fake.gives = true;
        ends(true);
    }
    else if (is_all("AT+NETOPEN"))
    {
        if (fake.online)
        {
            line("+IP ERROR: Network is already opened");
        }

        ends(!fake.online);

        if (!fake.online)
        {
            slowly();
            fake.online = true;
            line("+NETOPEN: 0");
        }
    }
    else if (is_all("AT+NETCLOSE"))
    {
        if (fake.online)
        {
            drop_connections(TLS_FIRST);
            fake.online = false;
            ends(true);
            slowly();
            line("+NETCLOSE: 0");
        }
        else
        {
            line("+NETCLOSE: 2");
            ends(false);
        }
    }
    else if (is_all("AT+IPADDR"))
    {
        line(fake.online ? "+IPADDR: 10.7.157.1" : "+IP ERROR: Network not opened");
        ends(fake.online);
    }
    else if (sscanf(told, "AT+CIPOPEN=%u,\"TCP\",\"%63[^\"]\",%u", &a, text, &b) == 3)
    {
        TEST_ASSERT_TRUE(a < TLS_FIRST);
        ends(fake.online);

        if (fake.online)
        {
            slowly();
            line("+CIPOPEN: %u,%lu", a, (unsigned long)connect_to(a, text, b, false, false));
        }
    }
    else if (sscanf(told, "AT+CIPOPEN=%u,\"UDP\",,,%u", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE(a < TLS_FIRST);

        for (c = 0U; c < TLS_FIRST; c++)
        {
            TEST_ASSERT_FALSE_MESSAGE(fake.connections[c].open && (fake.connections[c].local == b),
                                      "a port that is in use");
        }

        /* The other way round than with TCP: the OK comes last. */
        if (fake.online)
        {
            line("+CIPOPEN: %u,%lu", a, (unsigned long)connect_to(a, "", 0U, false, true));
            fake.connections[a].local   = b;
            fake.connections[a].anybody = true;
        }

        ends(fake.online && (fake.refuse == 0U));
    }
    else if (sscanf(told, "AT+CDNSGIP=\"%63[^\"]\"", text) == 1)
    {
        slowly();
        line("+CDNSGIP: 1,\"%s\",\"" FAKE_ADDRESS "\"", text);
        ends(true);
    }
    else if (sscanf(told, "AT+CIPSEND=%u,%u", &a, &b) == 2)
    {
        /* Packets need an address each time, and TCP knows its own. */
        done = (sscanf(told, "AT+CIPSEND=%u,%u,\"%15[0-9.]\",%u", &a, &b, text, &c) == 4);
        TEST_ASSERT_EQUAL_MESSAGE(done, strchr(told, '"') != NULL, "not an address");
        TEST_ASSERT_EQUAL(done, fake.connections[a].udp);

        if (done)
        {
            send_to(a, text, c);
        }

        done = true;

        if (fake.connections[a].open)
        {
            TEST_ASSERT_TRUE((b > 0U) && (b <= 1500U));
            number = a;
            say("\r\n>");
            want(b, server_given);
        }
        else
        {
            line("+CIPERROR: 4");
            ends(false);
        }
    }
    else if (sscanf(told, "AT+CIPRXGET=4,%u", &a) == 1)
    {
        if (fake.connections[a].open || (fake.connections[a].in_len > 0U))
        {
            line("+CIPRXGET: 4,%u,%lu", a, (unsigned long)fake.connections[a].in_len);
            ends(true);
        }
        else
        {
            line("+IP ERROR: No data");
            ends(false);
        }
    }
    else if (sscanf(told, "AT+CIPRXGET=2,%u,%u", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE((b > 0U) && (b <= 1500U));

        if (fake.connections[a].in_len > 0U)
        {
            b = (fake.connections[a].in_len < b) ? fake.connections[a].in_len : b;
            line("+CIPRXGET: 2,%u,%u,%u", a, b, (unsigned)(fake.connections[a].in_len - b));
            say_bytes(fake.connections[a].in, b);
            take_bytes(a, b);
            ends(true);
        }
        else
        {
            line("+IP ERROR: No data");
            ends(false);
        }
    }
    else if (sscanf(told, "AT+CIPCLOSE=%u", &a) == 1)
    {
        /* The other way round again. */
        if (!fake.connections[a].udp)
        {
            ends(fake.connections[a].open);
        }

        line("+CIPCLOSE: %u,%u", a, fake.connections[a].open ? 0U : 4U);

        if (fake.connections[a].udp)
        {
            ends(fake.connections[a].open);
        }

        fake.connections[a].open = false;
    }
    else if (sscanf(told, "AT+SERVERSTART=%u,%u", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE((a > 0U) && (b <= 3U));

        if (fake.online && (fake.listens == 0U))
        {
            fake.listens = a;
        }
        else
        {
            line("+CIPERROR: %u", fake.online ? 13U : 2U);
            a = 0U;
        }

        ends(a != 0U);
    }
    else if (is_all("AT+SERVERSTOP=0"))
    {
        a = (fake.online && (fake.listens != 0U) && (clients() == 0U)) ? 0U : 4U;
        line("+SERVERSTOP: 0,%u", a);
        ends(a == 0U);
        fake.listens = (a == 0U) ? 0U : fake.listens;
    }
    else if (is_all("AT+CCHSET=1,1"))
    {
        ends(!fake.tls_on);
    }
    else if (is_all("AT+CCHSTART"))
    {
        ends(!fake.tls_on);

        if (!fake.tls_on)
        {
            fake.tls_on = true;
            slowly();
            line("+CCHSTART: 0");
        }
    }
    else if (is_all("AT+CCHSTOP"))
    {
        ends(fake.tls_on);

        if (fake.tls_on)
        {
            fake.tls_on                          = false;
            fake.connections[TLS_FIRST].open      = false;
            fake.connections[TLS_FIRST + 1U].open = false;
            slowly();
            line("+CCHSTOP: 0");
        }
    }
    else if (sscanf(told, "AT+CSSLCFG=\"authmode\",0,%u", &a) == 1)
    {
        fake.tls_checks = (a == 1U);
        ends(true);
    }
    else if (sscanf(told, "AT+CSSLCFG=\"cacert\",0,\"%63[^\"]\"", text) == 1)
    {
        ends(fake_file(text, false) != NULL);
    }
    else if (sscanf(told, "AT+CCHOPEN=%u,\"%63[^\"]\",%u,2", &a, text, &b) == 3)
    {
        TEST_ASSERT_TRUE((a < 2U) && fake.tls_on);
        ends(fake.online);

        if (fake.online)
        {
            slowly();
            line("+CCHOPEN: %u,%lu", a, (unsigned long)connect_to(TLS_FIRST + a, text, b, true, false));
        }
    }
    else if (sscanf(told, "AT+CCHSEND=%u,%u", &a, &b) == 2)
    {
        if (fake.connections[TLS_FIRST + a].open)
        {
            TEST_ASSERT_TRUE((b > 0U) && (b <= 2048U));
            number = TLS_FIRST + a;
            say("\r\n>");
            want(b, server_given);
        }
        else
        {
            ends(false);
        }
    }
    else if (is_all("AT+CCHRECV?"))
    {
        line("+CCHRECV: LEN,%lu,%lu", (unsigned long)fake.connections[TLS_FIRST].in_len,
             (unsigned long)fake.connections[TLS_FIRST + 1U].in_len);
        ends(true);
    }
    else if (sscanf(told, "AT+CCHRECV=%u,%u", &a, &b) == 2)
    {
        c = TLS_FIRST + a;
        TEST_ASSERT_TRUE((b > 0U) && (b <= 2048U));

        if (fake.connections[c].in_len > 0U)
        {
            b = (fake.connections[c].in_len < b) ? fake.connections[c].in_len : b;
            ends(true);
            line("+CCHRECV: DATA,%u,%u", a, b);
            say_bytes(fake.connections[c].in, b);
            take_bytes(c, b);
            line("+CCHRECV: %u,0", a);
        }
        else
        {
            line("+CCHRECV: %u,9", a);
            ends(false);
        }
    }
    else if (sscanf(told, "AT+CCHCLOSE=%u", &a) == 1)
    {
        ends(fake.connections[TLS_FIRST + a].open);
        line("+CCHCLOSE: %u,%u", a, fake.connections[TLS_FIRST + a].open ? 0U : 4U);
        fake.connections[TLS_FIRST + a].open = false;
    }
    else if (sscanf(told, "AT+CCERTDOWN=\"%63[^\"]\",%u", name, &a) == 2)
    {
        offset = 0U;
        say("\r\n>");
        want(a, file_given);
    }
    else if (sscanf(told, "AT+CFTRANRX=\"%c:/%63[^\"]\",%u", &letter, name, &a) == 3)
    {
        TEST_ASSERT_EQUAL_CHAR(DRIVE, letter);
        offset = 0U;
        say("\r\n>");
        want(a, file_given);
    }
    else if (sscanf(told, "AT+CFTRANTX=\"%c:/%63[^\"]\",%u,%u", &letter, text, &a, &b) == 4)
    {
        file = fake_file(text, false);
        TEST_ASSERT_EQUAL_CHAR(DRIVE, letter);
        TEST_ASSERT_NOT_NULL(file);
        TEST_ASSERT_TRUE((b > 0U) && ((a + b) <= file->size));

        if (fake.ok_late)
        {
            ends(true);
        }

        /* In pieces, with a line in front of each. */
        while (b > 0U)
        {
            c = (b < 512U) ? b : 512U;
            line(fake.ok_late ? "+CFTRANTX: DATA, %u" : "+CFTRANTX: DATA,%u", c);
            say_bytes(&file->data[a], c);
            a += c;
            b -= c;
        }

        line("+CFTRANTX: 0");
        wait_us += fake.ok_late ? 20000U : 0U;
        ends(true);
    }
    else if ((sscanf(told, "AT+FSCD=%c:", &letter) == 1) && (told_len == 10U))
    {
        TEST_ASSERT_EQUAL_CHAR(DRIVE, letter);
        drive = true;
        line("+FSCD: %c:/", letter);
        ends(true);
    }
    else if (sscanf(told, "AT+FSATTRI=%63s", text) == 1)
    {
        file = fake_file(text, false);
        TEST_ASSERT_TRUE(drive);

        if (file != NULL)
        {
            line("+FSATTRI: %lu, 2026/12/27 10:30:12", (unsigned long)file->size);
        }

        ends(file != NULL);
    }
    else if (sscanf(told, "AT+FSDEL=%63s", text) == 1)
    {
        TEST_ASSERT_TRUE(drive);
        ends(file_delete(text));
    }
    else if (sscanf(told, "AT+CREC=%u,\"%c:/%63[^\"]\"", &a, &letter, text) == 3)
    {
        TEST_ASSERT_EQUAL_CHAR(DRIVE, letter);
        TEST_ASSERT_TRUE((a == 1U) || (a == 2U));
        fake.recording = true;
        line("+CREC: %u", a);
        ends(true);
    }
    else if (is_all("AT+CREC=0"))
    {
        TEST_ASSERT_TRUE(fake.recording);
        fake.recording = false;
        line("+CREC: 0");
        ends(true);
    }
    else if (sscanf(told, "AT+CCMXPLAY=\"%c:/%63[^\"]\",%u,0", &letter, text, &a) == 3)
    {
        fake.playing = true;
        line("+CCMXPLAY:");
        ends(true);
        line("+AUDIOSTATE: audio play");
    }
    else if (is_all("AT+CCMXSTOP"))
    {
        TEST_ASSERT_TRUE(fake.playing);
        fake.playing = false;
        line("+CCMXSTOP:");
        ends(true);
        line("+AUDIOSTATE: audio play stop");
    }
    else
    {
        done = false;
    }

    return done;
}
#endif

/* A text is the same as another one, which may end in a *. */
static bool matches(const char *pattern, const char *text, size_t len)
{
    size_t size = strlen(pattern);
    bool   any  = (size > 0U) && (pattern[size - 1U] == '*');

    size -= any ? 1U : 0U;

    return (any ? (len >= size) : (len == size)) && (strncmp(pattern, text, size) == 0);
}

/* The module has a whole command. */
static void obey(void)
{
    rule_t *rule = NULL;

    TEST_ASSERT_TRUE((heard_len + told_len + 2U) < HEARD_SIZE);
    memcpy(&heard[heard_len], told, told_len);
    heard_len         += told_len;
    heard[heard_len++] = '\n';
    heard[heard_len]   = '\0';

    for (uint32_t i = 0U; (i < RULES) && (rule == NULL); i++)
    {
        rule = ((rules[i].times > 0U) && matches(rules[i].command, told, told_len)) ? &rules[i] : NULL;
    }

    wait_us = fake.late_us;

    if (rule != NULL)
    {
        rule->times--;
        say((rule->reply != NULL) ? rule->reply : "");
    }
    else if (fake.hangs)
    {
        /* Not a word. */
    }
    else if (!obey_all() && !obey_bt() && !obey_module())
    {
        fake.unknown++;
        (void)printf("the module does not know: %s\n", told);
        ends(false);
    }
    else
    {
        /* Done. */
    }
}

/* One byte has come to the module. */
static void hear(uint8_t byte)
{
    if (!fake.on)
    {
        /* Nobody is there. */
    }
    else if (wanted > 0U)
    {
        if ((wanted == UINT32_MAX) && (byte == CTRL_Z))
        {
            wanted = 0U;
        }
        else
        {
            TEST_ASSERT_TRUE(given_len < sizeof(given));
            given[given_len] = byte;
            given_len++;
            wanted -= (wanted != UINT32_MAX) ? 1U : 0U;
        }

        if (wanted == 0U)
        {
            wait_us = fake.late_us;
            wanted_done();
        }
    }
    else
    {
        if (fake.echo && !fake.hangs)
        {
            wait_us = 0U;
            say_byte(byte, 0U);
        }

        TEST_ASSERT_TRUE_MESSAGE(told_len < (sizeof(told) - 1U), "a command that never ends");
        told[told_len] = (char)byte;
        told_len++;

        if ((told_len >= 2U) && (told[told_len - 2U] == '\r') && (byte == '\n'))
        {
            told_len      -= 2U;
            told[told_len] = '\0';
            obey();
            told_len = 0U;
        }
    }
}

/* What the module does by itself, when its time has come. */
static void live(void)
{
    if (boot_at <= now)
    {
        go_on();
    }

    if (off_at <= now)
    {
        go_off();
    }

    if (pin_at <= now)
    {
        pin_at   = NEVER;
        fake.sim = "READY";
    }
}

/*
 * ****************************************************************************************************
 * The UART, without a DMA
 * ****************************************************************************************************
*/

static void rx_event(uint32_t type)
{
    fake_uart.RxState     = HAL_UART_STATE_READY;
    fake_uart.RxEventType = type;
    cell_irq((uint16_t)(fake_uart.RxXferSize - fake_uart.RxXferCount));
}

/* One byte has come to the STM32. */
static void receive(uint8_t byte)
{
    if (fake_uart.RxState != HAL_UART_STATE_BUSY_RX)
    {
        fake.lost++;
    }
    else
    {
        rx_data[fake_uart.RxXferSize - fake_uart.RxXferCount] = byte;
        fake_uart.RxXferCount--;

        if (fake_uart.RxXferCount == 0U)
        {
            rx_event(HAL_UART_RXEVENT_TC);
        }
    }
}

/* What has happened by now. */
static void deliver(void)
{
    if ((primask == 0U) && !in_isr)
    {
        in_isr = true;

        while ((coming_out < coming_in) && (coming_at[coming_out] <= now))
        {
            rx_quiet_at = coming_at[coming_out] + CHAR_US;
            coming_out++;
            receive(coming[coming_out - 1U]);
        }

        /* All of it has been read, so the room is free again. */
        if (coming_out == coming_in)
        {
            coming_out = 0U;
            coming_in  = 0U;
        }

        if (rx_quiet_at <= now)
        {
            rx_quiet_at = NEVER;

            if ((fake_uart.RxState == HAL_UART_STATE_BUSY_RX) &&
                (fake_uart.RxXferCount < fake_uart.RxXferSize))
            {
                rx_event(HAL_UART_RXEVENT_IDLE);
            }
        }

        while ((tx_data != NULL) && (tx_done < tx_size) &&
               ((tx_start + ((tx_done + 1ULL) * CHAR_US)) <= now))
        {
            tx_done++;
            hear(tx_data[tx_done - 1U]);
        }

        if ((tx_data != NULL) && (tx_done == tx_size))
        {
            tx_data          = NULL;
            fake_uart.gState = HAL_UART_STATE_READY;
        }

        live();
        in_isr = false;
    }
}

static uint64_t sooner(uint64_t a, uint64_t b)
{
    return (a < b) ? a : b;
}

/* Time goes on, from one thing that happens to the next. */
static void spend(uint64_t us)
{
    uint64_t until = now + us;
    uint64_t next;

    while (now < until)
    {
        next = sooner(until, rx_quiet_at);
        next = sooner(next, (coming_out < coming_in) ? coming_at[coming_out] : NEVER);
        next = sooner(next, (tx_data != NULL) ? (tx_start + ((tx_done + 1ULL) * CHAR_US)) : NEVER);
        next = sooner(next, sooner(boot_at, sooner(off_at, pin_at)));
        now  = (next > now) ? next : now;
        deliver();

        if (next <= now)
        {
            /* It cannot be served now, as interrupts are off. */
            now += (primask != 0U) || in_isr ? 1U : 0U;
        }
    }
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size)
{
    HAL_StatusTypeDef status = HAL_ERROR;

    TEST_ASSERT_EQUAL_PTR(&fake_uart, huart);
    TEST_ASSERT_EQUAL_HEX32(HAL_UART_STATE_READY, fake_uart.gState);
    TEST_ASSERT_TRUE(Size > 0U);

    if (fake.uart_refuses > 0U)
    {
        fake.uart_refuses--;
    }
    else
    {
        status           = HAL_OK;
        fake_uart.gState = HAL_UART_STATE_BUSY_TX;
        tx_data          = pData;
        tx_size          = Size;
        tx_done          = 0U;
        tx_start         = now;
    }

    return status;
}

HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_IT(UART_HandleTypeDef *huart, uint8_t *pData, uint16_t Size)
{
    TEST_ASSERT_EQUAL_PTR(&fake_uart, huart);
    TEST_ASSERT_EQUAL_HEX32(HAL_UART_STATE_READY, fake_uart.RxState);
    fake_uart.RxState     = HAL_UART_STATE_BUSY_RX;
    fake_uart.RxXferSize  = Size;
    fake_uart.RxXferCount = Size;
    rx_data               = pData;

    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_AbortTransmit(UART_HandleTypeDef *huart)
{
    huart->gState = HAL_UART_STATE_READY;
    tx_data       = NULL;

    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Abort(UART_HandleTypeDef *huart)
{
    huart->RxState = HAL_UART_STATE_READY;

    return HAL_UART_AbortTransmit(huart);
}

/* The two of a DMA, which atc has tests of its own for. */
HAL_StatusTypeDef HAL_UART_Transmit_DMA(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size)
{
    (void)huart;
    (void)pData;
    (void)Size;
    TEST_FAIL_MESSAGE("there is no DMA");

    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_DMA(UART_HandleTypeDef *huart, uint8_t *pData, uint16_t Size)
{
    return HAL_UART_Transmit_DMA(huart, pData, Size);
}

uint32_t dma_counter(const DMA_HandleTypeDef *hdma)
{
    (void)hdma;
    TEST_FAIL_MESSAGE("there is no DMA");

    return 0U;
}

void uart_disable_it(UART_HandleTypeDef *huart, uint32_t it)
{
    TEST_ASSERT_EQUAL_PTR(&fake_uart, huart);
    TEST_ASSERT_TRUE((it == UART_IT_PE) || (it == UART_IT_ERR));
}

/*
 * ****************************************************************************************************
 * The rest of the STM32
 * ****************************************************************************************************
*/

uint32_t HAL_GetTick(void)
{
    spend(1U);

    return tick_base + (uint32_t)(now / 1000U);
}

uint32_t __get_PRIMASK(void)
{
    return primask;
}

void __set_PRIMASK(uint32_t priMask)
{
    primask = priMask;
    deliver();
}

void __disable_irq(void)
{
    primask = 1U;
}

void HAL_GPIO_WritePin(GPIO_TypeDef *GPIOx, uint16_t GPIO_Pin, GPIO_PinState PinState)
{
    TEST_ASSERT_EQUAL_PTR(&fake_port, GPIOx);
    TEST_ASSERT_EQUAL_HEX16(CELL_PWR_Pin, GPIO_Pin);
    fake.pin_writes++;
#if (CELL_POWER != CELL_POWER_SELF)
    power(PinState == CELL_POWER_LEVEL);
#else
    power(PinState == GPIO_PIN_SET);
#endif
}

void osal_pause(void)
{
    TEST_ASSERT_EQUAL_UINT32(0U, primask);
    fake.pauses++;

    /* To the next tick, or one turn of a loop. */
    spend(HAS_RTOS ? (1000U - (now % 1000U)) : 200U);

    if (fake.on_pause != NULL)
    {
        fake.on_pause();
    }
}

osal_err_t osal_mutex_create(osal_mutex_t *mutex)
{
    bool made = (fake.mutex_answer == OSAL_ERR_NONE);

    if (mutex == &cell.priv.mutex)
    {
        cell_made = made;
    }
    else
    {
        TEST_ASSERT_EQUAL_PTR(&cell.priv.atc.priv.mutex, mutex);
        atc_made = made;
    }

    return fake.mutex_answer;
}

/* The one who has it may take it again, as osal lets it. */
osal_err_t osal_mutex_lock(osal_mutex_t *mutex, uint32_t timeout_ms)
{
    bool       is_cell = (mutex == &cell.priv.mutex);
    bool       made    = is_cell ? cell_made : atc_made;
    osal_err_t err     = made ? OSAL_ERR_NONE : OSAL_ERR_INVALID;

    TEST_ASSERT_TRUE((timeout_ms == 0U) || (timeout_ms == HAL_MAX_DELAY));
    TEST_ASSERT_FALSE(in_isr);

#if !HAS_RTOS
    /* There is nothing to create or to refuse without an RTOS. */
    err = OSAL_ERR_NONE;
#endif

    if (is_cell && (err == OSAL_ERR_NONE))
    {
        err = fake.lock_answer;
    }

    if (err == OSAL_ERR_NONE)
    {
        cell_depth += is_cell ? 1U : 0U;
        atc_depth  += is_cell ? 0U : 1U;
    }

    return err;
}

void osal_mutex_unlock(osal_mutex_t *mutex)
{
    uint32_t *depth = (mutex == &cell.priv.mutex) ? &cell_depth : &atc_depth;

    TEST_ASSERT_TRUE(*depth > 0U);
    (*depth)--;
}

uint32_t osal_critical_enter(void)
{
    uint32_t state = primask;

    primask = 1U;

    return state;
}

void osal_critical_exit(uint32_t state)
{
    __set_PRIMASK(state);
}

/*
 * ****************************************************************************************************
 * For the tests
 * ****************************************************************************************************
*/

void fake_begin(void)
{
    memset(&fake, 0, sizeof(fake));
    memset(&fake_uart, 0, sizeof(fake_uart));
    memset(rules, 0, sizeof(rules));

    fake_uart.Init.BaudRate = 115200U;
    fake_uart.gState        = HAL_UART_STATE_READY;
    fake_uart.RxState       = HAL_UART_STATE_READY;

    now         = 0U;
    tick_base   = UINT32_MAX - 7000U;
    primask     = 0U;
    in_isr      = false;
    tx_data     = NULL;
    rx_quiet_at = NEVER;
    coming_in   = 0U;
    coming_out  = 0U;
    told_len    = 0U;
    wanted      = 0U;
    opened      = 0U;
    boot_at     = NEVER;
    off_at      = NEVER;
    pin_at      = NEVER;
    pressed_at  = 0U;
    server      = NULL;
    got_len     = 0U;
    cell_depth  = 0U;
    atc_depth   = 0U;
    cell_made   = false;
    atc_made    = false;
    fake_forget();

    fake.boot_ms = 3000U;
    fake.sim     = "READY";
    fake.pin     = "1234";
    fake.creg    = 1U;
    fake.cereg   = 1U;
    fake.csq     = 31U;
    fake.clock   = "26/12/27,14:05:33+14";
    fake.calls   = "";
    fake.late_us = 1000U;
    fake.net_us  = 50000U;
    fake.pin_on  = (CELL_POWER == CELL_POWER_SWITCH);

    fake.bt_linked = FAKE_NEAR;
    bt_ready_at    = 0U;
    bt_asking      = FAKE_NEAR;
    bt_calling     = FAKE_NEAR;
    bt_serves      = false;
    bt_mode        = 1U;
    bt_next_mode   = 1U;
    bt_next_pin[0] = '\0';

    /* It came on a while ago. */
    go_on();
    fake.starts = 0U;
    coming_in   = 0U;
}

void fake_spend(uint32_t ms)
{
    spend(ms * 1000ULL);
}

uint32_t fake_now(void)
{
    return (uint32_t)(now / 1000U);
}

void fake_say(const char *text)
{
    wait_us = 0U;
    say(text);
}

void fake_rules(const char *command, const char *reply, uint32_t times)
{
    uint32_t i = 0U;

    while ((i < RULES) && (rules[i].times > 0U))
    {
        i++;
    }

    TEST_ASSERT_TRUE(i < RULES);
    rules[i].command = command;
    rules[i].reply   = reply;
    rules[i].times   = times;
}

void fake_rule(const char *command, const char *reply)
{
    fake_rules(command, reply, 1U);
}

const char *fake_heard(void)
{
    return heard;
}

uint32_t fake_count(const char *command)
{
    const char *next  = heard;
    uint32_t   count = 0U;
    size_t     len;

    while (*next != '\0')
    {
        len    = strcspn(next, "\n");
        count += matches(command, next, len) ? 1U : 0U;
        next  += len + 1U;
    }

    return count;
}

void fake_forget(void)
{
    heard_len = 0U;
    heard[0]  = '\0';
}

void fake_cut(void)
{
    go_off();
}

void fake_boot(void)
{
    go_on();
}

void fake_set_server(fake_server_t what)
{
    server = what;
}

const uint8_t *fake_got(size_t *len)
{
    *len = got_len;

    return got;
}

void fake_send(uint32_t id, const void *data, size_t len)
{
    fake_connection_t *connection = &fake.connections[id];

    TEST_ASSERT_TRUE(connection->open);
    TEST_ASSERT_TRUE((connection->in_len + len) <= sizeof(connection->in));
    memcpy(&connection->in[connection->in_len], data, len);
    connection->in_len += (uint32_t)len;
    tell_bytes(id);
}

void fake_close(uint32_t id)
{
    fake_connection_t *connection = &fake.connections[id];

    TEST_ASSERT_TRUE(connection->open);
    connection->over = true;

    if (IS_QUECTEL)
    {
        /* Its number is taken until the STM32 closes it too. */
        line("+%s: \"closed\",%lu", connection->tls ? "QSSLURC" : "QIURC", (unsigned long)id);
    }
    else
    {
        connection->open = false;

        if (id >= TLS_FIRST)
        {
            line("+CCH_PEER_CLOSED: %lu", (unsigned long)(id - TLS_FIRST));
        }
        else if (IS_SIM800)
        {
            line("%lu, CLOSED", (unsigned long)id);
        }
        else
        {
            line("+IPCLOSE: %lu,1", (unsigned long)id);
        }
    }
}

uint32_t fake_client(const char *address, uint32_t port)
{
    uint32_t          id = IS_QUECTEL ? 10U : 0U;
    fake_connection_t *connection;

    TEST_ASSERT_TRUE_MESSAGE(fake.listens != 0U, "nobody listens");
    TEST_ASSERT_TRUE_MESSAGE(fake.gives || IS_QUECTEL, "bytes would come without being asked for");

    /* The numbers are the module's choice. */
    while (fake.connections[id].open)
    {
        id += IS_QUECTEL ? UINT32_MAX : 1U;
        TEST_ASSERT_TRUE_MESSAGE(id < (IS_SIM800 ? 6U : 11U), "no number is free");
    }

    connection = &fake.connections[id];
    memset(connection, 0, sizeof(*connection));
    connection->open   = true;
    connection->client = true;
    send_to(id, address, port);

    if (IS_SIM800)
    {
        line("%lu, REMOTE IP: %s", (unsigned long)id, address);
    }
    else if (IS_SIM7600)
    {
        line("+CLIENT: %lu,0,%s:%lu", (unsigned long)id, address, (unsigned long)port);
    }
    else
    {
        line("+QIURC: \"incoming\",%lu,11,\"%s\",%lu", (unsigned long)id, address, (unsigned long)port);
    }

    return id;
}

void fake_packet(uint32_t to, const char *address, uint32_t port, const void *data, size_t len)
{
    fake_connection_t *connection = NULL;
    fake_packet_t     *packet;
    uint32_t          id;

    for (uint32_t i = 0U; i < FAKE_CONNECTIONS; i++)
    {
        if (fake.connections[i].open && fake.connections[i].anybody && (fake.connections[i].local == to))
        {
            connection = &fake.connections[i];
            id         = i;
        }
    }

    TEST_ASSERT_NOT_NULL_MESSAGE(connection, "nobody gets this packet");
    TEST_ASSERT_TRUE(connection->packet_count < FAKE_PACKETS);
    packet       = &connection->packets[connection->packet_count];
    packet->port = port;
    packet->len  = (uint32_t)len;
    (void)snprintf(packet->from, sizeof(packet->from), "%s", address);
    connection->packet_count++;
    fake_send(id, data, len);
}

uint32_t fake_find(uint32_t port)
{
    uint32_t id = 0U;

    while ((id < FAKE_CONNECTIONS) && !(fake.connections[id].open && (fake.connections[id].port == port)))
    {
        id++;
    }

    return id;
}

void fake_sms(uint32_t place, const char *pdu)
{
    fake.sms[place]      = pdu;
    fake.sms_stat[place] = 0U;
    wait_us              = 0U;

    if (fake.sms_told)
    {
        line("+CMTI: \"SM\",%lu", (unsigned long)place);
    }
}

void fake_end(void)
{
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, cell_depth, "a mutex is still held");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, atc_depth, "a mutex of atc is still held");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, fake.lost, "bytes were lost");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, fake.unknown, "a command that no manual has");
}
