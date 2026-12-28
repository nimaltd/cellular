/**
 * @file        cell.c
 * @brief       The core of cellular: power, SIM card, network, internet, clock and codes.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 * @linkedin    https://www.linkedin.com/in/nimaltd
 * @youtube     https://www.youtube.com/@nimaltd
 * @instagram   https://instagram.com/github.nimaltd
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

#include "cell_priv.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The time for the look that tells whether the module is still there. */
#define CELL_LOOK_MS            2000U

/* +CREG: <n>,<stat>. The library sets <n> to 1, and a module that restarts forgets it. */
#define CELL_CREG_SET           1
#define CELL_CREG_HOME          1
#define CELL_CREG_ROAMING       5

/* How long the module may take to come on when cell_process() tries. Without a pin there is nothing to
   wait for: one that is on has answered before. */
#if (CELL_POWER == CELL_POWER_SELF)
#define CELL_AGAIN_MS           0U
#else
#define CELL_AGAIN_MS           CELL_START_MS
#endif

/* The longest name of a file. */
#define CELL_NAME_MAX           40U

/* The clock of a module that nobody has set begins years ago: in 2004, 1980 or 1970. */
#define CELL_YEAR_MIN           24U
#define CELL_YEAR_MAX           70U

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

cell_t cell;

/* What the module sends. By itself, so a linker script can put it where the DMA gets to. */
static uint8_t cell_memory[CELL_MEMORY_SIZE];

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_listen(void);
static cell_err_t cell_start(uint32_t ms);
static cell_err_t cell_power_up(uint32_t ms);
static cell_err_t cell_ask(uint32_t ms);
#if (CELL_POWER != CELL_POWER_SELF)
static void       cell_power_pin(bool on);
#endif
#if (CELL_POWER == CELL_POWER_KEY)
static void       cell_press(uint32_t ms);
#endif
static cell_err_t cell_sim(void);
static cell_err_t cell_pin(void);
static void       cell_ask_info(char *out, size_t size, const char *command);
static cell_err_t cell_go_online(void);
static void       cell_offline(void);
static void       cell_lost(void);
static void       cell_watch(void);
static void       cell_check(void);
static const char *cell_answered(const char *name);
static bool       cell_has_network(const char *name, bool *roaming);
static void       cell_tell(void);
#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)
static void       cell_tell_link(bool *told, bool now, bool begins, cell_event_t event);
#endif
#if (CELL_USE_CALL != 0) || (CELL_USE_BT_PHONE != 0)
static cell_call_t cell_call_state(int32_t state);
#endif
static cell_err_t cell_talk(const void *data, uint16_t len, const char *expect, uint32_t timeout_ms,
                            const char *format, va_list args);
static uint32_t   cell_digit(char c);
static uint8_t    cell_two(const char *text);
static bool       cell_ussd_open(const char *answer);
static cell_err_t cell_ussd_text(char *answer);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Take the UART of the module, and start to receive. Once, before anything else.
 *
 * @return CELL_ERR_NONE, CELL_ERR_INVALID for a UART that CubeMX has not set up yet or that sends with a
 *         circular DMA, or CELL_ERR_MUTEX.
 */
cell_err_t cell_init(void)
{
    cell_err_t err;

    /* Not the two in front of ready: they have a mutex, which may be a real one by now. */
    memset(&cell.data, 0, sizeof(cell.data));
    memset(&cell.info, 0, sizeof(cell.info));
    memset(&cell.priv.ready, 0, sizeof(cell.priv) - offsetof(cell_priv_t, ready));

    /* Before it listens, as cell_irq() may come at once. */
    cell.priv.ready = true;
    err = (osal_mutex_create(&cell.priv.mutex) == OSAL_ERR_NONE) ? cell_listen() : CELL_ERR_MUTEX;

    /* Every other call asks for this first. */
    cell.priv.ready = (err == CELL_ERR_NONE);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Keep the receiver going. Call it from HAL_UARTEx_RxEventCallback().
 *
 * @param[in] size  What the HAL gave the callback.
 */
void cell_irq(uint16_t size)
{
    if (cell.priv.ready)
    {
        atc_irq(&cell.priv.atc, size);
    }
}

/*****************************************************************************************************/
/**
 * @brief Look after the module and call your callbacks. In every pass of the loop, or in one task. Not
 *        from an interrupt.
 */
void cell_process(void)
{
    /* No time to wait: whoever has the module reads what comes meanwhile. */
    if (osal_mutex_lock(&cell.priv.mutex, 0U) == OSAL_ERR_NONE)
    {
        if (cell_begin(false) == CELL_ERR_NONE)
        {
            cell_watch();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    /* Without the mutex, so a callback may call anything. */
    if (cell.priv.ready && !cell.priv.idle)
    {
        cell_tell();
#if (CELL_USE_CALL != 0)
        cell_call_tell();
#endif
#if (CELL_USE_SMS != 0)
        cell_sms_tell();
#endif
#if (CELL_USE_BT_PHONE != 0)
        cell_bt_phone_tell();
#endif
#if (CELL_USE_BT_FILE != 0)
        cell_bt_file_tell();
#endif
#if (CELL_USE_BLE != 0)
        cell_ble_tell();
#endif
#if (CELL_USE_MQTT != 0)
        cell_mqtt_watch();
#endif
    }
}

/*****************************************************************************************************/
/**
 * @brief Turn the module on, and set it and the SIM card up. One that is on already is set up again.
 *
 * @param[in] pin  The PIN of the SIM card, NULL for a card without one.
 * @return CELL_ERR_NONE, CELL_ERR_OFF when it does not come on, CELL_ERR_SIM or CELL_ERR_PIN when it is
 *         on but its card does not work, or another CELL_ERR_ value.
 */
cell_err_t cell_on(const char *pin)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(false);

        if ((err == CELL_ERR_NONE) && (pin != NULL) &&
            ((strlen(pin) >= sizeof(cell.priv.pin)) || !cell_plain(pin)))
        {
            err = CELL_ERR_INVALID;
        }

        if (err == CELL_ERR_NONE)
        {
            /* Kept, for a module that restarts by itself. */
            cell.priv.pin[0] = '\0';
            if (pin != NULL)
            {
                strcpy(cell.priv.pin, pin);
            }

            cell.priv.pin_refused = false;
            cell.priv.wanted      = true;
            err                   = cell_start(CELL_START_MS);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn the module off. It stays off until cell_on(), also with CELL_AUTO_ON.
 *
 * @return CELL_ERR_NONE, CELL_ERR_OFF when nothing answers, or another CELL_ERR_ value.
 */
cell_err_t cell_off(void)
{
    cell_err_t err = CELL_ERR_MUTEX;
    uint32_t   start;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(false);

        if (err == CELL_ERR_NONE)
        {
            cell.priv.wanted = false;
            cell.priv.net    = false;
#if (CELL_USE_BT != 0)
            cell.priv.bt_wanted = false;
#endif
#if (CELL_USE_BLE != 0)
            cell.priv.ble_wanted = false;
#endif

            /* A command first: it lets the module leave the network and close its files. */
            err = cell_ask(CELL_ALIVE_MS);
            if (err == CELL_ERR_NONE)
            {
                err   = cell_module_off();
                start = HAL_GetTick();

                /* It goes on for some seconds. A cell_on() right after this would take it for one that
                   is on. */
                while ((err == CELL_ERR_NONE) && !cell_over(start, CELL_OFF_MS) &&
                       (cell_send("OK", CELL_ASK_MS, "AT") == CELL_ERR_NONE))
                {
                    cell_wait(CELL_ASK_MS);
                }
            }

#if (CELL_POWER == CELL_POWER_KEY)
            /* Only for one that was on until now. The key turns one that is off on. */
            if ((err != CELL_ERR_NONE) && cell.data.on)
            {
                cell_press(CELL_PRESS_OFF_MS);
                err = CELL_ERR_NONE;
            }
#elif (CELL_POWER == CELL_POWER_SWITCH)
            cell_power_pin(false);
            err = CELL_ERR_NONE;
#endif

            cell_lost();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Wait until a network has the module, its own or another one that takes it.
 *
 * @param[in] timeout_ms  How long at most. A first search may take minutes.
 * @return CELL_ERR_NONE, CELL_ERR_NETWORK when none has it, or another CELL_ERR_ value.
 */
cell_err_t cell_register(uint32_t timeout_ms)
{
    uint32_t   start = HAL_GetTick();
    cell_err_t err;

    do
    {
        err = CELL_ERR_MUTEX;

        /* Given back between two looks, so other threads get at the module. */
        if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
        {
            err = cell_begin(true);

            if (err == CELL_ERR_NONE)
            {
                cell_check();
                err = cell.data.registered ? CELL_ERR_NONE : CELL_ERR_NETWORK;
            }

            osal_mutex_unlock(&cell.priv.mutex);
        }

        if (err == CELL_ERR_NETWORK)
        {
            cell_wait(CELL_ASK_MS);
        }
    }
    while ((err == CELL_ERR_NETWORK) && !cell_over(start, timeout_ms));

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Go on the internet. With CELL_AUTO_ON it is kept, for later when it does not work now, and for
 *        after a loss.
 *
 * @param[in] apn       The access point of your operator, such as "internet".
 * @param[in] user      The user for it, NULL for none.
 * @param[in] password  The password for it, NULL for none.
 * @return CELL_ERR_NONE, CELL_ERR_INVALID for a text that is too long or has a quote in it,
 *         CELL_ERR_NETWORK when no network has the module yet, or another CELL_ERR_ value.
 */
cell_err_t cell_net_open(const char *apn, const char *user, const char *password)
{
    const char *name = (user != NULL) ? user : "";
    const char *word = (password != NULL) ? password : "";
    cell_err_t err   = CELL_ERR_MUTEX;

    assert_param(apn != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(false);

        if ((err == CELL_ERR_NONE) &&
            ((strlen(apn) >= sizeof(cell.priv.apn)) || (strlen(name) >= sizeof(cell.priv.user)) ||
             (strlen(word) >= sizeof(cell.priv.password)) || !cell_plain(apn) || !cell_plain(name) ||
             !cell_plain(word)))
        {
            err = CELL_ERR_INVALID;
        }

        if (err == CELL_ERR_NONE)
        {
            /* Kept, also when it does not work now. */
            strcpy(cell.priv.apn, apn);
            strcpy(cell.priv.user, name);
            strcpy(cell.priv.password, word);
            cell.priv.net = true;

            if (!cell.data.on)
            {
                err = CELL_ERR_OFF;
            }
            else if (!cell.data.registered)
            {
                err = CELL_ERR_NETWORK;
            }
            else
            {
                err = cell_go_online();
            }
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Leave the internet. Every connection is closed.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_net_close(void)
{
    cell_err_t err = CELL_ERR_MUTEX;

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(false);

        if (err == CELL_ERR_NONE)
        {
            cell.priv.net = false;

            if (cell.data.online)
            {
                err = cell_module_net_close();
            }

            cell_offline();
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read the module's clock, which the network sets.
 *
 * @param[out] time  The time there.
 * @return CELL_ERR_NONE, CELL_ERR_ERROR when nobody has set the clock yet, or another CELL_ERR_ value.
 */
cell_err_t cell_time_get(cell_time_t *time)
{
    cell_err_t err = CELL_ERR_MUTEX;
    const char *text;

    assert_param(time != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(true);

        if (err == CELL_ERR_NONE)
        {
            err = cell_send("+CCLK:", CELL_ANSWER_MS, "AT+CCLK?");
        }

        if (err == CELL_ERR_NONE)
        {
            /* +CCLK: "26/12/27,14:05:33+14" */
            text = cell_value(cell_find("+CCLK:"), 0U);
            err  = CELL_ERR_ERROR;

            if ((strlen(text) >= 21U) && (text[0] == '"') && (text[3] == '/') && (text[9] == ',') &&
                (cell_two(&text[1]) >= CELL_YEAR_MIN) && (cell_two(&text[1]) < CELL_YEAR_MAX))
            {
                time->year   = 2000U + cell_two(&text[1]);
                time->month  = cell_two(&text[4]);
                time->day    = cell_two(&text[7]);
                time->hour   = cell_two(&text[10]);
                time->minute = cell_two(&text[13]);
                time->second = cell_two(&text[16]);
                time->zone   = (int8_t)cell_two(&text[19]);
                time->zone   = (text[18] == '-') ? (int8_t)-time->zone : time->zone;
                err          = CELL_ERR_NONE;
            }
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Set the module's clock to UTC from a time server, for a network that does not set it.
 *
 * @param[in] server  The server, such as "pool.ntp.org".
 * @return CELL_ERR_NONE, CELL_ERR_NETWORK when not on the internet, or another CELL_ERR_ value.
 */
cell_err_t cell_time_sync(const char *server)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(server != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(true);

        if (err != CELL_ERR_NONE)
        {
            /* As it is. */
        }
        else if (!cell_plain(server))
        {
            err = CELL_ERR_INVALID;
        }
        else if (!cell.data.online)
        {
            err = CELL_ERR_NETWORK;
        }
        else
        {
            err = cell_module_time_sync(server);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send a code such as *100# to the network, and get its text in UTF-8.
 *
 * @param[in]  code    The code, or the number of a choice in the menu that came last.
 * @param[out] answer  The text, with a '\0' at its end.
 * @param[in]  size    The room there. 200 is enough for most, 550 for all.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the network has no text for it, CELL_ERR_SIZE when the
 *         text did not fit, or another CELL_ERR_ value.
 */
cell_err_t cell_ussd(const char *code, char *answer, size_t size)
{
    cell_err_t err = CELL_ERR_MUTEX;
    size_t     len;

    assert_param(code != NULL);
    assert_param(answer != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(true);

        if ((err == CELL_ERR_NONE) &&
            (!cell_plain(code) || ((strlen(code) + 16U) > sizeof(cell.priv.command)) || (size == 0U)))
        {
            err = CELL_ERR_INVALID;
        }

        if (err == CELL_ERR_NONE)
        {
            (void)snprintf(cell.priv.command, sizeof(cell.priv.command), "AT+CUSD=1,\"%s\",15", code);
            err = cell_run(cell.priv.command, NULL, 0U, "+CUSD:", answer, size, CELL_USSD_MS);

            /* A text of several lines is one until its closing quote. */
            while ((err == CELL_ERR_NONE) && cell_ussd_open(answer))
            {
                len = strlen(answer);

                if ((len + 2U) < size)
                {
                    answer[len] = '\n';
                    err = cell_run(NULL, NULL, 0U, "<text>", &answer[len + 1U], size - len - 1U,
                                   CELL_ANSWER_MS);
                }
                else
                {
                    err = CELL_ERR_SIZE;
                }
            }

            if ((err == CELL_ERR_NONE) || (err == CELL_ERR_SIZE))
            {
                err = (cell_ussd_text(answer) == CELL_ERR_NONE) ? err : CELL_ERR_REFUSED;
            }
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send any AT command, and get its answer.
 *
 * @param[in]  command     The command, without its end: "AT+CLVL=80".
 * @param[in]  expect      What ends it: "OK", or a line such as "+CMGS:". Lines that mean it failed come
 *                         after a '|'.
 * @param[out] answer      Where the lines of the answer go, NULL for nowhere.
 * @param[in]  size        The room there.
 * @param[in]  timeout_ms  How long the module may take.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_command(const char *command, const char *expect, char *answer, size_t size,
                        uint32_t timeout_ms)
{
    return cell_command_data(command, NULL, 0U, expect, answer, size, timeout_ms);
}

/*****************************************************************************************************/
/**
 * @brief Send any AT command, bytes once the module asks for them, and get the answer.
 *
 * @param[in]  command     The command, without its end: "AT+HTTPDATA=5,1000".
 * @param[in]  data        The bytes. They go out after a '>', a '@', CONNECT or DOWNLOAD. NULL for none.
 * @param[in]  len         How many.
 * @param[in]  expect      What ends it, as for cell_command().
 * @param[out] answer      Where the lines of the answer go, NULL for nowhere.
 * @param[in]  size        The room there.
 * @param[in]  timeout_ms  How long the module may take for all of it.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_command_data(const char *command, const void *data, uint16_t len, const char *expect,
                             char *answer, size_t size, uint32_t timeout_ms)
{
    cell_err_t err = CELL_ERR_MUTEX;

    assert_param(command != NULL);
    assert_param((data != NULL) || (len == 0U));
    assert_param(expect != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err = cell_begin(true);

        if (err == CELL_ERR_NONE)
        {
            err = cell_run(command, data, len, expect, answer, size, timeout_ms);
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Something changed. Does nothing until you write your own.
 *
 * Comes from cell_process(), and may call every function of the library.
 *
 * @param[in] event  What.
 */
__weak void cell_event_cb(cell_event_t event)
{
    (void)event;
}

/*****************************************************************************************************/
/**
 * @brief A call of the library waits, without an RTOS. Does nothing until you write your own.
 *
 * Do here what cannot wait, for some milliseconds at most. Every function of the library refuses it.
 */
__weak void cell_idle_cb(void)
{
}

/*****************************************************************************************************/
/**
 * @brief See whether a call may use the module now. First thing with the mutex.
 *
 * @param[in] on  true for a call that needs a module that is on.
 * @return CELL_ERR_NONE, or why not.
 */
cell_err_t cell_begin(bool on)
{
    cell_err_t err = CELL_ERR_NONE;

    if (!cell.priv.ready)
    {
        err = CELL_ERR_INVALID;
    }
    else if (cell.priv.idle)
    {
        /* Another call waits further out, in the middle of its command. */
        err = CELL_ERR_BUSY;
    }
    else if (on && !cell.data.on)
    {
        err = CELL_ERR_OFF;
    }
    else
    {
        /* It is free. */
        cell.priv.gone = false;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send a command written as printf() does, with the answer in cell.priv.answer.
 *
 * @param[in] expect      What ends it.
 * @param[in] timeout_ms  How long the module may take.
 * @param[in] format      The command.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_send(const char *expect, uint32_t timeout_ms, const char *format, ...)
{
    cell_err_t err;
    va_list    args;

    va_start(args, format);
    err = cell_talk(NULL, 0U, expect, timeout_ms, format, args);
    va_end(args);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief The same, with bytes that go out once the module asks for them.
 *
 * @param[in] data        The bytes, not in cell.priv.answer.
 * @param[in] len         How many.
 * @param[in] expect      What ends it.
 * @param[in] timeout_ms  How long the module may take.
 * @param[in] format      The command.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_send_data(const void *data, uint16_t len, const char *expect, uint32_t timeout_ms,
                          const char *format, ...)
{
    cell_err_t err;
    va_list    args;

    va_start(args, format);
    err = cell_talk(data, len, expect, timeout_ms, format, args);
    va_end(args);

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send a command, and wait for what is expected.
 *
 * @param[in]  command     The command, NULL to wait only.
 * @param[in]  data        Bytes that go out once the module asks for them, NULL for none.
 * @param[in]  len         How many.
 * @param[in]  expect      What ends it.
 * @param[out] answer      Where the lines go, NULL for nowhere.
 * @param[in]  size        The room there.
 * @param[in]  timeout_ms  How long the module may take.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_run(const char *command, const void *data, uint16_t len, const char *expect,
                    char *answer, size_t size, uint32_t timeout_ms)
{
    atc_err_t  state = ATC_ERR_BUSY;
    cell_err_t err   = CELL_ERR_OFF;
    const char *text;

    /* A call that sends many commands may go on with the next one after the module went off. */
    if (!cell.priv.gone)
    {
        state = (data == NULL)
                    ? atc_command_nb(&cell.priv.atc, command, expect, answer, size, timeout_ms)
                    : atc_command_data_nb(&cell.priv.atc, command, data, len, expect, answer, size,
                                          timeout_ms);
        err   = (cell_err_t)state;
    }

    if (state == ATC_ERR_NONE)
    {
        do
        {
            cell_rest();
            state = atc_process(&cell.priv.atc);
        }
        while ((state == ATC_ERR_BUSY) && !(cell.priv.down && cell.data.on));

        err = (cell_err_t)state;

        if (state == ATC_ERR_BUSY)
        {
            /* It goes off, and the answer never comes. The user may have to know that at once. */
            (void)cell_listen();
            cell_lost();
            cell.priv.gone = true;
            err            = CELL_ERR_OFF;
        }
    }

    if (err == CELL_ERR_ERROR)
    {
        /* +CME ERROR: 10 and +CMS ERROR: 321 have a number, the others do not. */
        text            = (answer != NULL) ? strstr(answer, "ERROR: ") : NULL;
        cell.data.error = (text != NULL) ? (uint16_t)cell_int(text, 0U) : 0U;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Let others run for a moment.
 */
void cell_rest(void)
{
    osal_pause();

#if (OSAL_RTOS == OSAL_RTOS_NONE)
    /* Not when the user calls the library from there: that call may wait too. */
    if (!cell.priv.idle)
    {
        cell.priv.idle = true;
        cell_idle_cb();
        cell.priv.idle = false;
    }
#endif
}

/*****************************************************************************************************/
/**
 * @brief Let others run for some time.
 *
 * @param[in] ms  How long, in milliseconds.
 */
void cell_wait(uint32_t ms)
{
    uint32_t start = HAL_GetTick();

    while (!cell_over(start, ms))
    {
        cell_rest();
    }
}

/*****************************************************************************************************/
/**
 * @brief See whether a time is over.
 *
 * @param[in] start  HAL_GetTick() when it began.
 * @param[in] ms     How long it is.
 * @return true when it is.
 */
bool cell_over(uint32_t start, uint32_t ms)
{
    return (HAL_GetTick() - start) >= ms;
}

/*****************************************************************************************************/
/**
 * @brief See whether a text can stand between the quotes of a command.
 *
 * @param[in] text  The text.
 * @return true when it can: a quote would end it, and a line end would begin another command.
 */
bool cell_plain(const char *text)
{
    const char *next  = text;
    bool       plain = true;

    while ((*next != '\0') && plain)
    {
        plain = ((uint8_t)*next >= 0x20U) && (*next != '"');
        next++;
    }

    return plain;
}

/*****************************************************************************************************/
/**
 * @brief Find a line of the last answer by its beginning.
 *
 * @param[in] name  How it begins.
 * @return The line, or an empty text when there is none.
 */
const char *cell_find(const char *name)
{
    const char *line = strstr(cell.priv.answer, name);

    return (line != NULL) ? line : "";
}

/*****************************************************************************************************/
/**
 * @brief Find a value in a line: behind the name and its colon, between commas.
 *
 * @param[in] line   The line.
 * @param[in] index  Which value, 0 for the first.
 * @return Where it begins, or an empty text when there is none.
 */
const char *cell_value(const char *line, uint32_t index)
{
    const char *next = &line[strcspn(line, ":\n")];
    uint32_t   left  = index;

    /* A line without a name, as AT+CGMM has, is a value itself. */
    next = (*next == ':') ? &next[1] : line;

    while ((left > 0U) && (*next != '\0') && (*next != '\n'))
    {
        left -= (*next == ',') ? 1U : 0U;
        next++;
    }

    next += strspn(next, " ");

    return next;
}

/*****************************************************************************************************/
/**
 * @brief Read a number out of a line.
 *
 * @param[in] line   A line, such as +CREG: 1,5
 * @param[in] index  Which value, 0 for the first.
 * @return The number, 0 when there is none.
 */
int32_t cell_int(const char *line, uint32_t index)
{
    const char *text = cell_value(line, index);
    bool       minus = (*text == '-');
    int32_t    number;

    text  += minus ? 1 : 0;
    number = (int32_t)cell_number(&text, 10U);

    return minus ? -number : number;
}

/*****************************************************************************************************/
/**
 * @brief Copy a value out of a line, without its quotes.
 *
 * @param[in]  line   A line, such as +COPS: 0,0,"IR-MCI",7
 * @param[in]  index  Which value, 0 for the first.
 * @param[out] out    Where it goes, with a '\0' at its end.
 * @param[in]  size   The room there.
 */
void cell_text(const char *line, uint32_t index, char *out, size_t size)
{
    const char *text  = cell_value(line, index);
    bool       quoted = (*text == '"');
    size_t     len;

    text += quoted ? 1 : 0;
    len   = strcspn(text, quoted ? "\"\n" : ",\n");
    len   = (len < size) ? len : (size - 1U);

    memcpy(out, text, len);
    out[len] = '\0';
}

/*****************************************************************************************************/
/**
 * @brief Read a number, and go behind it. Spaces in front are skipped.
 *
 * @param[in,out] text  Where it begins, then what is behind it. Not moved when there is none.
 * @param[in]     base  10 or 16.
 * @return The number, 0 when there is none.
 */
uint32_t cell_number(const char **text, uint32_t base)
{
    /* Not strtoul(), which brings 400 bytes of RAM into the build. */
    const char *next  = &(*text)[strspn(*text, " ")];
    uint32_t   number = 0U;

    while (cell_digit(*next) < base)
    {
        number = (number * base) + cell_digit(*next);
        next++;
        *text = next;
    }

    return number;
}

/*****************************************************************************************************/
/**
 * @brief Read two hexadecimal digits.
 *
 * @param[in] text  The digits.
 * @return The byte.
 */
uint8_t cell_hex(const char *text)
{
    return (uint8_t)((cell_digit(text[0]) << 4) | (cell_digit(text[1]) & 0x0FU));
}

/*****************************************************************************************************/
/**
 * @brief Add a character to a text in UTF-8.
 *
 * @param[in,out] out   The text.
 * @param[in]     size  The room there.
 * @param[in,out] len   Its length.
 * @param[in]     code  The character's number in Unicode.
 * @return true when it fitted. A character never goes in by half.
 */
bool cell_utf8(char *out, size_t size, size_t *len, uint32_t code)
{
    char   *next = &out[*len];
    size_t need  = (code < 0x80U) ? 1U : (code < 0x800U) ? 2U : (code < 0x10000U) ? 3U : 4U;
    bool   fits  = ((*len + need) < size);
    size_t i;

    if (fits)
    {
        if (need == 1U)
        {
            next[0] = (char)code;
        }
        else
        {
            /* As many ones in front as there are bytes, then six bits in each of the others. */
            next[0] = (char)((0xF00U >> need) | (code >> (6U * (need - 1U))));

            for (i = 1U; i < need; i++)
            {
                next[i] = (char)(0x80U | ((code >> (6U * (need - 1U - i))) & 0x3FU));
            }
        }

        next[need] = '\0';
        *len      += need;
    }

    return fits;
}

/*****************************************************************************************************/
/**
 * @brief Add characters that came as UCS2 in hexadecimal digits, four for each.
 *
 * @param[in,out] out    The text. It may lie over the digits, if it does not begin behind them: a
 *                       character never takes more bytes than it had digits.
 * @param[in]     size   The room there.
 * @param[in,out] len    Its length.
 * @param[in]     hex    The digits.
 * @param[in]     count  How many characters.
 * @return true when all of them fitted.
 */
bool cell_ucs2(char *out, size_t size, size_t *len, const char *hex, size_t count)
{
    const char *next = hex;
    uint32_t   high  = 0U;
    bool       fits  = true;
    uint32_t   code;
    size_t     i;

    for (i = 0U; (i < count) && fits; i++)
    {
        code  = ((uint32_t)cell_hex(next) << 8) | cell_hex(&next[2]);
        next += 4;

        if ((code & 0xFC00U) == 0xD800U)
        {
            /* The first half of a character beyond the first 65536, such as an emoji. */
            high = code;
        }
        else
        {
            if ((high != 0U) && ((code & 0xFC00U) == 0xDC00U))
            {
                code = 0x10000U + ((high & 0x3FFU) << 10) + (code & 0x3FFU);
            }

            high = 0U;
            fits = cell_utf8(out, size, len, code);
        }
    }

    return fits;
}

/*****************************************************************************************************/
/**
 * @brief See whether a text can be the name of a file. The folder is not part of it.
 *
 * @param[in] name  The name.
 * @return true for 1 to CELL_NAME_MAX characters that every module takes.
 */
bool cell_is_name(const char *name)
{
    const char *next = name;
    bool       good;

    while (((*next >= 'a') && (*next <= 'z')) || ((*next >= 'A') && (*next <= 'Z')) ||
           ((*next >= '0') && (*next <= '9')) || (*next == '.') || (*next == '_') || (*next == '-'))
    {
        next++;
    }

    good = (*next == '\0') && (next != name) && ((size_t)(next - name) <= CELL_NAME_MAX);

#if (CELL_USE_BT_FILE != 0)
    /* One that came over Bluetooth has the name the phone gave it. A comma would end it in a command. */
    if (strncmp(name, CELL_BT_FOLDER, strlen(CELL_BT_FOLDER)) == 0)
    {
        next = &name[strlen(CELL_BT_FOLDER)];
        good = (*next != '\0') && (strlen(name) < CELL_BT_FILE_SIZE) && cell_plain(next) &&
               (strpbrk(next, ",:/\\") == NULL);
    }
#endif

    return good;
}

#if (CELL_USE_CALL != 0) || (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief See how a call goes, and whom it is with, in the list the module has just answered with.
 *
 * @param[in]     name    How its lines begin.
 * @param[in,out] number  Whom it is with, CELL_NUMBER_SIZE bytes. As it was when there is no call.
 * @return How it goes, CELL_CALL_NONE for none.
 */
cell_call_t cell_call_read(const char *name, char *number)
{
    const char  *line  = cell_find(name);
    const char  *found = NULL;
    int32_t     state  = -1;
    cell_call_t call   = CELL_CALL_NONE;

    /* +CLCC: 1,1,4,0,0,"+10000000000",145 has the state third and the kind fourth. A 4G module lists its
       internet too, as another kind. A 0 alone is no call. */
    while (*line != '\0')
    {
        if ((cell_int(line, 0U) > 0) && (cell_int(line, 3U) == 0) &&
            ((found == NULL) || (cell_int(line, 2U) < state)))
        {
            /* The one being talked to comes before one that waits. */
            found = line;
            state = cell_int(line, 2U);
        }

        line = &line[strcspn(line, "\n")];
        line = &line[strspn(line, "\n")];
    }

    if (found != NULL)
    {
        cell_text(found, 5U, number, CELL_NUMBER_SIZE);
        call = cell_call_state(state);
    }

    return call;
}
#endif

/*****************************************************************************************************/
/**
 * @brief Take what only one call may have at a time, if it is free.
 *
 * @param[in,out] taken  Whether somebody has it. The one who got it sets it to false in the end.
 * @return true for the one who has it now.
 */
bool cell_claim(bool *taken)
{
    uint32_t state = osal_critical_enter();
    bool     mine  = !*taken;

    *taken = true;
    osal_critical_exit(state);

    return mine;
}

/*****************************************************************************************************/
/**
 * @brief Say where raw bytes go from now on.
 *
 * @param[out] data  Where, NULL for nowhere.
 * @param[in]  size  The room there.
 */
void cell_sink(void *data, uint16_t size)
{
    cell.priv.sink      = data;
    cell.priv.sink_size = (data != NULL) ? size : 0U;
    cell.priv.sink_len  = 0U;
}

/*****************************************************************************************************/
/**
 * @brief Event: raw bytes. What has no room is dropped, as bytes that come too late do.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The bytes.
 */
void cell_on_data(atc_t *handle, const atc_message_t *message)
{
    uint16_t used = cell.priv.sink_len;
    uint16_t len;

    (void)handle;

    if (used < cell.priv.sink_size)
    {
        len = cell.priv.sink_size - used;
        len = (message->len < len) ? message->len : len;

        memcpy(&cell.priv.sink[used], message->data, len);
        cell.priv.sink_len = used + len;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: something changed, and has to be asked for. No handler may do that itself.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line.
 */
void cell_on_check(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell.priv.check = true;
}

/*****************************************************************************************************/
/**
 * @brief Event: the module goes off.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line.
 */
void cell_on_down(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell.priv.down = true;
}

/*****************************************************************************************************/
/**
 * @brief Event: the internet is gone.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line.
 */
void cell_on_offline(atc_t *handle, const atc_message_t *message)
{
    (void)handle;
    (void)message;

    cell_offline();
}

/*****************************************************************************************************/
/**
 * @brief Turn a line with a reason in it into what a call returns.
 *
 * @param[in] err    How the command went.
 * @param[in] name   How the line begins.
 * @param[in] index  Which value is the reason. 0 is none.
 * @return err, or CELL_ERR_REFUSED with the reason in cell.data.error.
 */
cell_err_t cell_reason(cell_err_t err, const char *name, uint32_t index)
{
    bool    said   = (err == CELL_ERR_NONE) || (err == CELL_ERR_ERROR);
    int32_t reason = said ? cell_int(cell_find(name), index) : 0;

    if (reason != 0)
    {
        cell.data.error = (uint16_t)reason;
    }

    return (reason != 0) ? CELL_ERR_REFUSED : err;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Begin to receive, with no command under way.
 *
 * @return CELL_ERR_NONE, or why it does not.
 */
static cell_err_t cell_listen(void)
{
    cell_err_t err = (cell_err_t)atc_init(&cell.priv.atc, &CELL_UART, cell_memory,
                                          (uint16_t)sizeof(cell_memory));

    if (err == CELL_ERR_NONE)
    {
        atc_set_events(&cell.priv.atc, cell_module_events);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Turn the module on, if it is not, and set it up.
 *
 * @param[in] ms  How long it may take to come on.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_start(uint32_t ms)
{
    cell_err_t err;

    cell_lost();
    err = cell_power_up(ms);

    if (err == CELL_ERR_NONE)
    {
        /* No echo, and errors with a number. */
        (void)cell_send("OK", CELL_ANSWER_MS, "ATE0");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CMEE=1");
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CSCS=\"IRA\"");

        /* A line whenever the network changes. It is also how a restart shows. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CREG=%d", CELL_CREG_SET);
#if (CELL_LTE != 0)
        (void)cell_send("OK", CELL_ANSWER_MS, "AT+CEREG=%d", CELL_CREG_SET);
#endif
    }

    if (err == CELL_ERR_NONE)
    {
        cell.priv.down   = false;
        cell.priv.missed = 0U;
        cell.data.on     = true;

        cell_module_setup();
        err = cell_sim();

        cell_ask_info(cell.info.model, sizeof(cell.info.model), "AT+CGMM");
        cell_ask_info(cell.info.version, sizeof(cell.info.version), "AT+CGMR");
        cell_ask_info(cell.info.imei, sizeof(cell.info.imei), "AT+CGSN");
        cell_ask_info(cell.info.imsi, sizeof(cell.info.imsi), "AT+CIMI");
    }

#if (CELL_USE_SMS != 0)
    if (err == CELL_ERR_NONE)
    {
        err = cell_sms_setup();
    }
#endif

    /* It may have gone off again meanwhile. */
    if ((err == CELL_ERR_NONE) && !cell.data.on)
    {
        err = CELL_ERR_OFF;
    }

    /* What comes next begins at once: the network, and the internet after it. */
    cell.priv.check     = cell.data.on;
    cell.priv.net_tried = HAL_GetTick() - CELL_RETRY_MS;

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give the module its power, and wait until it answers.
 *
 * @param[in] ms  How long.
 * @return CELL_ERR_NONE, or CELL_ERR_OFF when it does not.
 */
static cell_err_t cell_power_up(uint32_t ms)
{
    /* Whatever ran is over. */
    cell_err_t err = cell_listen();

    if (err == CELL_ERR_NONE)
    {
        /* It may be on already, and then the key would turn it off. */
        err = cell_ask(CELL_ALIVE_MS);

        if (err != CELL_ERR_NONE)
        {
#if (CELL_POWER == CELL_POWER_KEY)
            cell_press(CELL_PRESS_ON_MS);
#elif (CELL_POWER == CELL_POWER_SWITCH)
            /* Off first, for one that hangs. */
            cell_power_pin(false);
            cell_wait(CELL_SWITCH_MS);
            cell_power_pin(true);
#endif
            err = cell_ask(ms);

#if (CELL_POWER == CELL_POWER_KEY)
            if (err != CELL_ERR_NONE)
            {
                /* It may be on and hang, and then so short a press does nothing. A long one turns it
                   off, and the next try turns it on. */
                cell_press(CELL_PRESS_OFF_MS);
            }
#endif
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Ask the module until it answers.
 *
 * @param[in] ms  How long.
 * @return CELL_ERR_NONE, or CELL_ERR_OFF when it does not.
 */
static cell_err_t cell_ask(uint32_t ms)
{
    uint32_t   start = HAL_GetTick();
    cell_err_t err;

    do
    {
        /* One that finds the baud rate by itself needs some of them. */
        err = cell_send("OK", CELL_ASK_MS, "AT");
        cell_rest();
    }
    while ((err != CELL_ERR_NONE) && !cell_over(start, ms));

    return (err == CELL_ERR_NONE) ? CELL_ERR_NONE : CELL_ERR_OFF;
}

#if (CELL_POWER != CELL_POWER_SELF)
/*****************************************************************************************************/
/**
 * @brief Press the key or switch the supply on, or the opposite.
 *
 * @param[in] on  true for CELL_POWER_LEVEL.
 */
static void cell_power_pin(bool on)
{
    GPIO_PinState off = (CELL_POWER_LEVEL == GPIO_PIN_SET) ? GPIO_PIN_RESET : GPIO_PIN_SET;

    HAL_GPIO_WritePin(CELL_POWER_PORT, CELL_POWER_PIN, on ? CELL_POWER_LEVEL : off);
}
#endif

#if (CELL_POWER == CELL_POWER_KEY)
/*****************************************************************************************************/
/**
 * @brief Press the key for some time.
 *
 * @param[in] ms  How long.
 */
static void cell_press(uint32_t ms)
{
    cell_power_pin(true);
    cell_wait(ms);
    cell_power_pin(false);
}
#endif

/*****************************************************************************************************/
/**
 * @brief Wait until the SIM card can be used, and give it its PIN.
 *
 * @return CELL_ERR_NONE, CELL_ERR_SIM, CELL_ERR_PIN, or another CELL_ERR_ value.
 */
static cell_err_t cell_sim(void)
{
    uint32_t   start   = HAL_GetTick();
    bool       entered = false;
    cell_err_t err;

    do
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CPIN?");

        if (err == CELL_ERR_ERROR)
        {
            /* Right after a start a card may not be found yet. */
            err = CELL_ERR_SIM;
        }
        else if (err != CELL_ERR_NONE)
        {
            /* The module has a trouble of its own. */
        }
        else if (strstr(cell.priv.answer, "READY") != NULL)
        {
            /* It can. */
        }
        else if (entered)
        {
            /* The card thinks about it. The PIN once more would be a second try. */
            err = CELL_ERR_SIM;
        }
        else if (strstr(cell.priv.answer, "SIM PIN") != NULL)
        {
            err     = cell_pin();
            entered = true;
        }
        else
        {
            /* A PUK, which only a person should enter. */
            err = CELL_ERR_PIN;
        }

        if (err == CELL_ERR_SIM)
        {
            cell_wait(CELL_ASK_MS);
        }
    }
    while ((err == CELL_ERR_SIM) && !cell_over(start, CELL_SIM_MS));

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Give the SIM card its PIN, once.
 *
 * @return CELL_ERR_SIM when it took it and is to be asked again, or CELL_ERR_PIN.
 */
static cell_err_t cell_pin(void)
{
    cell_err_t err = CELL_ERR_PIN;

    /* The third wrong one locks the card. So one that was refused is not tried again, however often
       the module restarts, until the user gives another. */
    if ((cell.priv.pin[0] != '\0') && !cell.priv.pin_refused)
    {
        if (cell_send("OK", CELL_ANSWER_MS, "AT+CPIN=\"%s\"", cell.priv.pin) == CELL_ERR_NONE)
        {
            err = CELL_ERR_SIM;
        }
        else
        {
            cell.priv.pin_refused = true;
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Ask for one of the texts in cell.info.
 *
 * @param[out] out      Where it goes. Empty when there is none.
 * @param[in]  size     The room there.
 * @param[in]  command  The command.
 */
static void cell_ask_info(char *out, size_t size, const char *command)
{
    out[0] = '\0';

    if (cell_send("OK", CELL_ANSWER_MS, "%s", command) == CELL_ERR_NONE)
    {
        cell_text(cell.priv.answer, 0U, out, size);
    }
}

/*****************************************************************************************************/
/**
 * @brief Go on the internet with what cell_net_open() was given.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_go_online(void)
{
    cell_err_t err;

    /* It leaves the internet first, if it is there. */
    cell_offline();
    err = cell_module_net_open();

    if (err == CELL_ERR_NONE)
    {
        err = cell_module_net_address();
    }

    cell.data.online    = (err == CELL_ERR_NONE);
    cell.priv.net_tried = HAL_GetTick();

#if (CELL_USE_TCP != 0)
    if (cell.data.online && (cell.priv.listen != 0U))
    {
        /* Clients can come again. At once, as a SIM800 does so before its first connection only. When it
           fails, cell_tcp_accept() tries again. */
        (void)cell_tcp_serve();
    }
#endif

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Take note that the internet is gone, and every connection with it.
 */
static void cell_offline(void)
{
    cell.data.online     = false;
    cell.data.address[0] = '\0';

#if (CELL_USE_TCP != 0)
    cell_tcp_drop();
#endif
}

/*****************************************************************************************************/
/**
 * @brief Take note that the module is off, or has to be set up anew.
 */
static void cell_lost(void)
{
    cell_offline();

    cell.data.on         = false;
    cell.data.registered = false;
    cell.data.roaming    = false;
    cell.data.signal     = 0U;
    cell.data.network[0] = '\0';
    cell.priv.down       = false;
    cell.priv.check      = false;
    cell.priv.tried      = HAL_GetTick();

#if (CELL_USE_SMS != 0)
    /* They lie on the SIM card, and are found again. */
    memset(cell.priv.sms_parts, 0, sizeof(cell.priv.sms_parts));
#endif
#if (CELL_USE_CALL != 0)
    cell.data.call = CELL_CALL_NONE;
    cell.priv.ring = false;
#endif
#if (CELL_USE_AUDIO != 0)
    cell.priv.recording = false;
    cell.priv.playing   = false;
#endif
#if (CELL_USE_BT != 0)
    cell_bt_drop();
#endif
#if (CELL_USE_BLE != 0)
    cell_ble_drop();
#endif
}

/*****************************************************************************************************/
/**
 * @brief Read what came, and do what is due.
 */
static void cell_watch(void)
{
    (void)atc_process(&cell.priv.atc);

    if (cell.data.on && cell.priv.down)
    {
        /* Told at once, as it may take your power with it. */
        cell_lost();
    }
    else if (cell.data.on)
    {
        if (cell.priv.check || cell_over(cell.priv.checked, CELL_CHECK_MS))
        {
            cell_check();
        }

#if (CELL_AUTO_ON != 0)
        if (cell.priv.net && cell.data.registered && !cell.data.online &&
            cell_over(cell.priv.net_tried, CELL_RETRY_MS))
        {
            (void)cell_go_online();
        }
#endif
#if (CELL_USE_CALL != 0)
        cell_call_watch();
#endif
#if (CELL_USE_SMS != 0)
        cell_sms_watch();
#endif
#if (CELL_USE_BT != 0)
        cell_bt_watch();
#endif
#if (CELL_USE_BLE != 0)
        cell_ble_watch();
#endif
    }
    else
    {
#if (CELL_AUTO_ON != 0)
        /* Now and then, and at once when it says something. */
        if (cell.priv.wanted && (cell.priv.check || cell_over(cell.priv.tried, CELL_RETRY_MS)) &&
            (cell_start(CELL_AGAIN_MS) != CELL_ERR_NONE))
        {
            /* Also for one whose SIM card was not ready: all of it is tried again. */
            cell_lost();
        }
#endif
    }
}

/*****************************************************************************************************/
/**
 * @brief Look whether the module is there, still set up, and in a network.
 */
static void cell_check(void)
{
    bool       registered = false;
    bool       roaming    = false;
    cell_err_t err        = cell_send("OK", CELL_LOOK_MS, "AT+CREG?");
    int32_t    signal     = 0;

    if ((err == CELL_ERR_NONE) && (*cell_find("+CREG:") == '\0'))
    {
        /* That was the OK of a command that nobody waits for any more. The right one is still to come,
           and must not be taken for that of the next command. */
        cell_wait(CELL_ASK_MS);
        err = CELL_ERR_TIMEOUT;
    }

    cell.priv.check   = false;
    cell.priv.checked = HAL_GetTick();

    if ((err == CELL_ERR_TIMEOUT) || (err == CELL_ERR_UART))
    {
        /* Once is no proof. Asked again in the next pass. */
        cell.priv.check = true;
        cell.priv.missed++;

        if (cell.priv.missed >= CELL_MISSED_MAX)
        {
            cell_lost();
        }
    }
    else if ((err == CELL_ERR_NONE) && (cell_int(cell_answered("+CREG:"), 0U) != CELL_CREG_SET))
    {
        /* It has restarted, and all that was set is gone. */
        cell_lost();
        cell.priv.check = true;
    }
    else if ((err == CELL_ERR_NONE) || (err == CELL_ERR_ERROR))
    {
        cell.priv.missed = 0U;
        registered       = cell_has_network("+CREG:", &roaming);

#if (CELL_LTE != 0)
        /* A 4G network may give no calls, and is told of here only. */
        if (!registered && (cell_send("OK", CELL_LOOK_MS, "AT+CEREG?") == CELL_ERR_NONE))
        {
            registered = cell_has_network("+CEREG:", &roaming);
        }
#endif

        if (cell_send("OK", CELL_LOOK_MS, "AT+CSQ") == CELL_ERR_NONE)
        {
            signal = cell_int(cell_find("+CSQ:"), 0U);
        }

        /* 0 to 31, and 99 for none. */
        cell.data.signal = ((signal > 0) && (signal <= 31)) ? (uint8_t)((signal * 100) / 31) : 0U;

        if (registered && !cell.data.registered)
        {
            cell.data.network[0] = '\0';

            if (cell_send("OK", CELL_ANSWER_MS, "AT+COPS?") == CELL_ERR_NONE)
            {
                cell_text(cell_find("+COPS:"), 2U, cell.data.network, sizeof(cell.data.network));
            }
        }

        /* Not every loss of it has a line of its own. */
        if (cell.data.online && (cell_module_net_address() == CELL_ERR_ERROR))
        {
            cell_offline();
        }

        /* It may have gone off meanwhile. */
        cell.data.registered = registered && cell.data.on;
        cell.data.roaming    = roaming && cell.data.on;
    }
    else
    {
        /* Bytes were lost, or it goes off. The next look tells more. */
    }
}

/*****************************************************************************************************/
/**
 * @brief Find the line with two numbers, which answers a question. One that came by itself has one.
 *
 * @param[in] name  How it begins.
 * @return The line, or an empty text when there is none.
 */
static const char *cell_answered(const char *name)
{
    const char *line = cell_find(name);
    const char *next = strstr(line, "\n+");

    if ((next != NULL) && (line[strcspn(line, ",\n")] != ','))
    {
        line = &next[1];
    }

    return line;
}

/*****************************************************************************************************/
/**
 * @brief See whether the last answer says that a network has the module.
 *
 * @param[in]  name     The line that says it.
 * @param[out] roaming  Whether that network is another than its own.
 * @return true when it does.
 */
static bool cell_has_network(const char *name, bool *roaming)
{
    int32_t stat = cell_int(cell_answered(name), 1U);

    *roaming = (stat == CELL_CREG_ROAMING);

    return (stat == CELL_CREG_HOME) || *roaming;
}

/*****************************************************************************************************/
/**
 * @brief Tell the user what changed since the last time.
 */
static void cell_tell(void)
{
    /* What ends, from the inside out. Then what begins, from the outside in. */
#if (CELL_USE_BLE != 0)
    cell_tell_link(&cell.priv.told_ble, cell.data.ble, false, CELL_EVENT_BLE_CLOSED);
#endif
#if (CELL_USE_BT_MUSIC != 0)
    cell_tell_link(&cell.priv.told_bt_music, cell.data.bt_music, false, CELL_EVENT_MUSIC_CLOSED);
#endif
#if (CELL_USE_BT_PHONE != 0)
    cell_tell_link(&cell.priv.told_bt_headset, cell.data.bt_headset, false, CELL_EVENT_HEADSET_CLOSED);
    cell_tell_link(&cell.priv.told_bt_phone, cell.data.bt_phone, false, CELL_EVENT_PHONE_CLOSED);
#endif
#if (CELL_USE_BT != 0)
    cell_tell_link(&cell.priv.told_bt, cell.data.bt, false, CELL_EVENT_BT_CLOSED);
#endif

    if (cell.priv.told_online && !cell.data.online)
    {
        cell.priv.told_online = false;
        cell_event_cb(CELL_EVENT_OFFLINE);
    }

    if (cell.priv.told_registered && !cell.data.registered)
    {
        cell.priv.told_registered = false;
        cell_event_cb(CELL_EVENT_UNREGISTERED);
    }

    if (cell.priv.told_on != cell.data.on)
    {
        cell.priv.told_on = !cell.priv.told_on;
        cell_event_cb(cell.priv.told_on ? CELL_EVENT_ON : CELL_EVENT_OFF);
    }

    if (!cell.priv.told_registered && cell.data.registered)
    {
        cell.priv.told_registered = true;
        cell_event_cb(CELL_EVENT_REGISTERED);
    }

    if (!cell.priv.told_online && cell.data.online)
    {
        cell.priv.told_online = true;
        cell_event_cb(CELL_EVENT_ONLINE);
    }

#if (CELL_USE_AUDIO != 0)
    if (cell.priv.played)
    {
        cell.priv.played = false;
        cell_event_cb(CELL_EVENT_PLAYED);
    }
#endif

#if (CELL_USE_BT != 0)
    cell_tell_link(&cell.priv.told_bt, cell.data.bt, true, CELL_EVENT_BT_CONNECTED);
#endif
#if (CELL_USE_BT_PHONE != 0)
    cell_tell_link(&cell.priv.told_bt_phone, cell.data.bt_phone, true, CELL_EVENT_PHONE_CONNECTED);
    cell_tell_link(&cell.priv.told_bt_headset, cell.data.bt_headset, true, CELL_EVENT_HEADSET_CONNECTED);
#endif
#if (CELL_USE_BT_MUSIC != 0)
    cell_tell_link(&cell.priv.told_bt_music, cell.data.bt_music, true, CELL_EVENT_MUSIC_CONNECTED);
#endif
#if (CELL_USE_BLE != 0)
    cell_tell_link(&cell.priv.told_ble, cell.data.ble, true, CELL_EVENT_BLE_CONNECTED);
#endif
}

#if (CELL_USE_BT != 0) || (CELL_USE_BLE != 0)
/*****************************************************************************************************/
/**
 * @brief Tell the user of a Bluetooth connection that has begun, or of one that is over.
 *
 * @param[in,out] told    Whether the user takes it for there.
 * @param[in]     now     Whether it is.
 * @param[in]     begins  true to tell of a beginning, false to tell of an end.
 * @param[in]     event   What to say.
 */
static void cell_tell_link(bool *told, bool now, bool begins, cell_event_t event)
{
    if ((*told != now) && (now == begins))
    {
        *told = now;
        cell_event_cb(event);
    }
}
#endif

#if (CELL_USE_CALL != 0) || (CELL_USE_BT_PHONE != 0)
/*****************************************************************************************************/
/**
 * @brief Say how a call goes, from the number the module has for it.
 *
 * @param[in] state  The number.
 * @return How it goes.
 */
static cell_call_t cell_call_state(int32_t state)
{
    cell_call_t call;

    switch (state)
    {
        case 0:
            call = CELL_CALL_ACTIVE;
            break;

        case 1:
            call = CELL_CALL_HELD;
            break;

        case 2:
            call = CELL_CALL_DIALING;
            break;

        case 3:
            call = CELL_CALL_RINGING;
            break;

        default:
            /* 4 comes in, and 5 waits behind another one. */
            call = CELL_CALL_INCOMING;
            break;
    }

    return call;
}
#endif

/*****************************************************************************************************/
/**
 * @brief Put a command together, and send it.
 *
 * @param[in] data        Bytes that go out once the module asks for them, NULL for none.
 * @param[in] len         How many.
 * @param[in] expect      What ends it.
 * @param[in] timeout_ms  How long the module may take.
 * @param[in] format      The command.
 * @param[in] args        What goes into it.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_talk(const void *data, uint16_t len, const char *expect, uint32_t timeout_ms,
                            const char *format, va_list args)
{
    cell_err_t err    = CELL_ERR_INVALID;
    int        length = vsnprintf(cell.priv.command, sizeof(cell.priv.command), format, args);

    /* Half a command could mean something else. */
    if ((length > 0) && ((size_t)length < sizeof(cell.priv.command)))
    {
        err = cell_run(cell.priv.command, data, len, expect, cell.priv.answer, sizeof(cell.priv.answer),
                       timeout_ms);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read one digit, decimal or hexadecimal.
 *
 * @param[in] c  The digit.
 * @return 0 to 15, or UINT32_MAX for another character.
 */
static uint32_t cell_digit(char c)
{
    char     letter = (char)(c | 0x20);
    uint32_t digit  = UINT32_MAX;

    if ((c >= '0') && (c <= '9'))
    {
        digit = (uint32_t)(c - '0');
    }
    else if ((letter >= 'a') && (letter <= 'f'))
    {
        digit = 10U + (uint32_t)(letter - 'a');
    }
    else
    {
        /* None. */
    }

    return digit;
}

/*****************************************************************************************************/
/**
 * @brief Read two decimal digits.
 *
 * @param[in] text  The digits.
 * @return The number.
 */
static uint8_t cell_two(const char *text)
{
    return (uint8_t)(((text[0] - '0') * 10) + (text[1] - '0'));
}

/*****************************************************************************************************/
/**
 * @brief See whether the text of a code goes on in the next line.
 *
 * @param[in] answer  What came so far.
 * @return true when its closing quote is not there yet.
 */
static bool cell_ussd_open(const char *answer)
{
    const char *next = strstr(answer, "+CUSD:");
    const char *last = strrchr(answer, '"');

    next = (next != NULL) ? strchr(next, '"') : NULL;

    /* A quote inside the text is not the last one, and has no comma or end behind it. */
    return (next != NULL) &&
           ((last == next) || ((last[1] != ',') && (last[1] != '\0')));
}

/*****************************************************************************************************/
/**
 * @brief Make the text out of the answer to a code.
 *
 * @param[in,out] answer  The answer, then the text.
 * @return CELL_ERR_NONE, or CELL_ERR_REFUSED when there is no text in it.
 */
static cell_err_t cell_ussd_text(char *answer)
{
    cell_err_t err   = CELL_ERR_REFUSED;
    char       *line = strstr(answer, "+CUSD:");
    char       *text = (line != NULL) ? strchr(line, '"') : NULL;
    char       *end  = (text != NULL) ? strrchr(&text[1], '"') : NULL;
    size_t     len   = 0U;
    int32_t    scheme;
    size_t     size;

    if (text != NULL)
    {
        /* One that was cut has no end. */
        scheme = ((end != NULL) && (end[1] == ',')) ? cell_int(&end[2], 0U) : 0;
        size   = (end != NULL) ? (size_t)(end - &text[1]) : strlen(&text[1]);

        memmove(answer, &text[1], size);
        answer[size] = '\0';
        err          = CELL_ERR_NONE;

        /* UCS2, the only one whose characters come as digits. */
        if (((scheme & 0x8C) == 0x08) || (scheme == 0x11))
        {
            (void)cell_ucs2(answer, size + 1U, &len, answer, size / 4U);
            answer[len] = '\0';
        }
    }

    return err;
}
