/**
 * @file        cell_mqtt.c
 * @brief       MQTT 3.1.1, over the connections of cell_tcp.c. So it is the same on every module.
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
#include <string.h>

#if (CELL_USE_MQTT != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The kinds of packets, as the first byte of one has them. */
#define CELL_MQTT_CONNECT       0x10U
#define CELL_MQTT_CONNACK       0x20U
#define CELL_MQTT_PUBLISH       0x30U
#define CELL_MQTT_PUBACK        0x40U
#define CELL_MQTT_SUBSCRIBE     0x82U
#define CELL_MQTT_SUBACK        0x90U
#define CELL_MQTT_UNSUBSCRIBE   0xA2U
#define CELL_MQTT_UNSUBACK      0xB0U
#define CELL_MQTT_PINGREQ       0xC0U
#define CELL_MQTT_PINGRESP      0xD0U
#define CELL_MQTT_DISCONNECT    0xE0U
#define CELL_MQTT_KIND          0xF0U

/* The other bits of a message. */
#define CELL_MQTT_RETAIN        0x01U
#define CELL_MQTT_QOS_1         0x02U
#define CELL_MQTT_QOS           0x06U

/* What a connection asks for. */
#define CELL_MQTT_CLEAN         0x02U
#define CELL_MQTT_WILL          0x04U
#define CELL_MQTT_WILL_QOS_1    0x08U
#define CELL_MQTT_WILL_RETAIN   0x20U
#define CELL_MQTT_PASSWORD      0x40U
#define CELL_MQTT_USER          0x80U

/* The answer of a server that does not give a topic. */
#define CELL_MQTT_NO_TOPIC      0x80U

/* A text has its length in two bytes in front of it, and a request its number. */
#define CELL_MQTT_TWO           2U

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t cell_mqtt_ask(uint8_t kind, uint8_t answer, const char *topic, int32_t qos);
static void       cell_mqtt_hello(cell_stream_t *out, const cell_mqtt_config_t *config);
static cell_err_t cell_mqtt_wait(uint8_t answer);
static cell_err_t cell_mqtt_short(uint8_t kind, uint16_t number);
static uint16_t   cell_mqtt_number(void);
static void       cell_mqtt_begin(cell_stream_t *out, uint8_t kind, uint32_t len);
static void       cell_mqtt_two(cell_stream_t *out, size_t value);
static void       cell_mqtt_text(cell_stream_t *out, const char *text);
static void       cell_mqtt_read(void);
static bool       cell_mqtt_packet(void);
static bool       cell_mqtt_message(uint32_t head, uint32_t len);
static bool       cell_mqtt_tell(void);
static void       cell_mqtt_answered(uint32_t head, uint32_t len);
static void       cell_mqtt_drop(uint32_t from, uint32_t count);
static void       cell_mqtt_leave(void);
static void       cell_mqtt_lost(void);
static void       cell_mqtt_alive(void);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Connect to an MQTT server. One at a time.
 *
 * @param[in] config  The server, and who you are. It is not needed any more afterwards.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server does not take you, with its reason in
 *         cell.data.error, CELL_ERR_BUSY when connected already, or another CELL_ERR_ value.
 */
cell_err_t cell_mqtt_connect(const cell_mqtt_config_t *config)
{
    cell_err_t    err = CELL_ERR_BUSY;
    cell_stream_t out;

    assert_param(config != NULL);
    assert_param(config->host != NULL);
    assert_param(config->id != NULL);

    if (cell_claim(&cell.priv.mqtt_asking))
    {
        if (!cell.priv.mqtt_open && !cell.priv.mqtt_telling)
        {
            err = cell_tcp_open(&cell.priv.mqtt_id, config->host, config->port, config->tls);

            if (err == CELL_ERR_NONE)
            {
                cell.priv.mqtt_len    = 0U;
                cell.priv.mqtt_body   = 0U;
                cell.priv.mqtt_skip   = 0U;
                cell.priv.mqtt_pinged = false;
                cell.priv.mqtt_answer = CELL_MQTT_CONNACK;

                /* Half the time the server has patience for. */
                cell.priv.mqtt_keep = (uint32_t)config->keep_alive * 500U;
                cell.priv.mqtt_open = true;

                cell_stream_begin(&out, cell.priv.mqtt_id);
                cell_mqtt_hello(&out, config);
                err = cell_stream_flush(&out);

                cell.priv.mqtt_sent = HAL_GetTick();
                err                 = (err == CELL_ERR_NONE) ? cell_mqtt_wait(CELL_MQTT_CONNACK) : err;

                if ((err == CELL_ERR_NONE) && (cell.priv.mqtt_code != 0U))
                {
                    /* 5, for example, is a wrong password. */
                    cell.data.error = cell.priv.mqtt_code;
                    err             = CELL_ERR_REFUSED;
                }

                cell.priv.told_mqtt = (err == CELL_ERR_NONE);
                cell.data.mqtt      = (err == CELL_ERR_NONE);

                if (err != CELL_ERR_NONE)
                {
                    cell_mqtt_leave();
                }
            }
        }

        cell.priv.mqtt_asking = false;
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send a message to a topic.
 *
 * @param[in] topic   The topic.
 * @param[in] data    The bytes, NULL for none.
 * @param[in] len     How many.
 * @param[in] qos     0 to send it only, 1 to wait until the server says that it has it.
 * @param[in] retain  true when the server is to keep it for those who come later.
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when not connected, CELL_ERR_BUSY for one with qos 1 while
 *         another call waits for the server or from cell_mqtt_cb(), or another CELL_ERR_ value.
 */
cell_err_t cell_mqtt_publish(const char *topic, const void *data, size_t len, uint8_t qos, bool retain)
{
    cell_err_t    err  = CELL_ERR_BUSY;
    uint32_t      size = (data != NULL) ? (uint32_t)len : 0U;
    uint8_t       kind = CELL_MQTT_PUBLISH;
    cell_stream_t out;

    assert_param(topic != NULL);

    kind |= retain ? CELL_MQTT_RETAIN : 0U;
    kind |= (qos > 0U) ? CELL_MQTT_QOS_1 : 0U;

    if (!cell.data.mqtt)
    {
        err = CELL_ERR_CLOSED;
    }
    else if (qos > 1U)
    {
        err = CELL_ERR_INVALID;
    }
    else if ((qos == 0U) || (!cell.priv.mqtt_telling && cell_claim(&cell.priv.mqtt_asking)))
    {
        err = CELL_ERR_MUTEX;

        /* Kept for all of the packet, so no other one gets in between. */
        if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
        {
            cell_stream_begin(&out, cell.priv.mqtt_id);
            cell_mqtt_begin(&out, kind, CELL_MQTT_TWO + strlen(topic) + size +
                                            ((qos > 0U) ? CELL_MQTT_TWO : 0U));
            cell_mqtt_text(&out, topic);

            if (qos > 0U)
            {
                cell.priv.mqtt_answer = CELL_MQTT_PUBACK;
                cell_mqtt_two(&out, cell_mqtt_number());
            }

            cell_stream_put(&out, data, size);
            err                 = cell_stream_flush(&out);
            cell.priv.mqtt_sent = HAL_GetTick();
            osal_mutex_unlock(&cell.priv.mutex);
        }

        if (qos > 0U)
        {
            err                   = (err == CELL_ERR_NONE) ? cell_mqtt_wait(CELL_MQTT_PUBACK) : err;
            cell.priv.mqtt_asking = false;
        }
    }
    else
    {
        /* Another call waits for the server. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Ask for the messages of a topic. They come to cell_mqtt_cb().
 *
 * @param[in] topic  The topic. A + stands for any one level, and a # at its end for all below.
 * @param[in] qos    0, or 1 for messages that the server sends again until they have come.
 * @return CELL_ERR_NONE, CELL_ERR_REFUSED when the server does not give it, or another CELL_ERR_ value
 *         as cell_mqtt_publish() has them.
 */
cell_err_t cell_mqtt_subscribe(const char *topic, uint8_t qos)
{
    cell_err_t err = CELL_ERR_INVALID;

    assert_param(topic != NULL);

    if (qos <= 1U)
    {
        err = cell_mqtt_ask(CELL_MQTT_SUBSCRIBE, CELL_MQTT_SUBACK, topic, (int32_t)qos);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Ask for no more messages of a topic.
 *
 * @param[in] topic  The topic, written as it was for cell_mqtt_subscribe().
 * @return CELL_ERR_NONE, or another CELL_ERR_ value as cell_mqtt_publish() has them.
 */
cell_err_t cell_mqtt_unsubscribe(const char *topic)
{
    assert_param(topic != NULL);

    return cell_mqtt_ask(CELL_MQTT_UNSUBSCRIBE, CELL_MQTT_UNSUBACK, topic, -1);
}

/*****************************************************************************************************/
/**
 * @brief Leave the MQTT server. It does not tell the others that you are gone.
 *
 * @return CELL_ERR_NONE, CELL_ERR_CLOSED when not connected, or CELL_ERR_BUSY as cell_mqtt_publish()
 *         has it.
 */
cell_err_t cell_mqtt_disconnect(void)
{
    cell_err_t err = CELL_ERR_BUSY;

    if (!cell.data.mqtt)
    {
        err = CELL_ERR_CLOSED;
    }
    else if (!cell.priv.mqtt_telling && cell_claim(&cell.priv.mqtt_asking))
    {
        (void)cell_mqtt_short(CELL_MQTT_DISCONNECT, 0U);

        /* The user knows. */
        cell.priv.told_mqtt = false;
        cell_mqtt_leave();
        cell.priv.mqtt_asking = false;
        err                   = CELL_ERR_NONE;
    }
    else
    {
        /* Another call waits for the server. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief A message came in. Does nothing until you write your own.
 *
 * Comes from cell_process(), or from a call that waits for the server. From here cell_mqtt_publish()
 * works with qos 0 only.
 *
 * @param[in] message  The message, or a piece of it. Copy what you keep.
 */
__weak void cell_mqtt_cb(const cell_mqtt_message_t *message)
{
    (void)message;
}

/*****************************************************************************************************/
/**
 * @brief Read what the server sent, tell the user, and stay in touch.
 */
void cell_mqtt_watch(void)
{
    if (cell.priv.mqtt_open && cell_claim(&cell.priv.mqtt_reading))
    {
        cell_mqtt_read();
        cell_mqtt_alive();
        cell.priv.mqtt_reading = false;
    }

    if (cell.priv.told_mqtt && !cell.data.mqtt)
    {
        cell.priv.told_mqtt = false;
        cell_event_cb(CELL_EVENT_MQTT_CLOSED);
    }
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Ask the server for something that has to do with a topic, and wait for its answer.
 *
 * @param[in] kind    The packet to send.
 * @param[in] answer  The one that comes back.
 * @param[in] topic   The topic.
 * @param[in] qos     What goes behind it, or -1 for nothing.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_mqtt_ask(uint8_t kind, uint8_t answer, const char *topic, int32_t qos)
{
    cell_err_t    err  = CELL_ERR_BUSY;
    uint8_t       last = (uint8_t)qos;
    uint32_t      more = (qos >= 0) ? 1U : 0U;
    cell_stream_t out;

    if (!cell.data.mqtt)
    {
        err = CELL_ERR_CLOSED;
    }
    else if (!cell.priv.mqtt_telling && cell_claim(&cell.priv.mqtt_asking))
    {
        err = CELL_ERR_MUTEX;

        if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
        {
            cell.priv.mqtt_answer = answer;

            cell_stream_begin(&out, cell.priv.mqtt_id);
            cell_mqtt_begin(&out, kind, (2U * CELL_MQTT_TWO) + strlen(topic) + more);
            cell_mqtt_two(&out, cell_mqtt_number());
            cell_mqtt_text(&out, topic);
            cell_stream_put(&out, &last, more);

            err                 = cell_stream_flush(&out);
            cell.priv.mqtt_sent = HAL_GetTick();
            osal_mutex_unlock(&cell.priv.mutex);
        }

        err = (err == CELL_ERR_NONE) ? cell_mqtt_wait(answer) : err;

        if ((err == CELL_ERR_NONE) && (cell.priv.mqtt_code == CELL_MQTT_NO_TOPIC))
        {
            cell.data.error = cell.priv.mqtt_code;
            err             = CELL_ERR_REFUSED;
        }

        cell.priv.mqtt_asking = false;
    }
    else
    {
        /* Another call waits for the server. */
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Put the first packet together: who connects, and how.
 *
 * @param[in,out] out     Where it goes.
 * @param[in]     config  What the user wants.
 */
static void cell_mqtt_hello(cell_stream_t *out, const cell_mqtt_config_t *config)
{
    static const uint8_t protocol[] = {0U, 4U, 'M', 'Q', 'T', 'T', 4U};
    const char           *will      = (config->will_text != NULL) ? config->will_text : "";
    uint32_t             len        = sizeof(protocol) + 1U + CELL_MQTT_TWO;
    uint8_t              flags      = config->keep_session ? 0U : CELL_MQTT_CLEAN;

    len += CELL_MQTT_TWO + strlen(config->id);

    if (config->will_topic != NULL)
    {
        flags |= CELL_MQTT_WILL;
        flags |= (config->will_qos > 0U) ? CELL_MQTT_WILL_QOS_1 : 0U;
        flags |= config->will_retain ? CELL_MQTT_WILL_RETAIN : 0U;
        len   += (2U * CELL_MQTT_TWO) + strlen(config->will_topic) + strlen(will);
    }

    if (config->user != NULL)
    {
        flags |= CELL_MQTT_USER;
        len   += CELL_MQTT_TWO + strlen(config->user);

        /* Only behind a user. */
        if (config->password != NULL)
        {
            flags |= CELL_MQTT_PASSWORD;
            len   += CELL_MQTT_TWO + strlen(config->password);
        }
    }

    cell_mqtt_begin(out, CELL_MQTT_CONNECT, len);
    cell_stream_put(out, protocol, sizeof(protocol));
    cell_stream_put(out, &flags, 1U);
    cell_mqtt_two(out, config->keep_alive);
    cell_mqtt_text(out, config->id);

    if ((flags & CELL_MQTT_WILL) != 0U)
    {
        cell_mqtt_text(out, config->will_topic);
        cell_mqtt_text(out, will);
    }

    if ((flags & CELL_MQTT_USER) != 0U)
    {
        cell_mqtt_text(out, config->user);
    }

    if ((flags & CELL_MQTT_PASSWORD) != 0U)
    {
        cell_mqtt_text(out, config->password);
    }
}

/*****************************************************************************************************/
/**
 * @brief Wait for the answer to a request, and read whatever else comes meanwhile.
 *
 * @param[in] answer  Its kind.
 * @return CELL_ERR_NONE, CELL_ERR_TIMEOUT, or CELL_ERR_CLOSED.
 */
static cell_err_t cell_mqtt_wait(uint8_t answer)
{
    uint32_t   start = HAL_GetTick();
    cell_err_t err   = CELL_ERR_NONE;

    while ((cell.priv.mqtt_answer == answer) && (err == CELL_ERR_NONE))
    {
        /* cell_process() may be at it in another thread. Then that one finds the answer. */
        if (cell.priv.mqtt_open && cell_claim(&cell.priv.mqtt_reading))
        {
            cell_mqtt_read();
            cell.priv.mqtt_reading = false;
        }

        if (cell.priv.mqtt_answer != answer)
        {
            /* It is there. */
        }
        else if (!cell.priv.mqtt_open)
        {
            err = CELL_ERR_CLOSED;
        }
        else if (cell_over(start, CELL_REPLY_MS))
        {
            err = CELL_ERR_TIMEOUT;
        }
        else
        {
            cell_rest();
        }
    }

    cell.priv.mqtt_answer = 0U;

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Send a packet that has a number at most.
 *
 * @param[in] kind    The packet.
 * @param[in] number  The number, 0 for none.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_mqtt_short(uint8_t kind, uint16_t number)
{
    uint8_t packet[4] = {kind, 0U, (uint8_t)(number >> 8), (uint8_t)number};

    packet[1]           = (number != 0U) ? CELL_MQTT_TWO : 0U;
    cell.priv.mqtt_sent = HAL_GetTick();

    return cell_tcp_send(cell.priv.mqtt_id, packet, CELL_MQTT_TWO + packet[1]);
}

/*****************************************************************************************************/
/**
 * @brief Give the next request its number. 0 is none.
 *
 * @return The number.
 */
static uint16_t cell_mqtt_number(void)
{
    cell.priv.mqtt_request = (cell.priv.mqtt_request == UINT16_MAX) ? 1U : (cell.priv.mqtt_request + 1U);

    return cell.priv.mqtt_request;
}

/*****************************************************************************************************/
/**
 * @brief Begin a packet.
 *
 * @param[in,out] out   Where it goes.
 * @param[in]     kind  Its first byte.
 * @param[in]     len   How many bytes come after this.
 */
static void cell_mqtt_begin(cell_stream_t *out, uint8_t kind, uint32_t len)
{
    uint32_t left = len;
    uint8_t  byte;

    cell_stream_put(out, &kind, 1U);

    /* Seven bits in each byte, the low ones first. The eighth says that more come. */
    do
    {
        byte  = (uint8_t)(left & 0x7FU);
        left >>= 7;
        byte |= (left > 0U) ? 0x80U : 0U;
        cell_stream_put(out, &byte, 1U);
    }
    while (left > 0U);
}

/*****************************************************************************************************/
/**
 * @brief Add a number of two bytes to a packet, the high one first.
 *
 * @param[in,out] out    Where it goes.
 * @param[in]     value  The number.
 */
static void cell_mqtt_two(cell_stream_t *out, size_t value)
{
    uint8_t bytes[CELL_MQTT_TWO] = {(uint8_t)(value >> 8), (uint8_t)value};

    cell_stream_put(out, bytes, sizeof(bytes));
}

/*****************************************************************************************************/
/**
 * @brief Add a text to a packet, with its length in front.
 *
 * @param[in,out] out   Where it goes.
 * @param[in]     text  The text.
 */
static void cell_mqtt_text(cell_stream_t *out, const char *text)
{
    size_t len = strlen(text);

    cell_mqtt_two(out, len);
    cell_stream_put(out, text, len);
}

/*****************************************************************************************************/
/**
 * @brief Read what there is, and do what it says. Only for the one who has claimed mqtt_reading.
 */
static void cell_mqtt_read(void)
{
    uint16_t   count = 0U;
    cell_err_t err;

    err = cell_tcp_receive(cell.priv.mqtt_id, &cell.priv.mqtt_data[cell.priv.mqtt_len],
                           (uint16_t)(CELL_MQTT_SIZE - cell.priv.mqtt_len), &count, 0U);

    cell.priv.mqtt_len += count;

    while (cell.priv.mqtt_open && cell_mqtt_packet())
    {
        /* One after the other. */
    }

    /* Where bytes are missing, nothing after them can be understood. */
    if ((err != CELL_ERR_NONE) && (err != CELL_ERR_TIMEOUT))
    {
        cell_mqtt_lost();
    }
}

/*****************************************************************************************************/
/**
 * @brief Do what the next packet says, or a piece of it.
 *
 * @return true when something was done, false when more has to come first.
 */
static bool cell_mqtt_packet(void)
{
    const uint8_t *data = cell.priv.mqtt_data;
    uint32_t      have  = cell.priv.mqtt_len;
    uint32_t      len   = 0U;
    uint32_t      head  = 1U;
    bool          whole = false;
    bool          done  = false;

    if (cell.priv.mqtt_skip > 0U)
    {
        len  = (cell.priv.mqtt_skip < have) ? cell.priv.mqtt_skip : have;
        done = (len > 0U);
        cell.priv.mqtt_skip -= len;
        cell_mqtt_drop(0U, len);
    }
    else if (cell.priv.mqtt_body > 0U)
    {
        done = cell_mqtt_tell();
    }
    else
    {
        /* The length: seven bits in each byte, and the eighth says that more come. */
        while ((head < have) && (head <= 4U) && !whole)
        {
            len  |= (uint32_t)(data[head] & 0x7FU) << (7U * (head - 1U));
            whole = ((data[head] & 0x80U) == 0U);
            head++;
        }

        if (!whole)
        {
            /* A length has four bytes at most. With more of them this is not MQTT. */
            if (head > 4U)
            {
                cell_mqtt_lost();
            }
        }
        else if ((data[0] & CELL_MQTT_KIND) == CELL_MQTT_PUBLISH)
        {
            done = cell_mqtt_message(head, len);
        }
        else if ((head + len) > CELL_MQTT_SIZE)
        {
            cell.priv.mqtt_skip = head + len;
            done                = true;
        }
        else if ((head + len) <= have)
        {
            cell_mqtt_answered(head, len);
            cell_mqtt_drop(0U, head + len);
            done = true;
        }
        else
        {
            /* The rest is on its way. */
        }
    }

    return done;
}

/*****************************************************************************************************/
/**
 * @brief See whether the topic of a message is there, and get ready for its content.
 *
 * @param[in] head  Bytes in front of it.
 * @param[in] len   Bytes it has.
 * @return true when it is, false when more has to come first.
 */
static bool cell_mqtt_message(uint32_t head, uint32_t len)
{
    uint8_t  *data   = cell.priv.mqtt_data;
    bool     numbered = ((data[0] & CELL_MQTT_QOS) != 0U);
    bool     done     = false;
    uint32_t topic;
    uint32_t body;

    if (cell.priv.mqtt_len >= (head + CELL_MQTT_TWO))
    {
        topic = ((uint32_t)data[head] << 8) | data[head + 1U];
        body  = head + CELL_MQTT_TWO + topic + (numbered ? CELL_MQTT_TWO : 0U);

        if ((body >= CELL_MQTT_SIZE) || (body > (head + len)))
        {
            /* No room for its topic. */
            cell.priv.mqtt_skip = head + len;
            done                = true;
        }
        else if (cell.priv.mqtt_len >= body)
        {
            cell.priv.mqtt_receipt = numbered ? (uint16_t)((data[body - 2U] << 8) | data[body - 1U])
                                              : 0U;

            /* One byte to the front, so there is room for its end. */
            memmove(&data[head + 1U], &data[head + CELL_MQTT_TWO], topic);
            data[head + 1U + topic] = 0U;

            cell.priv.mqtt_message.topic  = (const char *)&data[head + 1U];
            cell.priv.mqtt_message.retain = ((data[0] & CELL_MQTT_RETAIN) != 0U);
            cell.priv.mqtt_message.offset = 0U;
            cell.priv.mqtt_message.left   = (head + len) - body;
            cell.priv.mqtt_body           = (uint16_t)body;
            done                          = true;
        }
        else
        {
            /* The rest is on its way. */
        }
    }

    return done;
}

/*****************************************************************************************************/
/**
 * @brief Hand the content of a message to the user: all of it at once, or as much as there is room for.
 *
 * @return true when it was, false when more has to come first.
 */
static bool cell_mqtt_tell(void)
{
    cell_mqtt_message_t *message = &cell.priv.mqtt_message;
    uint32_t            body     = cell.priv.mqtt_body;
    uint32_t            count    = cell.priv.mqtt_len - body;
    bool                done;
    uint8_t             kept;

    count = (message->left < count) ? message->left : count;
    done  = (count == message->left) || (cell.priv.mqtt_len == CELL_MQTT_SIZE);

    if (done)
    {
        message->left -= count;
        message->data  = &cell.priv.mqtt_data[body];
        message->len   = (uint16_t)count;

        /* The next packet may be there already. */
        kept                             = cell.priv.mqtt_data[body + count];
        cell.priv.mqtt_data[body + count] = 0U;

        cell.priv.mqtt_telling = true;
        cell_mqtt_cb(message);
        cell.priv.mqtt_telling = false;

        cell.priv.mqtt_data[body + count] = kept;
        message->offset                  += count;

        if (message->left > 0U)
        {
            /* Its topic stays for the next piece. */
            cell_mqtt_drop(body, count);
        }
        else
        {
            /* Only now, so one that was not handed on comes again. */
            if (cell.priv.mqtt_receipt != 0U)
            {
                (void)cell_mqtt_short(CELL_MQTT_PUBACK, cell.priv.mqtt_receipt);
            }

            cell.priv.mqtt_body = 0U;
            cell_mqtt_drop(0U, body + count);
        }
    }

    return done;
}

/*****************************************************************************************************/
/**
 * @brief See whether a packet is the answer somebody waits for.
 *
 * @param[in] head  Bytes in front of it.
 * @param[in] len   Bytes it has.
 */
static void cell_mqtt_answered(uint32_t head, uint32_t len)
{
    const uint8_t *data  = &cell.priv.mqtt_data[head];
    uint8_t       kind   = cell.priv.mqtt_data[0] & CELL_MQTT_KIND;
    uint32_t      number = (len >= CELL_MQTT_TWO) ? (((uint32_t)data[0] << 8) | data[1]) : 0U;

    if (kind == CELL_MQTT_PINGRESP)
    {
        cell.priv.mqtt_pinged = false;
    }
    else if ((kind == cell.priv.mqtt_answer) && (len >= CELL_MQTT_TWO) &&
             ((kind == CELL_MQTT_CONNACK) || (number == cell.priv.mqtt_request)))
    {
        /* The first has its reason in the second byte, one for a topic behind the number. */
        cell.priv.mqtt_code   = (kind == CELL_MQTT_CONNACK) ? data[1]
                                : (len > CELL_MQTT_TWO)     ? data[2]
                                                            : 0U;
        cell.priv.mqtt_answer = 0U;
    }
    else
    {
        /* One that came too late. */
    }
}

/*****************************************************************************************************/
/**
 * @brief Take bytes out of what came in.
 *
 * @param[in] from   The first one.
 * @param[in] count  How many.
 */
static void cell_mqtt_drop(uint32_t from, uint32_t count)
{
    cell.priv.mqtt_len -= (uint16_t)count;
    memmove(&cell.priv.mqtt_data[from], &cell.priv.mqtt_data[from + count], cell.priv.mqtt_len - from);
}

/*****************************************************************************************************/
/**
 * @brief Close the connection, once nobody reads from it.
 */
static void cell_mqtt_leave(void)
{
    while (!cell_claim(&cell.priv.mqtt_reading))
    {
        /* cell_process() has it in another thread. */
        cell_rest();
    }

    cell_mqtt_lost();
    cell.priv.mqtt_reading = false;
}

/*****************************************************************************************************/
/**
 * @brief Take note that the server is gone, and give the connection back. Only for the one who has
 *        claimed mqtt_reading.
 */
static void cell_mqtt_lost(void)
{
    if (cell.priv.mqtt_open)
    {
        cell.priv.mqtt_open = false;
        cell.data.mqtt      = false;
        (void)cell_tcp_close(cell.priv.mqtt_id);
    }
}

/*****************************************************************************************************/
/**
 * @brief Send a sign of life when it is time, and see whether the last one had an answer.
 */
static void cell_mqtt_alive(void)
{
    if (!cell.data.mqtt || (cell.priv.mqtt_keep == 0U))
    {
        /* Not yet, or never. */
    }
    else if (cell.priv.mqtt_pinged)
    {
        if (cell_over(cell.priv.mqtt_ping, CELL_REPLY_MS))
        {
            cell_mqtt_lost();
        }
    }
    else if (cell_over(cell.priv.mqtt_sent, cell.priv.mqtt_keep))
    {
        cell.priv.mqtt_pinged = true;
        cell.priv.mqtt_ping   = HAL_GetTick();
        (void)cell_mqtt_short(CELL_MQTT_PINGREQ, 0U);
    }
    else
    {
        /* The server has heard of it not long ago. */
    }
}

#endif /* CELL_USE_MQTT */
