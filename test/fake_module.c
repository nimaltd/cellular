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

#include <ctype.h>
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
UART_HandleTypeDef CELL_UART;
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
static uint32_t bt_calling_as;     /* FAKE_KINDS for a serial port.        */
static bool     bt_tells;          /* How the phone's call goes.           */
static bool     bt_tells_sound;
#if IS_QUECTEL
static uint32_t bt_said[3];        /* And what it has said of it.          */
#endif
static char     bt_file[80];       /* What wants to come.                  */
#if IS_SIM800
static char     bt_file_text[64];  /* And what is in it.                   */
static uint32_t bt_file_from;
#endif
static bool     bt_ours;           /* We have asked that one to pair.      */
static bool     bt_heard_word;     /* What comes is told.                  */
static bool     bt_serves;         /* Others can connect.                  */
static unsigned bt_mode;           /* What it has to ask with.             */
static unsigned bt_next_mode;      /* The same, and the PIN, once it has   */
static char     bt_next_pin[8];    /* been off.                            */

/* And its BLE. */
static bool     ble_whole;         /* No services are added any more.      */
static bool     ble_registered;
static bool     ble_waits;         /* The other end wants an answer.       */
#if !IS_SIM800
static fake_ble_t *ble_about;      /* And what it asks for.                */
#endif
#if IS_A7670
static uint32_t ble_offset;        /* From which byte on.                  */
static uint64_t ble_searched;      /* When it knows what the other one has. */
static char     ble_own[24];       /* The address it was given.            */
#endif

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

/* Nobody is connected any more. */
static void bt_alone(void)
{
    fake.bt_linked = FAKE_NEAR;
    fake.bt_sound  = 0U;
    bt_tells       = false;
    bt_tells_sound = false;
    bt_file[0]     = '\0';

    for (uint32_t i = 0U; i < FAKE_KINDS; i++)
    {
        fake.bt_with[i] = FAKE_NEAR;
    }
}

/* Whatever it was told before is gone. */
static void ble_power(bool on)
{
    fake.ble_on            = on;
    fake.ble_client        = false;
    fake.ble_visible       = false;
    fake.ble_scans         = false;
    fake.ble_service_count = 0U;
    fake.ble_ours_count    = 0U;
    fake.ble_linked        = FAKE_NEAR;
    ble_whole              = false;
    ble_registered         = false;
    ble_waits              = false;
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
    fake.bt_on = false;
    bt_alone();
    ble_power(false);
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
    fake.bt_on  = on;
    bt_ready_at = now + 700000U;
    bt_asking   = FAKE_NEAR;
    bt_calling  = FAKE_NEAR;
    bt_alone();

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
        bt_calling    = near;
        bt_calling_as = FAKE_KINDS;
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

#if IS_SIM800 || IS_QUECTEL
#if IS_SIM800
static const char *const bt_kinds[] = {"HFP(AG)", "HFP", "A2DP", "AVRCP"};
#endif

/* How the call of the phone goes. */
static void bt_say_call(void)
{
    uint32_t state = fake.bt_call;
    uint32_t setup = (state == 4U) ? 1U : ((state == 2U) || (state == 3U)) ? state : 0U;

    if (fake.bt_with[FAKE_PHONE] == FAKE_NEAR)
    {
        /* It does not know. */
    }
#if IS_QUECTEL
    else
    {
        static const char *const names[] = {"L", "S", "H"};
        uint32_t                 says[3] = {(state <= 1U) ? 1U : 0U, setup, (state == 1U) ? 2U : 0U};

        for (uint32_t i = 0U; i < 3U; i++)
        {
            /* Only what is new. */
            if (says[i] != bt_said[i])
            {
                line("+QBTHFPCAL%s: %lu,\"%s\"", names[i], (unsigned long)says[i],
                     bt_address(fake.bt_with[FAKE_PHONE]));
            }

            bt_said[i] = says[i];
        }
    }
#else
    else
    {
        if (bt_tells && ((fake.bt_lists & 1U) != 0U))
        {
            line("+BTCIND: 1,1,%u,%lu,%u,5,0,4", (state <= 1U) ? 1U : 0U, (unsigned long)setup,
                 (state == 1U) ? 2U : 0U);
        }
        else if (bt_tells)
        {
            line("+BTCLCCS: 1,0");
        }
        else
        {
            /* It was not asked to. */
        }

        if (state == 4U)
        {
            line("BTRING");
        }
    }
#endif
}

/* A device is connected as something. */
static void bt_open(uint32_t near, uint32_t what)
{
    fake.bt_with[what] = near;

#if IS_SIM800
    line("+BTCONNECT: %lu,\"%s\",%s,\"%s\"", (unsigned long)(what + 2U), fake.near[near].name, bt_address(near),
         bt_kinds[what]);

    if ((what == FAKE_MUSIC) && !fake.bt_no_buttons)
    {
        /* They come by themselves. */
        slowly();
        bt_open(near, FAKE_BUTTONS);
    }
#else
    if (what == FAKE_PHONE)
    {
        line("+QBTHFPNET: 1,\"%s\"", bt_address(near));

        /* All of it now. */
        memset(bt_said, 0xFF, sizeof(bt_said));
        bt_say_call();
        line("+QBTHFPSCON: \"%s\"", bt_address(near));
    }
    else
    {
        line("+QBTA2DPSCON: 1,\"%s\"", bt_address(near));
        slowly();
        line("+QBTA2DPSCON: 2,\"%s\"", bt_address(near));
        line("+QBTAVRCPSCON: 2,\"%s\"", bt_address(near));
        fake.bt_with[FAKE_BUTTONS] = near;
    }
#endif
}

/* And is not any more. */
static void bt_shut(uint32_t what)
{
    uint32_t near = fake.bt_with[what];

    TEST_ASSERT_TRUE(near != FAKE_NEAR);
    fake.bt_with[what] = FAKE_NEAR;

#if IS_SIM800
    line("+BTDISCONN: \"%s\",%s,\"%s\"", fake.near[near].name, bt_address(near), bt_kinds[what]);

    if (what == FAKE_HEADSET)
    {
        fake.bt_sound = 0U;
        line("+CHFA: 0");
    }

    if ((what == FAKE_MUSIC) && (fake.bt_with[FAKE_BUTTONS] != FAKE_NEAR))
    {
        bt_shut(FAKE_BUTTONS);
    }
#else
    if (what == FAKE_PHONE)
    {
        line("+QBTHFPSDCON: \"%s\"", bt_address(near));
    }
    else
    {
        fake.bt_with[FAKE_BUTTONS] = FAKE_NEAR;
        line("+QBTA2DPSDCON: 3,\"%s\"", bt_address(near));
        line("+QBTA2DPSDCON: 0,\"%s\"", bt_address(near));
    }
#endif
}

/* The phone calls somebody. */
static void bt_dial(const char *whom)
{
    if (whom != NULL)
    {
        (void)snprintf(fake.bt_number, sizeof(fake.bt_number), "%.31s", whom);
    }

    fake.bt_call = 2U;
    slowly();
    bt_say_call();
}

/* The phone takes a call, or ends it. */
static void bt_take(bool take)
{
    ends(fake.bt_call != FAKE_NO_CALL);

    if (fake.bt_call != FAKE_NO_CALL)
    {
        fake.bt_call = take ? 0U : FAKE_NO_CALL;
        slowly();
        bt_say_call();
    }
}

/* Its music begins or ends. */
static void bt_sound(bool on)
{
#if IS_SIM800
    if (bt_tells_sound)
    {
        line("+BTACI: %u", on ? 2U : 0U);
    }
#else
    line(on ? "+QBTA2DPAUDIOSTART: 2,\"%s\"" : "+QBTA2DPAUDIOSTOPPED: 1,\"%s\"",
         bt_address(fake.bt_with[FAKE_MUSIC]));
#endif
}

/* It was told what to do with it. */
static void bt_do(unsigned what, bool plays, bool ends_it)
{
    size_t len = strlen(fake.bt_does);

    (void)snprintf(&fake.bt_does[len], sizeof(fake.bt_does) - len, "%u", what);

    if (plays || ends_it)
    {
        slowly();
        bt_sound(plays);
    }
}
#endif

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
    bool     done = is("AT+BT") || is("AT+CHFA=");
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
        TEST_ASSERT_TRUE((a > 0U) && (a <= fake.bt_paired_count));
        a = fake.bt_paired[a - 1U];

        if (b == 4U)
        {
            ends(fake.bt_linked == FAKE_NEAR);
            slowly();
            bt_link(a, !fake.near[a].away && !fake.near[a].closed, true);
        }
        else
        {
            TEST_ASSERT_TRUE((b == 1U) || (b == 2U) || (b == 6U));
            b = (b == 1U) ? FAKE_MUSIC : (b == 2U) ? FAKE_PHONE : FAKE_HEADSET;
            ends(fake.bt_with[b] == FAKE_NEAR);
            slowly();

            if (!fake.near[a].away && !fake.near[a].closed)
            {
                bt_open(a, b);
            }
            else
            {
                line("+BTCONNECT: 0");
            }
        }
    }
    else if (sscanf(told, "AT+BTACPT=%u", &a) == 1)
    {
        ends(true);

        if (bt_calling != FAKE_NEAR)
        {
            b          = bt_calling;
            bt_calling = FAKE_NEAR;
            slowly();

            if ((a == 1U) && (bt_calling_as == FAKE_KINDS))
            {
                bt_link(b, true, false);
            }
            else if (a == 1U)
            {
                bt_open(b, bt_calling_as);
            }
            else
            {
                line("+BTDISCONN: \"%s\",%s,\"%s\"", fake.near[b].name, bt_address(b),
                     (bt_calling_as == FAKE_KINDS) ? "SPP" : bt_kinds[bt_calling_as]);
            }
        }
    }
    else if (sscanf(told, "AT+BTDISCONN=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a >= 1U) && (a <= 4U));
        ends(((a == 1U) ? fake.bt_linked : fake.bt_with[a - 2U]) != FAKE_NEAR);
        slowly();

        if (a == 1U)
        {
            bt_unlink();
        }
        else
        {
            bt_shut(a - 2U);
        }
    }
    else if (sscanf(told, "AT+CHFA=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE((a != 5U) || (fake.bt_with[FAKE_HEADSET] != FAKE_NEAR));
        fake.bt_sound = a;
        ends(true);
    }
    else if (is_all("AT+BTACI=1"))
    {
        bt_tells_sound = true;
        ends(bt_ready());
    }
    else if (is_all("AT+BTCIND=1") || is_all("AT+BTCLCCS=1"))
    {
        bool knows = !fake.bt_quiet && ((fake.bt_lists & (is("AT+BTCIND") ? 1U : 2U)) != 0U);

        bt_tells = bt_tells || knows;
        ends(knows);
    }
    else if (is_all("AT+BTCLCC?"))
    {
        if (((fake.bt_lists & 1U) != 0U) && (fake.bt_with[FAKE_PHONE] != FAKE_NEAR))
        {
            if (fake.bt_call == FAKE_NO_CALL)
            {
                line("+BTCLCC: 0");
            }
            else
            {
                line("+BTCLCC: 1,1,%lu,0,0,\"%s\",145", (unsigned long)fake.bt_call, fake.bt_number);
            }

            ends(true);
        }
        else
        {
            ends(false);
        }
    }
    else if (is_all("AT+BTCLCCS"))
    {
        static const uint32_t states[] = {4U, 8U, 1U, 1U, 2U};

        if (((fake.bt_lists & 2U) != 0U) && (fake.bt_with[FAKE_PHONE] != FAKE_NEAR))
        {
            if (fake.bt_second)
            {
                /* It has another one, that waits. */
                line("+BTCLCCS: 1,8,\"+10000000009\",2");
            }

            if (fake.bt_call == FAKE_NO_CALL)
            {
                line("+BTCLCCS: 1,0");
            }
            else
            {
                line("+BTCLCCS: 1,%lu,\"%s\",1", (unsigned long)states[fake.bt_call], fake.bt_number);
            }

            ends(true);
        }
        else
        {
            ends(false);
        }
    }
    else if ((sscanf(told, "AT+BTATD=%31s", text) == 1) || is_all("AT+BTATDL"))
    {
        ends(fake.bt_with[FAKE_PHONE] != FAKE_NEAR);
        bt_dial(is_all("AT+BTATDL") ? NULL : text);
    }
    else if (is_all("AT+BTATA") || is_all("AT+BTATH"))
    {
        bt_take(is_all("AT+BTATA"));
    }
    else if (sscanf(told, "AT+BTVTS=%1s", text) == 1)
    {
        TEST_ASSERT_EQUAL_UINT32(10U, told_len);
        strcat(fake.bt_keys, text);
        ends(fake.bt_call == 0U);
    }
    else if (sscanf(told, "AT+BTVGS=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE(a <= 15U);
        fake.bt_volume = a;
        ends(true);
    }
    else if (sscanf(told, "AT+BTAVRCOP=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE(a <= 6U);
        ends(fake.bt_with[FAKE_BUTTONS] != FAKE_NEAR);
        bt_do(a, a == 1U, (a == 0U) || (a == 2U));
    }
    else if (sscanf(told, "AT+BTOPPPUSH=%u,C:\\User\\%63[^\r]", &a, text) == 2)
    {
        TEST_ASSERT_TRUE((a > 0U) && (a <= fake.bt_paired_count));
        a = fake.bt_paired[a - 1U];

        if (fake_file(text, false) == NULL)
        {
            ends(false);
        }
        else
        {
            ends(true);
            slowly();

            if (!fake.near[a].away)
            {
                (void)snprintf(fake.bt_pushed, sizeof(fake.bt_pushed), "%s", fake.near[a].closed ? "" : text);
                line("+BTOPPPUSH: %u", fake.near[a].closed ? 0U : 1U);
            }
        }
    }
    else if (sscanf(told, "AT+BTOPPACPT=%u", &a) == 1)
    {
        ends(bt_file[0] != '\0');

        if (a == 1U)
        {
            fake_file_t *file = fake_file(bt_file, true);

            TEST_ASSERT_NOT_NULL(file);
            file->size = (uint32_t)strlen(bt_file_text);
            memcpy(file->data, bt_file_text, file->size);
            slowly();

            if (!fake.near[bt_file_from].away)
            {
                line("+BTOPPPUSH: %u", fake.bt_breaks ? 2U : 1U);
            }
        }

        bt_file[0] = '\0';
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
/* That command was for the one that is connected as this. */
static bool bt_right(uint32_t what, const char *address)
{
    bool right = (fake.bt_with[what] != FAKE_NEAR);

    if (right)
    {
        TEST_ASSERT_EQUAL_STRING(bt_address(fake.bt_with[what]), address);
    }

    return right;
}

/* Calls and music. */
static bool obey_bt_sound(void)
{
    bool     done = true;
    char     address[16];
    char     text[32];
    unsigned a;

    if (sscanf(told, "AT+QBTHFPDISCONN=\"%12[0-9a-f]\"", address) == 1)
    {
        ends(bt_right(FAKE_PHONE, address));
        bt_shut(FAKE_PHONE);
    }
    else if (sscanf(told, "AT+QBTA2DPDISCONN=\"%12[0-9a-f]\"", address) == 1)
    {
        ends(bt_right(FAKE_MUSIC, address));
        bt_shut(FAKE_MUSIC);
    }
    else if (sscanf(told, "AT+QBTHFPDIAL=0,\"%12[0-9a-f]\",\"%31[^\"]\"", address, text) == 2)
    {
        ends(bt_right(FAKE_PHONE, address));
        bt_dial(text);
    }
    else if (sscanf(told, "AT+QBTHFPDIAL=1,\"%12[0-9a-f]\"", address) == 1)
    {
        ends(bt_right(FAKE_PHONE, address));
        bt_dial(NULL);
    }
    else if (sscanf(told, "AT+QBTHFPCALL=%u,\"%12[0-9a-f]\"", &a, address) == 2)
    {
        /* 0 refuses one that comes in, 1 answers it, and 2 ends one. */
        TEST_ASSERT_TRUE((a == 1U) || (a == ((fake.bt_call == 4U) ? 0U : 2U)));
        TEST_ASSERT_TRUE(bt_right(FAKE_PHONE, address));
        bt_take(a == 1U);
    }
    else if (sscanf(told, "AT+QBTHFPVOL=%u,\"%12[0-9a-f]\"", &a, address) == 2)
    {
        TEST_ASSERT_TRUE((a >= 1U) && (a <= 15U));
        fake.bt_volume = a;
        ends(bt_right(FAKE_PHONE, address));
    }
    else if (sscanf(told, "AT+QBTAVRCPCTRL=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE(a <= 3U);
        ends(fake.bt_with[FAKE_BUTTONS] != FAKE_NEAR);
        bt_do(a, a == 1U, a == 0U);
    }
    else if (is_all("AT+QBTAVRCPVOL?"))
    {
        line("+QBTAVRCPVOL: %lu", (unsigned long)fake.bt_loud);
        ends(true);
    }
    else if (sscanf(told, "AT+QBTAVRCPVOL=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE(a <= 127U);
        fake.bt_loud = a;
        ends(true);
    }
    else
    {
        done = false;
    }

    return done;
}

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
        line("+QBTPWR: %u", (fake.bt_on || fake.ble_on) ? (unsigned)fake.bt_can : 0U);
        ends(true);
    }
    else if (sscanf(told, "AT+QBTPWR=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE_MESSAGE(((a & 3U) != 3U) && ((a & ~31U) == 0U), "nothing it can be at once");
        TEST_ASSERT_TRUE_MESSAGE((a == 0U) || (!fake.bt_on && !fake.ble_on), "it is on already");
        fake.bt_visible = false;
        fake.bt_can     = a;
        bt_power((a & 4U) != 0U);
        ble_power((a & 3U) != 0U);
        fake.ble_client = ((a & 2U) != 0U);

        /* It answers once that is done. */
        bt_ready_at = now;
        wait_us     = 700000U;
        ends(true);
    }
    else if (is("AT+QBTNAME=0,\"") && (told[told_len - 1U] == '"'))
    {
        (void)snprintf(fake.bt_name, sizeof(fake.bt_name), "%.*s", (int)(told_len - 15U), &text[1]);
        ends(bt_ready() || fake.ble_on);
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
    else if ((is("AT+QBTSPPCONN=\"") || is("AT+QBTHFPCONN=\"")) && (told_len == 28U))
    {
        bool serial = is("AT+QBTSPPCONN");

        for (a = 0U; a < fake.near_count; a++)
        {
            near = (strncmp(&text[1], bt_address(a), 12U) == 0) ? a : near;
        }

        ends((serial ? fake.bt_linked : fake.bt_with[FAKE_PHONE]) == FAKE_NEAR);
        slowly();

        if ((near != FAKE_NEAR) && !fake.near[near].away)
        {
            bt_pair(near, !fake.near[near].shy);

            if (serial)
            {
                bt_link(near, !fake.near[near].shy && !fake.near[near].closed, true);
            }
            else if (!fake.near[near].shy && !fake.near[near].closed)
            {
                TEST_ASSERT_TRUE((fake.bt_can & 8U) != 0U);
                bt_open(near, FAKE_PHONE);
            }
            else
            {
                /* It says nothing. */
            }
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
        done = obey_bt_sound();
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
    bool        done = is("AT+BT") && !is("AT+BTGATT");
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

        if (!IS_A7670)
        {
            ble_power(a == 1U);
        }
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

/*
 * ****************************************************************************************************
 * The module's BLE
 * ****************************************************************************************************
*/

#if !IS_SIM800
#if IS_A7670 || IS_QUECTEL
/* Bytes out of digits. How many. */
static uint32_t ble_bytes(uint8_t *out, const char *text)
{
    uint32_t len = (uint32_t)strspn(text, "0123456789ABCDEFabcdef");
    unsigned byte;

    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, len % 2U, "half a byte");

    for (uint32_t i = 0U; i < len; i += 2U)
    {
        (void)sscanf(&text[i], "%2x", &byte);
        out[i / 2U] = (uint8_t)byte;
    }

    return len / 2U;
}
#endif

/* Digits out of bytes. */
static const char *ble_digits(const void *data, size_t len)
{
    static char text[640];

    text[0] = '\0';

    for (size_t i = 0U; i < len; i++)
    {
        (void)snprintf(&text[2U * i], 3U, "%02X", ((const uint8_t *)data)[i]);
    }

    return text;
}

/* A read that is not over. */
#if IS_A7670
static void ble_ask(void);
#endif

/* A new characteristic of ours. */
static fake_ble_t *ble_add(const char *uuid, uint32_t what, uint32_t may)
{
    fake_ble_t *one = &fake.ble_ours[fake.ble_ours_count];

    TEST_ASSERT_TRUE_MESSAGE(fake.ble_on && !ble_whole && (fake.ble_service_count > 0U), "not now");
    TEST_ASSERT_TRUE(fake.ble_ours_count < FAKE_BLE);
    memset(one, 0, sizeof(*one));
    (void)snprintf(one->uuid, sizeof(one->uuid), "%.32s", uuid);
    one->service = fake.ble_service_count - 1U;
    one->what    = what;
    one->may     = may;
    fake.ble_ours_count++;

    return one;
}

static void ble_add_service(const char *uuid)
{
    TEST_ASSERT_TRUE_MESSAGE(fake.ble_on && !ble_whole, "not now");
    TEST_ASSERT_TRUE(fake.ble_service_count < FAKE_BLE);
    (void)snprintf(fake.ble_services[fake.ble_service_count], sizeof(fake.ble_services[0]), "%.32s", uuid);
    fake.ble_service_count++;
}

#if IS_A7670 || IS_QUECTEL
/* All have their numbers now: one of the service, two for each and one for its descriptor. */
static void ble_count(fake_ble_t *list, uint32_t count)
{
    uint32_t handle  = 16U;
    uint32_t service = UINT32_MAX;

    for (uint32_t i = 0U; i < count; i++)
    {
        handle         += (list[i].service != service) ? 1U : 0U;
        service         = list[i].service;
        list[i].handle  = handle + 1U;
        list[i].asked   = ((list[i].what & 0x30U) != 0U) ? (handle + 2U) : 0U;
        handle         += (list[i].asked != 0U) ? 3U : 2U;
    }
}
#endif

#if !IS_A7670
static fake_ble_t *ble_find(fake_ble_t *list, uint32_t count, uint32_t handle)
{
    fake_ble_t *one = NULL;

    for (uint32_t i = 0U; (i < count) && (one == NULL); i++)
    {
        one = ((list[i].handle == handle) || ((list[i].asked != 0U) && (list[i].asked == handle))) ? &list[i] : NULL;
    }

    return one;
}
#endif

/* What was told to the other end, if that has asked for it. */
static bool ble_told(const fake_ble_t *one, uint32_t how, const uint8_t *data, uint32_t len)
{
    bool good = (fake.ble_linked != FAKE_NEAR) && (one != NULL) && (one->wants == how);

    if (good)
    {
        TEST_ASSERT_TRUE_MESSAGE((one->what & ((how == 1U) ? 0x10U : 0x20U)) != 0U, "it cannot do that");
        memcpy(fake.ble_got, data, len);
        fake.ble_got_len = len;
        fake.ble_tells++;
    }

    return good;
}
#endif

#if IS_SIM800
static bool obey_ble(void)
{
    return false;
}
#elif IS_QUECTEL
/* A UUID as it writes them: 1,<number> or 0,"<the bytes, the last one first>". Behind it. */
static const char *ble_uuid(char *out, const char *text)
{
    unsigned value;
    int      used = 0;

    if (sscanf(text, "1,%u%n", &value, &used) == 1)
    {
        (void)snprintf(out, 36U, "%04X", value);
    }
    else
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, strncmp(text, "0,\"", 3U), "no UUID");
        TEST_ASSERT_EQUAL_CHAR('"', text[35]);

        for (uint32_t i = 0U; i < 32U; i += 2U)
        {
            out[i]      = text[3U + 30U - i];
            out[i + 1U] = text[3U + 31U - i];
        }

        out[32] = '\0';
        used    = 36;
    }

    return &text[used];
}

/* The same the other way round, for a line. */
static const char *ble_says(const char *uuid)
{
    static char text[36];

    if (strlen(uuid) == 4U)
    {
        unsigned value;

        (void)sscanf(uuid, "%4x", &value);
        (void)snprintf(text, sizeof(text), "%u", value);
    }
    else
    {
        for (uint32_t i = 0U; i < 32U; i += 2U)
        {
            text[i]      = (char)tolower((unsigned char)uuid[30U - i]);
            text[i + 1U] = (char)tolower((unsigned char)uuid[31U - i]);
        }

        text[32] = '\0';
    }

    return text;
}

/* One of ours, by its service and its place in there. */
static fake_ble_t *ble_ours(uint32_t service, uint32_t place)
{
    fake_ble_t *one = NULL;
    uint32_t   next = 0U;

    for (uint32_t i = 0U; (i < fake.ble_ours_count) && (one == NULL); i++)
    {
        if (fake.ble_ours[i].service == service)
        {
            one = (next == place) ? &fake.ble_ours[i] : NULL;
            next++;
        }
    }

    TEST_ASSERT_NOT_NULL_MESSAGE(one, "there is no such one");

    return one;
}

/* The devices nearby, over the time until somebody tells it to stop. */
static void ble_search(void)
{
    for (uint32_t i = 0U; i < (2U * fake.near_count); i++)
    {
        uint32_t    near = i % fake.near_count;
        const char *text = fake.near[near].name;
        size_t      len  = strlen(text);

        wait_us += 300000U;

        /* First what it shows, then its name, for which it was asked. */
        if (fake.near[near].away)
        {
            /* Not a word. */
        }
        else if (i < fake.near_count)
        {
            line("+QBTSCANDATAIND: ,%u,\"%s\",67,0,\"02010603030F18\"", near % 2U, bt_address(near));
        }
        else
        {
            line("+QBTSCANDATAIND: %s,%u,\"%s\",67,4,\"%02X09%s020A08\"", text, near % 2U, bt_address(near),
                 (unsigned)(len + 1U), ble_digits(text, len));
        }
    }
}

static bool obey_ble_server(void)
{
    bool        done = true;
    unsigned    a;
    unsigned    b;
    unsigned    c;
    unsigned    d;
    char        uuid[36];
    uint8_t     bytes[300];
    const char  *next;
    fake_ble_t *one;
    int         used = 0;

    if (is_all("AT+QBTGATADV=1,128,160,0,0,7,0"))
    {
        ends(fake.ble_on && !fake.ble_client);
    }
    else if (sscanf(told, "AT+QBTADVDATA=%u,\"%70[0-9A-F]\"", &a, fake.ble_shows) == 2)
    {
        TEST_ASSERT_EQUAL_UINT32(a, strlen(fake.ble_shows) / 2U);
        TEST_ASSERT_TRUE_MESSAGE(a <= 31U, "more than one may show");
        ends(true);
    }
    else if (sscanf(told, "AT+QBTADVRSPDATA=%u,\"%n", &a, &used) == 1)
    {
        TEST_ASSERT_EQUAL_UINT32(a, ble_bytes(bytes, &told[used]));
        TEST_ASSERT_TRUE_MESSAGE(a <= 31U, "more than one may show");
        TEST_ASSERT_EQUAL_UINT8(a - 1U, bytes[0]);
        TEST_ASSERT_EQUAL_UINT8(9U, bytes[1]);
        (void)snprintf(fake.ble_name, sizeof(fake.ble_name), "%.*s", (int)(a - 2U), (char *)&bytes[2]);
        ends(true);
    }
    else if (sscanf(told, "AT+QBTGATSS=%u,%n", &a, &used) == 1)
    {
        next = ble_uuid(uuid, &told[used]);
        TEST_ASSERT_EQUAL_STRING(",1", next);
        TEST_ASSERT_EQUAL_UINT32(fake.ble_service_count, a);
        ble_add_service(uuid);
        ends(true);
    }
    else if (sscanf(told, "AT+QBTGATSC=%u,%u,%u,%n", &a, &b, &c, &used) == 3)
    {
        next = ble_uuid(uuid, &told[used]);
        TEST_ASSERT_EQUAL_STRING("", next);
        TEST_ASSERT_EQUAL_UINT32(fake.ble_service_count - 1U, a);
        one = ble_add(uuid, c, 0U);
        TEST_ASSERT_EQUAL_PTR(one, ble_ours(a, b));
        ends(true);
    }
    else if (sscanf(told, "AT+QBTGATSCV=%u,%u,%u,%n", &a, &b, &c, &used) == 3)
    {
        one  = ble_ours(a, b);
        next = ble_uuid(uuid, &told[used]);
        TEST_ASSERT_EQUAL_STRING(one->uuid, uuid);
        TEST_ASSERT_EQUAL_INT(1, sscanf(next, ",%u,\"%n", &d, &used));
        one->may = c;
        one->len = d;
        TEST_ASSERT_EQUAL_UINT32(d, ble_bytes(one->value, &next[used]));
        ends(!ble_whole);
    }
    else if (sscanf(told, "AT+QBTGATSCD=%u,%u,3,1,10498,2,\"0000%n", &a, &b, &used) == 2)
    {
        one = ble_ours(a, b);
        TEST_ASSERT_EQUAL_STRING("\"", &told[used]);
        TEST_ASSERT_EQUAL_UINT32(0U, one->asked);
        one->asked = 1U;
        ends(!ble_whole);
    }
    else if (is_all("AT+QBTGATSSC=1,1"))
    {
        for (a = 0U; a < fake.ble_ours_count; a++)
        {
            /* Whoever says that it tells has a place to ask for it. */
            TEST_ASSERT_EQUAL_INT((fake.ble_ours[a].what & 0x30U) != 0U, fake.ble_ours[a].asked != 0U);
        }

        ble_count(fake.ble_ours, fake.ble_ours_count);
        ble_whole = true;
        ends(true);
    }
    else if (is_all("AT+QBTADV=1"))
    {
        TEST_ASSERT_TRUE(ble_whole && !fake.ble_visible && (fake.ble_linked == FAKE_NEAR));
        fake.ble_visible = true;
        ends(true);
    }
    else if (sscanf(told, "AT+QBTGATCHSCV=%u,%u,%u,\"%n", &a, &b, &c, &used) == 3)
    {
        one      = ble_ours(a, b);
        one->len = ble_bytes(one->value, &told[used]);
        TEST_ASSERT_EQUAL_UINT32(c, one->len);
        ends(true);
    }
    else if ((sscanf(told, "AT+QBTGATSNOD=0,%u,%u,%u,\"%n", &a, &b, &c, &used) == 3) ||
             (sscanf(told, "AT+QBTGATSIND=0,%u,%u,%u,\"%n", &a, &b, &c, &used) == 3))
    {
        TEST_ASSERT_EQUAL_UINT32(5U, a);
        TEST_ASSERT_EQUAL_UINT32(c, ble_bytes(bytes, &told[used]));
        ends(ble_told(ble_find(fake.ble_ours, fake.ble_ours_count, b), is("AT+QBTGATSNOD") ? 1U : 2U, bytes, c));
    }
    else
    {
        done = false;
    }

    return done;
}

static bool obey_ble_client(void)
{
    bool        done = true;
    unsigned    a;
    unsigned    b;
    unsigned    c;
    char        text[700];
    uint32_t    near = FAKE_NEAR;
    fake_ble_t *one;
    int         used = 0;

    if (is_all("AT+QBTSCANPARA=1,96,48,0,0"))
    {
        ends(true);
    }
    else if (sscanf(told, "AT+QBTGATSCAN=%u", &a) == 1)
    {
        ends(fake.ble_scans != (a == 1U));
        fake.ble_scans = (a == 1U);

        if (a == 1U)
        {
            ble_search();
        }
    }
    else if (sscanf(told, "AT+QBTGATCONN=1,%u,\"%n", &a, &used) == 1)
    {
        TEST_ASSERT_FALSE_MESSAGE(fake.ble_scans, "it still looks for others");

        for (b = 0U; b < fake.near_count; b++)
        {
            near = (strncmp(&told[used], bt_address(b), 12U) == 0) ? b : near;
        }

        TEST_ASSERT_TRUE(near != FAKE_NEAR);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(near % 2U, a, "another kind of address");
        ends(true);
        slowly();

        if (!fake.near[near].shy)
        {
            ble_count(fake.ble_there, fake.ble_there_count);
            fake.ble_linked = near;
            line("+QBTGATSCON: 5,\"%s\"", bt_address(near));
            line("+QBTGATMTU: 5,247");
        }
    }
    else if (fake.ble_linked == FAKE_NEAR)
    {
        ends(false);
    }
    else if (is_all("AT+QBTGATCHAR=5,1,65535"))
    {
        ends(true);
        slowly();

        /* At most four in a line. */
        for (a = 0U; a < fake.ble_there_count; a += 4U)
        {
            b    = ((fake.ble_there_count - a) < 4U) ? (fake.ble_there_count - a) : 4U;
            used = snprintf(text, sizeof(text), "+QBTCHARDATA: %u", b);

            for (c = a; c < (a + b); c++)
            {
                one   = &fake.ble_there[c];
                used += snprintf(&text[used], sizeof(text) - (size_t)used, ",%s,%lu,%lu,%lu", ble_says(one->uuid),
                                 (unsigned long)(one->handle - 1U), (unsigned long)one->handle,
                                 (unsigned long)one->what);
            }

            line("%s", text);
        }

        if (!fake.ble_quiet)
        {
            line("+QBTATTERR: 0x0A");
        }
    }
    else if (sscanf(told, "AT+QBTGATDESC=5,%u,%u", &a, &b) == 2)
    {
        ends(true);
        slowly();
        c    = 0U;
        used = 0;
        text[0] = '\0';

        for (uint32_t i = 0U; i < fake.ble_there_count; i++)
        {
            one = &fake.ble_there[i];

            if ((i > 0U) && (one->service != one[-1].service) && ((one->handle - 2U) >= a) && ((one->handle - 2U) <= b))
            {
                used += snprintf(&text[used], sizeof(text) - (size_t)used, ",10240,%lu",
                                 (unsigned long)(one->handle - 2U));
                c++;
            }

            if (((one->handle - 1U) >= a) && ((one->handle - 1U) <= b))
            {
                used += snprintf(&text[used], sizeof(text) - (size_t)used, ",10243,%lu",
                                 (unsigned long)(one->handle - 1U));
                c++;
            }

            if ((one->asked != 0U) && (one->asked >= a) && (one->asked <= b))
            {
                used += snprintf(&text[used], sizeof(text) - (size_t)used, ",10498,%lu", (unsigned long)one->asked);
                c++;
            }
        }

        if (c > 0U)
        {
            line("+QBTDESCDATA: %u%s", c, text);
        }
        else
        {
            line("+QBTATTERR: 0x0A");
        }
    }
    else if ((sscanf(told, "AT+QBTGATWRDESC=5,%u,2,\"%2x00\"", &a, &b) == 2) ||
             (sscanf(told, "AT+QBTWRCHAR=5,%u,%u,\"%n", &a, &b, &used) == 2) ||
             (sscanf(told, "AT+QBTWRCHARNORSP=5,%u,%u,\"%n", &a, &b, &used) == 2))
    {
        one = ble_find(fake.ble_there, fake.ble_there_count, a);
        TEST_ASSERT_NOT_NULL(one);
        ends(true);
        slowly();

        if (is("AT+QBTGATWRDESC"))
        {
            TEST_ASSERT_EQUAL_UINT32(one->asked, a);
            one->wants = fake.ble_refuses ? 0U : b;
            line("+QBTGATWRDESC: %s", fake.ble_refuses ? "FAILED" : "OK");
        }
        else
        {
            bool sure = is("AT+QBTWRCHAR=");

            TEST_ASSERT_TRUE_MESSAGE((one->what & (sure ? 8U : 4U)) != 0U, "it cannot do that");
            TEST_ASSERT_EQUAL_STRING(sure ? "\",0,0" : "\"", &told[(uint32_t)used + (2U * b)]);

            if (!fake.ble_refuses)
            {
                one->len = ble_bytes(one->value, &told[used]);
                TEST_ASSERT_EQUAL_UINT32(b, one->len);
            }

            line("+QBTGATWRCHAR%s: %s", sure ? "" : "NORSP", fake.ble_refuses ? "FAILED" : "OK");
        }
    }
    else if (sscanf(told, "AT+QBTRDCHARHAND=5,%u,0,%u", &a, &b) == 2)
    {
        one = ble_find(fake.ble_there, fake.ble_there_count, a);
        TEST_ASSERT_NOT_NULL(one);
        TEST_ASSERT_EQUAL_UINT32(one->handle, a);
        ends(true);
        slowly();

        if (fake.ble_refuses)
        {
            line("+QBTATTERR: 0x02");
        }
        else
        {
            line("+QBTGATRDCHAR: %lu,\"%s\"", (unsigned long)one->len, ble_digits(one->value, one->len));
        }
    }
    else
    {
        done = false;
    }

    return done;
}

static bool obey_ble(void)
{
    bool done = is("AT+QBT") && fake.ble_on;

    if (done && is_all("AT+QBTGATDISCONN=5"))
    {
        ends(fake.ble_linked != FAKE_NEAR);
        fake_ble_close();
    }
    else
    {
        done = done && (fake.ble_client ? obey_ble_client() : obey_ble_server());
    }

    return done;
}
#elif IS_A7670
/* What a command gives in quotes. Without HEX{} it is characters. */
static uint32_t ble_text(uint8_t *out, const char *text)
{
    uint32_t len = 0U;

    if (strcmp(text, "\"\"") != 0)
    {
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, strncmp(text, "\"HEX{", 5U), "it takes this for characters");
        len = ble_bytes(out, &text[5]);
        TEST_ASSERT_EQUAL_STRING("}\"", &text[5U + (2U * len)]);
        TEST_ASSERT_TRUE_MESSAGE(len > 0U, "nothing, and yet HEX{}");
    }

    return len;
}

/* The devices nearby: what they show, and their names behind it. */
static void ble_search(void)
{
    for (uint32_t i = 0U; i < fake.near_count; i++)
    {
        const char *text = fake.near[i].name;
        size_t      len  = strlen(text);

        wait_us += 300000U;

        if (!fake.near[i].away)
        {
            line("+BLESCANRST: 0,%lu,\"%s\",197,\"02010603030F18\"", (unsigned long)i, bt_address(i));
            line("+BLESCANRESPDATA: 0,%lu,\"%s\",197,\"020A08%02X09%s\"", (unsigned long)i, bt_address(i),
                 (unsigned)(len + 1U), ble_digits(text, len));

            /* Once more, and without a name this time. */
            line("+BLESCANRST: 0,%lu,\"%s\",197,\"02010603030F18\"", (unsigned long)i, bt_address(i));
        }
    }
}

static bool obey_ble_server(void)
{
    bool        done = true;
    unsigned    a;
    unsigned    b;
    unsigned    c;
    char        text[40];
    uint8_t     bytes[300];
    fake_ble_t *one;
    int         used = 0;

    if (is_all("AT+BLESREG"))
    {
        TEST_ASSERT_FALSE(ble_registered);
        ble_registered = true;
        line("+BLESREG: 0,ABCDEF50");
        ends(true);
    }
    else if (sscanf(told, "AT+BLESSAD=0,\"%32[0-9A-F]\",%u,1,4", text, &a) == 2)
    {
        TEST_ASSERT_TRUE(ble_registered && (a >= 30U));

        /* Its numbers need not begin with 0. */
        line("+BLESSAD: %lu,ABCDEF50,%s,1,4,0", (unsigned long)fake.ble_service_count + 3U, text);
        ble_add_service(text);
        ends(true);
    }
    else if (sscanf(told, "AT+BLESSCAD=%u,\"%32[0-9A-F]\",4,%u,%u", &a, text, &b, &c) == 4)
    {
        TEST_ASSERT_EQUAL_UINT32(fake.ble_service_count + 2U, a);
        line("+BLESSCAD: %lu,ABCDEF50,%s,4,0", (unsigned long)fake.ble_ours_count, text);
        (void)ble_add(text, b, c);
        ends(true);
    }
    else if (sscanf(told, "AT+BLESSDAD=%u,\"2902\",4,%u", &a, &b) == 2)
    {
        TEST_ASSERT_TRUE((a < fake.ble_ours_count) && !ble_whole && (b == 3U));
        fake.ble_ours[a].asked = 1U;
        line("+BLESSD: 0,1802,0210,0,0");
        ends(true);
    }
    else if (is_all("AT+BLEADV=0,1,1,1,0"))
    {
        line("+BLEADV: ABCDEF50");
        ends(true);
    }
    else if (is_all("AT+BLESSSTART=0,0"))
    {
        for (a = 0U; a < fake.ble_ours_count; a++)
        {
            /* Whoever says that it tells has a place to ask for it. */
            TEST_ASSERT_EQUAL_INT((fake.ble_ours[a].what & 0x30U) != 0U, fake.ble_ours[a].asked != 0U);
        }

        ble_count(fake.ble_ours, fake.ble_ours_count);
        ble_whole = true;

        for (a = 0U; a < fake.ble_service_count; a++)
        {
            line("+BLESSSTART: 0,ABCDEF50,0");
        }

        ends(true);
    }
    else if (is_all("AT+BLESSCAD?"))
    {
        for (a = 0U; a < fake.ble_ours_count; a++)
        {
            one = &fake.ble_ours[a];
            line("+BLESSCAD: %u,ABCDEF50,%s,4,%lu,%lu,%lu", a, one->uuid, (unsigned long)one->what,
                 (unsigned long)one->may, (unsigned long)one->handle);
        }

        ends(true);
    }
    else if (is_all("AT+BLESLSTART=0"))
    {
        if (ble_whole && !fake.ble_visible && (fake.ble_linked == FAKE_NEAR))
        {
            fake.ble_visible = true;
            line("+BLESLSTART: 0,ABCDEF50");
            ends(true);
        }
        else
        {
            ends(false);
        }
    }
    else if ((sscanf(told, "AT+BLESNTY=%u,%n", &a, &used) == 1) || (sscanf(told, "AT+BLESIND=%u,%n", &a, &used) == 1))
    {
        TEST_ASSERT_TRUE(a < fake.ble_ours_count);
        one = &fake.ble_ours[a];
        b   = ble_text(bytes, &told[used]);
        c   = ble_told(one, is("AT+BLESNTY") ? 1U : 2U, bytes, b) ? 0U : 1U;
        line("+BLES%s: %u,ABCDEF50,1,%lu", is("AT+BLESNTY") ? "NTY" : "IND", c, (unsigned long)one->handle);
        ends(true);
    }
    else if (sscanf(told, "AT+BLESRSP=%u,%n", &a, &used) == 1)
    {
        TEST_ASSERT_TRUE_MESSAGE(ble_waits, "nobody has asked");
        ble_waits = false;
        b         = ble_text(bytes, &told[used]);
        line("+BLESRSP: 0,ABCDEF50,1,17");
        ends(true);

        if (a == 1U)
        {
            fake.ble_writes++;
        }
        else
        {
            /* What does not fit into a packet it asks for with the next one. */
            c = fake.ble_mtu - 1U;
            b = (b < c) ? b : c;
            memcpy(&fake.ble_got[fake.ble_got_len], bytes, b);
            fake.ble_got_len += b;

            if (b == c)
            {
                ble_offset += b;
                ble_ask();
            }
            else
            {
                fake.ble_reads++;
            }
        }
    }
    else if (sscanf(told, "AT+BLEDISCONN=%u", &a) == 1)
    {
        TEST_ASSERT_EQUAL_UINT32(6U, a);
        ends(fake.ble_linked != FAKE_NEAR);
        fake_ble_close();
    }
    else
    {
        done = false;
    }

    return done;
}

static bool obey_ble_client(void)
{
    bool        done = true;
    unsigned    a;
    unsigned    b;
    uint8_t     bytes[300];
    fake_ble_t *one = NULL;
    int         used = 0;

    if (sscanf(told, "AT+BLESCAN=0,%u", &a) == 1)
    {
        ends(fake.ble_scans != (a == 1U));
        fake.ble_scans = (a == 1U);

        if (a == 1U)
        {
            ble_search();
        }
    }
    else if (sscanf(told, "AT+BLECCON=%u", &a) == 1)
    {
        TEST_ASSERT_FALSE_MESSAGE(fake.ble_scans, "it still looks for others");
        TEST_ASSERT_TRUE(a < fake.near_count);
        ends(true);
        slowly();

        if (!fake.near[a].shy)
        {
            ble_count(fake.ble_there, fake.ble_there_count);
            fake.ble_linked = a;
            line("+BLECCON: 6,\"%s\"", bt_address(a));
            wait_us = 2U * fake.net_us;

            if (!fake.ble_quiet)
            {
                line("+BLECSRCHSERV: DISCOVER COMPLETION");
                ble_searched = coming_at[coming_in - 1U];
            }
        }
    }
    else if (sscanf(told, "AT+BLECDISC=%u", &a) == 1)
    {
        TEST_ASSERT_EQUAL_UINT32(6U, a);
        ends(fake.ble_linked != FAKE_NEAR);
        fake_ble_close();
    }
    else if (fake.ble_linked == FAKE_NEAR)
    {
        ends(false);
    }
    else if (is_all("AT+BLECGC?"))
    {
        TEST_ASSERT_TRUE_MESSAGE(fake.ble_quiet || (now >= ble_searched), "it is still looking");

        /* With what each of them can in older manuals only. */
        for (a = 0U; a < fake.ble_there_count; a++)
        {
            one = &fake.ble_there[a];

            if (fake.firmware_old)
            {
                line("+BLECGC: %lu,%u,%lu,0x%s", (unsigned long)one->service, a, (unsigned long)one->what, one->uuid);
            }
            else
            {
                line("+BLECGC: %lu,%u,0x%s", (unsigned long)one->service, a, one->uuid);
            }
        }

        ends(true);
    }
    else if (is_all("AT+BLECGD?"))
    {
        b = 0U;

        for (a = 0U; a < fake.ble_there_count; a++)
        {
            line("+BLECGD: %u,%u,0x2901", a, b);
            b++;

            if (fake.ble_there[a].asked != 0U)
            {
                line("+BLECGD: %u,%u,0x2902", a, b);
                b++;
            }
        }

        ends(true);
    }
    else if (sscanf(told, "AT+BLECRC=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE(a < fake.ble_there_count);
        one = &fake.ble_there[a];
        ends(!fake.ble_refuses);
        slowly();

        if (!fake.ble_refuses)
        {
            line("+BLECRC: %u,\"%s\"", a, ble_digits(one->value, one->len));
        }
    }
    else if (sscanf(told, "AT+BLECWC=%u,%u,%n", &a, &b, &used) == 2)
    {
        TEST_ASSERT_TRUE(a < fake.ble_there_count);
        one = &fake.ble_there[a];
        TEST_ASSERT_TRUE_MESSAGE((one->what & ((b == 1U) ? 8U : 4U)) != 0U, "it cannot do that");
        a = ble_text(bytes, &told[used]);

        if (!fake.ble_refuses)
        {
            memcpy(one->value, bytes, a);
            one->len = a;
        }

        ends(!fake.ble_refuses);
    }
    else if (sscanf(told, "AT+BLECWD=%u,%n", &a, &used) == 1)
    {
        for (b = 0U; (b < fake.ble_there_count) && (one == NULL); b++)
        {
            /* Counted as above, the first of each being another one. */
            a  -= (fake.ble_there[b].asked != 0U) ? 2U : 1U;
            one = (a >= 0x80000000U) ? &fake.ble_there[b] : NULL;
        }

        TEST_ASSERT_NOT_NULL(one);
        TEST_ASSERT_TRUE_MESSAGE((one->asked != 0U) && (a == UINT32_MAX), "another descriptor");
        TEST_ASSERT_EQUAL_UINT32(2U, ble_text(bytes, &told[used]));
        TEST_ASSERT_EQUAL_UINT8(0U, bytes[1]);
        one->wants = fake.ble_refuses ? 0U : bytes[0];
        ends(!fake.ble_refuses);
    }
    else
    {
        done = false;
    }

    return done;
}

static bool obey_ble(void)
{
    bool     done = is("AT+BLE");
    unsigned a;

    if (!done || fake.ble_none)
    {
        if (done)
        {
            ends(false);
        }
    }
    else if (is_all("AT+BLEPOWER?"))
    {
        line("+BLEPOWER: %d", fake.ble_on ? 1 : 0);
        ends(true);
    }
    else if (sscanf(told, "AT+BLEPOWER=%u", &a) == 1)
    {
        TEST_ASSERT_TRUE_MESSAGE((a == 1U) != fake.ble_on, "it is so already");
        ble_power((a == 1U) && (fake.ble_address != NULL));

        /* It answers once that is done. */
        wait_us = 3000000U;
        ends((a == 0U) || fake.ble_on);
    }
    else if (is_all("AT+BLEADDR?"))
    {
        line("+BLEADDR: %s", (fake.ble_address != NULL) ? fake.ble_address : "00:00:00:00:00:00");
        ends(true);
    }
    else if (sscanf(told, "AT+BLEADDR=\"%17[0-9A-F:]\"", ble_own) == 1)
    {
        TEST_ASSERT_TRUE(!fake.ble_on);
        fake.ble_address = ble_own;
        ends(true);
    }
    else if (sscanf(told, "AT+BLEHOST=\"%63[^\"]\"", fake.ble_name) == 1)
    {
        ends(fake.ble_on && (strlen(fake.ble_name) <= 18U));
    }
    else if (is_all("AT+BLECREG"))
    {
        TEST_ASSERT_TRUE(fake.ble_on && !ble_registered);
        ble_registered  = true;
        fake.ble_client = true;
        line("+BLECREG: 0,ABCDEF00");
        ends(true);
    }
    else
    {
        done = fake.ble_on && (fake.ble_client ? obey_ble_client() : obey_ble_server());
    }

    return done;
}
#else
/* The line that says how it went. */
static void ble_says(const char *command, bool good)
{
    line("+%s: %d", command, good ? 1 : 0);
    ends(true);
}

static bool obey_ble(void)
{
    bool        done = is("AT+BTGATT");
    unsigned    a;
    unsigned    b;
    char        text[40];
    fake_ble_t *one;
    int         used = 0;

    if (!done || fake.ble_none || !bt_ready())
    {
        if (done)
        {
            ends(false);
        }
    }
    else if (is_all("AT+BTGATTREG=1"))
    {
        ble_registered = true;
        ble_says("BTGATTREG", true);
    }
    else if (is_all("AT+BTGATTCREDB"))
    {
        ble_says("BTGATTCREDB", ble_registered);
    }
    else if (sscanf(told, "AT+BTGATTCRESRV=%32[0-9A-F]", text) == 1)
    {
        ble_add_service(text);
        ble_says("BTGATTCRESRV", true);
    }
    else if (sscanf(told, "AT+BTGATTCRECHAR=%32[0-9A-F],%u,%u", text, &a, &b) == 3)
    {
        one = ble_add(text, a, 3U);
        TEST_ASSERT_EQUAL_UINT32(17U, b);
        one->handle = 10U + (3U * fake.ble_ours_count);
        line("+BTGATTCRECHAR: 1,0X%s,%lu", text, (unsigned long)one->handle);
        ends(true);
    }
    else if (is_all("AT+BTGATTCRECHARDES"))
    {
        TEST_ASSERT_TRUE(fake.ble_ours_count > 0U);
        one        = &fake.ble_ours[fake.ble_ours_count - 1U];
        one->asked = one->handle + 1U;
        ble_says("BTGATTCRECHARDES", true);
    }
    else if (is_all("AT+BTGATTSRVADD"))
    {
        for (a = 0U; a < fake.ble_ours_count; a++)
        {
            /* Whoever says that it tells has a place to ask for it. */
            TEST_ASSERT_EQUAL_INT((fake.ble_ours[a].what & 0x30U) != 0U, fake.ble_ours[a].asked != 0U);
        }

        ble_whole = true;
        ble_says("BTGATTSRVADD", true);
    }
    else if (is_all("AT+BTGATTACT=1"))
    {
        TEST_ASSERT_TRUE(ble_whole);
        fake.ble_visible = true;
        (void)snprintf(fake.ble_name, sizeof(fake.ble_name), "%s", fake.bt_name);
        ends(true);
    }
    else if (sscanf(told, "AT+BTGATTREADCFM=%u,%n", &a, &used) == 1)
    {
        TEST_ASSERT_TRUE_MESSAGE(ble_waits, "nobody has asked");
        ble_waits        = false;
        b                = told_len - (uint32_t)used;
        TEST_ASSERT_TRUE((b > 0U) && (b <= 20U));
        fake.ble_nos    += (a != 0U) ? 1U : 0U;
        fake.ble_got_len = (a == 0U) ? b : 0U;
        fake.ble_reads++;
        memcpy(fake.ble_got, &told[used], b);
        ble_says("BTGATTREADCFM", true);
    }
    else if (is_all("AT+BTGATTWRCFM=0"))
    {
        TEST_ASSERT_TRUE_MESSAGE(ble_waits, "nobody has asked");
        ble_waits = false;
        fake.ble_writes++;
        ble_says("BTGATTWRCFM", true);
    }
    else if ((sscanf(told, "AT+BTGATTNOTIFY=%u,%n", &a, &used) == 1) ||
             (sscanf(told, "AT+BTGATTSENDIND=%u,%n", &a, &used) == 1))
    {
        b   = told_len - (uint32_t)used;
        one = ble_find(fake.ble_ours, fake.ble_ours_count, a);
        TEST_ASSERT_TRUE(b <= 20U);

        if (is("AT+BTGATTNOTIFY"))
        {
            line("+BTGATTNOTIFY:%d", ble_told(one, 1U, (uint8_t *)&told[used], b) ? 1 : 0);
            ends(true);
        }
        else
        {
            ble_says("BTGATTSENDIND", ble_told(one, 2U, (uint8_t *)&told[used], b));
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

#if IS_SIM800 || IS_QUECTEL
void fake_bt_join(uint32_t near, uint32_t what)
{
    wait_us = 0U;
    TEST_ASSERT_TRUE_MESSAGE(bt_ready() && fake.bt_visible, "nobody can see it");

    if (bt_place(near) == 0U)
    {
        bt_pair(near, true);
    }

#if IS_SIM800
    bt_calling    = near;
    bt_calling_as = what;
    line("+BTCONNECTING: \"%s\",\"%s\"", bt_address(near), bt_kinds[what]);
#else
    TEST_ASSERT_TRUE((what != FAKE_HEADSET) && ((fake.bt_can & ((what == FAKE_PHONE) ? 8U : 16U)) != 0U));
    bt_open(near, what);
#endif
}

void fake_bt_leave(uint32_t what)
{
    wait_us = 0U;
    bt_shut(what);
}

void fake_bt_call(uint32_t state, const char *whom)
{
    wait_us      = 0U;
    fake.bt_call = state;
    (void)snprintf(fake.bt_number, sizeof(fake.bt_number), "%s", whom);
    bt_say_call();
}

void fake_bt_play(bool on)
{
    wait_us = 0U;
    bt_sound(on);
}
#endif

#if IS_SIM800
void fake_bt_push(uint32_t near, const char *file_name, const char *text)
{
    wait_us      = 0U;
    bt_file_from = near;
    (void)snprintf(bt_file, sizeof(bt_file), "BtReceived\\%.60s", file_name);
    (void)snprintf(bt_file_text, sizeof(bt_file_text), "%s", text);
    line("+BTOPPPUSHING: \"%s\",\"%s\"", fake.near[near].name, file_name);
}
#endif

#if !IS_SIM800
/* The one that is connected has asked, and wants an answer. */
static void ble_ask(void)
{
    ble_waits = !IS_QUECTEL;

#if IS_A7670
    line("+BLESRREQ: ABCDEF50,6,0,\"%s\",%lu,0,%lu", bt_address(fake.ble_linked),
         (unsigned long)ble_about->handle, (unsigned long)ble_offset);
#elif IS_SIM7600
    line("+BTGATTREADIND: %lu,22", (unsigned long)ble_about->handle);
#else
    /* It answers by itself. */
    memcpy(fake.ble_got, ble_about->value, ble_about->len);
    fake.ble_got_len = ble_about->len;
    fake.ble_reads++;
    line("+QBTGATRDDATAIND: 5,%lu,%lu,\"%s\"", (unsigned long)ble_about->handle, (unsigned long)ble_about->len,
         ble_digits(ble_about->value, ble_about->len));
#endif
}

/* One of a list by its UUID, or the test fails. */
static fake_ble_t *ble_named(fake_ble_t *list, uint32_t count, const char *uuid)
{
    fake_ble_t *one = NULL;

    for (uint32_t i = 0U; (i < count) && (one == NULL); i++)
    {
        one = (strcmp(list[i].uuid, uuid) == 0) ? &list[i] : NULL;
    }

    TEST_ASSERT_NOT_NULL_MESSAGE(one, uuid);

    return one;
}

/* The one that is connected does something with one of ours. */
static fake_ble_t *ble_touch(const char *uuid)
{
    wait_us = 0U;
    TEST_ASSERT_TRUE_MESSAGE(fake.ble_linked != FAKE_NEAR, "nobody is connected");
    TEST_ASSERT_FALSE_MESSAGE(ble_waits, "it waits for an answer");

    return ble_named(fake.ble_ours, fake.ble_ours_count, uuid);
}

fake_ble_t* fake_ble_offer(const char *uuid, uint32_t service, uint32_t what, const char *value)
{
    fake_ble_t *one = &fake.ble_there[fake.ble_there_count];

    TEST_ASSERT_TRUE(fake.ble_there_count < FAKE_BLE);
    memset(one, 0, sizeof(*one));
    (void)snprintf(one->uuid, sizeof(one->uuid), "%.32s", uuid);
    one->service = service;
    one->what    = what;
    one->len     = (uint32_t)strlen(value);
    memcpy(one->value, value, one->len);
    fake.ble_there_count++;

    return one;
}

void fake_ble_connect(uint32_t near)
{
    wait_us = 0U;
    TEST_ASSERT_TRUE_MESSAGE(fake.ble_visible && (fake.ble_linked == FAKE_NEAR), "nobody can see it");
    fake.ble_visible = (IS_SIM7600 && !IS_A7670);
    fake.ble_linked  = near;

    if (IS_A7670)
    {
        line("+BLESCON: 1,ABCDEF50,%s,6", bt_address(near));
        line("+BLEMTU: 6,%lu", (unsigned long)fake.ble_mtu);
    }
    else if (IS_SIM7600)
    {
        line("+BTGATTCONN: 1, %s", bt_address(near));
    }
    else
    {
        line("+QBTGATSCON: 5,\"%s\"", bt_address(near));

        for (uint32_t i = 0U; i < fake.ble_ours_count; i++)
        {
            line("+QBTLESTATE: %lu,5,\"%s\",1,%lu", (unsigned long)i, bt_address(near),
                 (unsigned long)fake.ble_ours[i].handle);
        }

        line("+QBTGATMTU: 5,247");
    }
}

void fake_ble_close(void)
{
    uint32_t near = fake.ble_linked;

    wait_us         = 0U;
    fake.ble_linked = FAKE_NEAR;
    ble_waits       = false;

    for (uint32_t i = 0U; i < FAKE_BLE; i++)
    {
        fake.ble_ours[i].wants  = 0U;
        fake.ble_there[i].wants = 0U;
    }

    if (near == FAKE_NEAR)
    {
        /* It has gone already. */
    }
    else if (IS_A7670 && fake.ble_client)
    {
        line("+BLEDISC: 0,\"%s\"", bt_address(near));
    }
    else if (IS_A7670)
    {
        line("+BLESCON: 0,ABCDEF50,%s,6", bt_address(near));
    }
    else if (IS_SIM7600)
    {
        line("+BTGATTCONN: 0, %s", bt_address(near));
    }
    else
    {
        line("+QBTGATSDCON: 5,\"%s\"", bt_address(near));

        for (uint32_t i = 0U; !fake.ble_client && (i < fake.ble_ours_count); i++)
        {
            line("+QBTLESTATE: %lu,5,\"%s\",0,%lu", (unsigned long)i, bt_address(near),
                 (unsigned long)fake.ble_ours[i].handle);
        }
    }
}

void fake_ble_listen(const char *uuid, uint32_t how)
{
    fake_ble_t *one = ble_touch(uuid);

    TEST_ASSERT_TRUE_MESSAGE(one->asked != 0U, "it has nothing to tell");
    one->wants = how;

    if (IS_A7670)
    {
        line("+BLESCCCD: ABCDEF50,6,0,\"%s\",%lu,%lu", bt_address(fake.ble_linked), (unsigned long)one->asked,
             (unsigned long)how);
    }
    else if (IS_SIM7600)
    {
        ble_waits = true;
        line("+BTGATTWRIND: %lu,0%lu00", (unsigned long)one->asked, (unsigned long)how);
    }
    else
    {
        line("+QBTGATDESCDATA: 5,%lu,2,\"0%lu00\"", (unsigned long)one->asked, (unsigned long)how);
    }
}

void fake_ble_read(const char *uuid)
{
    ble_about = ble_touch(uuid);
#if IS_A7670
    ble_offset = 0U;
#endif
    TEST_ASSERT_TRUE_MESSAGE((ble_about->may & 1U) != 0U, "it cannot be read");
    fake.ble_got_len = 0U;
    ble_ask();
}

void fake_ble_write(const char *uuid, const void *data, size_t len, bool sure)
{
    fake_ble_t *one = ble_touch(uuid);

    TEST_ASSERT_TRUE_MESSAGE((one->may & 2U) != 0U, "it cannot be written");
    ble_waits = !IS_QUECTEL && (sure || !IS_A7670);

    if (IS_A7670)
    {
        line("+BLESWREQ: ABCDEF50,6,0,\"%s\",%lu,%s,%d,0,0", bt_address(fake.ble_linked), (unsigned long)one->handle,
             ble_digits(data, len), sure ? 1 : 0);
    }
    else if (IS_SIM7600)
    {
        line("+BTGATTWRIND: %lu,%s", (unsigned long)one->handle, ble_digits(data, len));
    }
    else
    {
        memcpy(one->value, data, len);
        one->len = (uint32_t)len;
        fake.ble_writes++;
        line("+QBTLEVALDATA: %u,\"%s\",%u,\"%s\"", (unsigned)(one - fake.ble_ours), bt_address(fake.ble_linked),
             (unsigned)len, ble_digits(data, len));
    }
}

void fake_ble_tell(const char *uuid, const void *data, size_t len)
{
    fake_ble_t *one = ble_named(fake.ble_there, fake.ble_there_count, uuid);

    wait_us = 0U;
    TEST_ASSERT_TRUE_MESSAGE(one->wants != 0U, "nobody has asked for it");

    if (IS_A7670)
    {
        line("+BLEC%s: 6,%u,\"%s\"", (one->wants == 1U) ? "NTY" : "IND", (unsigned)(one - fake.ble_there),
             ble_digits(data, len));
    }
    else
    {
        line("+QBTGAT%s: %lu,%u,\"%s\"", (one->wants == 1U) ? "NOD" : "IND", (unsigned long)one->handle,
             (unsigned)len, ble_digits(data, len));
    }
}
#endif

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
    else if (sscanf(told, "AT+FSDEL=C:\\User\\%63[^\r]", text) == 1)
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
    else if (sscanf(told, "AT+FSFLSIZE=C:\\User\\%63[^\r]", text) == 1)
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
    else if (!obey_all() && !obey_bt() && !obey_ble() && !obey_module())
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
    CELL_UART.RxState     = HAL_UART_STATE_READY;
    CELL_UART.RxEventType = type;
    cell_irq((uint16_t)(CELL_UART.RxXferSize - CELL_UART.RxXferCount));
}

/* One byte has come to the STM32. */
static void receive(uint8_t byte)
{
    if (CELL_UART.RxState != HAL_UART_STATE_BUSY_RX)
    {
        fake.lost++;
    }
    else
    {
        rx_data[CELL_UART.RxXferSize - CELL_UART.RxXferCount] = byte;
        CELL_UART.RxXferCount--;

        if (CELL_UART.RxXferCount == 0U)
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

            if ((CELL_UART.RxState == HAL_UART_STATE_BUSY_RX) &&
                (CELL_UART.RxXferCount < CELL_UART.RxXferSize))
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
            CELL_UART.gState = HAL_UART_STATE_READY;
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

    TEST_ASSERT_EQUAL_PTR(&CELL_UART, huart);
    TEST_ASSERT_EQUAL_HEX32(HAL_UART_STATE_READY, CELL_UART.gState);
    TEST_ASSERT_TRUE(Size > 0U);

    if (fake.uart_refuses > 0U)
    {
        fake.uart_refuses--;
    }
    else
    {
        status           = HAL_OK;
        CELL_UART.gState = HAL_UART_STATE_BUSY_TX;
        tx_data          = pData;
        tx_size          = Size;
        tx_done          = 0U;
        tx_start         = now;
    }

    return status;
}

HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_IT(UART_HandleTypeDef *huart, uint8_t *pData, uint16_t Size)
{
    TEST_ASSERT_EQUAL_PTR(&CELL_UART, huart);
    TEST_ASSERT_EQUAL_HEX32(HAL_UART_STATE_READY, CELL_UART.RxState);
    CELL_UART.RxState     = HAL_UART_STATE_BUSY_RX;
    CELL_UART.RxXferSize  = Size;
    CELL_UART.RxXferCount = Size;
    rx_data               = pData;

    if (fake.early)
    {
        fake.early = false;
        say_byte((uint8_t)'\n', 0U);
        now += 2U * CHAR_US;
    }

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
    TEST_ASSERT_EQUAL_PTR(&CELL_UART, huart);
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
    memset(&CELL_UART, 0, sizeof(CELL_UART));
    memset(rules, 0, sizeof(rules));

    CELL_UART.Init.BaudRate = 115200U;
    CELL_UART.gState        = HAL_UART_STATE_READY;
    CELL_UART.RxState       = HAL_UART_STATE_READY;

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

    fake.ble_linked  = FAKE_NEAR;
    fake.ble_mtu     = 23U;
    fake.ble_address = "C1:02:03:04:05:06";
    ble_power(false);

    fake.bt_lists = 1U;
    fake.bt_call  = FAKE_NO_CALL;
    fake.bt_loud  = 64U;
    bt_alone();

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
