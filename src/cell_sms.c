/**
 * @file        cell_sms.c
 * @brief       Messages: sent and received as the network carries them, with the text in UTF-8.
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
#include <stdio.h>
#include <string.h>

#if (CELL_USE_SMS != 0)

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* The network's answer to a message. */
#define CELL_SMS_MS             60000U

/* How long the parts that came wait for one that does not. */
#define CELL_SMS_PART_MS        600000U

/* Places a SIM card can have, a bit each in cell.priv.sms_waiting. */
#define CELL_SMS_PLACES         256U

/* A message with nothing in that place, or none that came in. */
#define CELL_SMS_NOTHING        CELL_ERR_ERROR

/* What one message holds: octets, which are so many septets or characters of UCS2. */
#define CELL_SMS_OCTETS         140U
#define CELL_SMS_SEPTETS        160U
#define CELL_SMS_WIDE           70U

/* The header of a part: its own length and five octets, or seven septets. */
#define CELL_SMS_HEADER         6U
#define CELL_SMS_HEADER_SEPTETS 7U

/* The septet that says that the next one is from the second table. */
#define CELL_SMS_ESCAPE         0x1BU

/* The character for one that is in no table. */
#define CELL_SMS_UNKNOWN        '?'

/* The digits of a number. */
#define CELL_SMS_DIGITS         20U

/* The octets of a message as the network has them. */
#define CELL_SMS_DELIVER        0x00U   /* The kind of one that came in.                 */
#define CELL_SMS_SUBMIT         0x11U   /* One to send, with the time it stays valid.    */
#define CELL_SMS_HAS_HEADER     0x40U   /* Set in both for a part of a long one.         */
#define CELL_SMS_DAYS_4         0xAAU   /* The time the network tries to deliver it.     */

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief The alphabet of a text.
 */
typedef enum
{
    CELL_SMS_GSM  = 0, /**< Seven bits a character, from the tables below. */
    CELL_SMS_BYTE = 1, /**< Eight bits.                                    */
    CELL_SMS_UCS2 = 2, /**< Sixteen bits.                                  */

} cell_sms_alphabet_t;

/*****************************************************************************************************/
/**
 * @brief What a message that came in says about itself, and where its text is.
 */
typedef struct
{
    const char          *text;      /**< Its text, in hexadecimal digits.                    */
    cell_sms_alphabet_t alphabet;   /**< How it is written.                                  */
    bool                has_header; /**< Something is in front of it.                        */
    uint16_t            first;      /**< The first character, after a header in septets.     */
    uint16_t            end;        /**< The one behind the last.                            */
    cell_sms_part_t     part;       /**< Which part it is of a long one. total 0 for a short one. */

} cell_sms_head_t;

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

/* The alphabet of GSM. A character's place in it is its number. */
static const uint16_t cell_sms_alphabet[128] =
{
    0x0040, 0x00A3, 0x0024, 0x00A5, 0x00E8, 0x00E9, 0x00F9, 0x00EC,
    0x00F2, 0x00C7, 0x000A, 0x00D8, 0x00F8, 0x000D, 0x00C5, 0x00E5,
    0x0394, 0x005F, 0x03A6, 0x0393, 0x039B, 0x03A9, 0x03A0, 0x03A8,
    0x03A3, 0x0398, 0x039E, 0x00A0, 0x00C6, 0x00E6, 0x00DF, 0x00C9,
    0x0020, 0x0021, 0x0022, 0x0023, 0x00A4, 0x0025, 0x0026, 0x0027,
    0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,
    0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037,
    0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F,
    0x00A1, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047,
    0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F,
    0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057,
    0x0058, 0x0059, 0x005A, 0x00C4, 0x00D6, 0x00D1, 0x00DC, 0x00A7,
    0x00BF, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067,
    0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
    0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077,
    0x0078, 0x0079, 0x007A, 0x00E4, 0x00F6, 0x00F1, 0x00FC, 0x00E0,
};

/* The second table, for what comes after CELL_SMS_ESCAPE: a number, then its character. */
static const uint16_t cell_sms_second[][2] =
{
    {0x14, 0x005E}, {0x28, 0x007B}, {0x29, 0x007D}, {0x2F, 0x005C}, {0x3C, 0x005B},
    {0x3D, 0x007E}, {0x3E, 0x005D}, {0x40, 0x007C}, {0x65, 0x20AC}, {0x00, 0x0000},
};

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static cell_err_t      cell_sms_submit(const char *number, const uint8_t *body, uint8_t length, bool wide,
                                       bool part);
static uint8_t         cell_sms_pack(const char **text, bool wide, bool part, uint8_t *body);
static void            cell_sms_put(uint8_t *body, uint32_t place, uint16_t unit, bool wide);
static uint32_t        cell_sms_units(uint32_t code, bool wide, uint16_t units[2]);
static bool            cell_sms_is_wide(const char *text);
static uint32_t        cell_sms_next(const char **text);
static bool            cell_sms_is_number(const char *number);
static void            cell_sms_fetch(uint8_t index);
static cell_err_t      cell_sms_read(uint8_t index, cell_sms_head_t *head);
static void            cell_sms_sender(const char *digits, uint32_t length, uint32_t type);
static void            cell_sms_stamp(const char *digits);
static uint8_t         cell_sms_two(const char *digits);
static void            cell_sms_header(cell_sms_head_t *head, uint32_t length);
static bool            cell_sms_unpack(const cell_sms_head_t *head, size_t *len);
static bool            cell_sms_letters(const char *digits, uint32_t first, uint32_t end, char *out,
                                        size_t size, size_t *len);
static void            cell_sms_join(const cell_sms_part_t *like);
static cell_sms_part_t *cell_sms_find(const cell_sms_part_t *like, uint8_t part);
static void            cell_sms_delete(uint8_t index);
static void            cell_sms_mark(uint8_t index);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Send a message of any length, in UTF-8. A long one goes in parts, which the other phone joins.
 *
 * @param[in] number  Who gets it: "+989121234567", or a short one such as "1111".
 * @param[in] text    The text. 160 plain characters are one message, or 70 when one of them is not in
 *                    the alphabet of GSM, as Persian ones are not.
 * @return CELL_ERR_NONE when the network has it, CELL_ERR_INVALID for a number with other characters,
 *         CELL_ERR_NETWORK when not registered, or another CELL_ERR_ value.
 */
cell_err_t cell_sms_send(const char *number, const char *text)
{
    cell_err_t err = CELL_ERR_MUTEX;
    const char *next = text;
    uint8_t    body[CELL_SMS_OCTETS];
    uint32_t   total = 0U;
    uint32_t   part;
    uint8_t    length;
    bool       wide;

    assert_param(number != NULL);
    assert_param(text != NULL);

    if (osal_mutex_lock(&cell.priv.mutex, HAL_MAX_DELAY) == OSAL_ERR_NONE)
    {
        err  = cell_begin(true);
        wide = cell_sms_is_wide(text);

        if ((err == CELL_ERR_NONE) && !cell_sms_is_number(number))
        {
            err = CELL_ERR_INVALID;
        }
        else if ((err == CELL_ERR_NONE) && !cell.data.registered)
        {
            err = CELL_ERR_NETWORK;
        }
        else
        {
            /* As it is. */
        }

        if (err == CELL_ERR_NONE)
        {
            /* All of it in one, if it fits. */
            length = cell_sms_pack(&next, wide, false, body);

            if (*next == '\0')
            {
                err = cell_sms_submit(number, body, length, wide, false);
            }
            else
            {
                /* Every part says how many there are, so they are counted first. */
                next = text;

                while (*next != '\0')
                {
                    (void)cell_sms_pack(&next, wide, true, body);
                    total++;
                }

                next = text;
                err  = (total <= UINT8_MAX) ? CELL_ERR_NONE : CELL_ERR_INVALID;
                cell.priv.sms_ref++;

                for (part = 1U; (part <= total) && (err == CELL_ERR_NONE); part++)
                {
                    length  = cell_sms_pack(&next, wide, true, body);
                    body[0] = CELL_SMS_HEADER - 1U;
                    body[1] = 0U;
                    body[2] = 3U;
                    body[3] = cell.priv.sms_ref;
                    body[4] = (uint8_t)total;
                    body[5] = (uint8_t)part;
                    err     = cell_sms_submit(number, body, length, wide, true);
                }
            }
        }

        osal_mutex_unlock(&cell.priv.mutex);
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief A message came in. Does nothing until you write your own.
 *
 * Comes from cell_process(), and may call every function of the library. The message is off the SIM
 * card by then.
 *
 * @param[in] sms  The message. Copy what you keep.
 */
__weak void cell_sms_cb(const cell_sms_t *sms)
{
    (void)sms;
}

/*****************************************************************************************************/
/**
 * @brief Set the SIM card up for messages, and mark the places that may have some.
 *
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
cell_err_t cell_sms_setup(void)
{
    uint32_t   start = HAL_GetTick();
    int32_t    total;
    int32_t    i;
    cell_err_t err;

    do
    {
        /* The messages of a SIM card can be read later than the card itself. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CPMS=\"SM\",\"SM\",\"SM\"");

        if (err == CELL_ERR_ERROR)
        {
            cell_wait(CELL_ASK_MS);
        }
    }
    while ((err == CELL_ERR_ERROR) && !cell_over(start, CELL_SIM_MS));

    if (err == CELL_ERR_NONE)
    {
        /* What came while the module or the STM32 was off. Some count from 0 and some from 1. */
        total = (cell_int(cell_find("+CPMS:"), 0U) > 0) ? cell_int(cell_find("+CPMS:"), 1U) : -1;

        for (i = 0; (i <= total) && (i < (int32_t)CELL_SMS_PLACES); i++)
        {
            cell_sms_mark((uint8_t)i);
        }

        /* As the network carries them, and a line for each one that comes. */
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CMGF=0");
    }

    if (err == CELL_ERR_NONE)
    {
        err = cell_send("OK", CELL_ANSWER_MS, "AT+CNMI=2,1,0,0,0");
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read one message that waits. One in each pass, and none while the user has not seen the last.
 */
void cell_sms_watch(void)
{
    uint32_t place;
    uint32_t i;

    for (place = 0U; (place < CELL_SMS_PLACES) &&
                     ((cell.priv.sms_waiting[place / 8U] & (1U << (place % 8U))) == 0U);
         place++)
    {
        /* Nothing there. */
    }

    if (cell.priv.sms_ready)
    {
        /* The room for it is not free yet. */
    }
    else if (place < CELL_SMS_PLACES)
    {
        cell.priv.sms_waiting[place / 8U] &= (uint8_t)~(1U << (place % 8U));
        cell_sms_fetch((uint8_t)place);
    }
    else
    {
        /* What came of a long one is better than nothing of it. */
        for (i = 0U; (i < CELL_SMS_PARTS) && !cell.priv.sms_ready; i++)
        {
            if ((cell.priv.sms_parts[i].total != 0U) &&
                cell_over(cell.priv.sms_parts[i].start, CELL_SMS_PART_MS))
            {
                cell_sms_join(&cell.priv.sms_parts[i]);
            }
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Hand a message to the user.
 */
void cell_sms_tell(void)
{
    /* A callback may call cell_process() too, and would get its own message again. */
    if (cell.priv.sms_ready && cell_claim(&cell.priv.sms_telling))
    {
        cell_sms_cb(&cell.priv.sms);
        cell.priv.sms_ready   = false;
        cell.priv.sms_telling = false;
    }
}

/*****************************************************************************************************/
/**
 * @brief Event: a message has come. No handler may read it, so its place is marked.
 *
 * @param[in,out] handle   The commands.
 * @param[in]     message  The line: +CMTI: "SM",3
 */
void cell_on_sms(atc_t *handle, const atc_message_t *message)
{
    (void)handle;

    cell_sms_mark((uint8_t)cell_int(message->line, 1U));
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Send one message, or one part of a long one.
 *
 * @param[in] number  Who gets it.
 * @param[in] body    The text, packed, with the header of a part in front.
 * @param[in] length  Its length as cell_sms_pack() says it.
 * @param[in] wide    true for UCS2.
 * @param[in] part    true for a part.
 * @return CELL_ERR_NONE, or the CELL_ERR_ value that says what went wrong.
 */
static cell_err_t cell_sms_submit(const char *number, const uint8_t *body, uint8_t length, bool wide,
                                  bool part)
{
    static const char digits[] = "0123456789ABCDEF";
    const char        *next    = (number[0] == '+') ? &number[1] : number;
    size_t            count    = strlen(next);
    uint32_t          octets   = wide ? length : (((uint32_t)length * 7U) + 7U) / 8U;
    char              *out     = cell.priv.answer;
    char              answer[48];
    uint8_t           head[24];
    uint32_t          len      = 0U;
    uint32_t          i;

    head[len++] = 0U; /* The centre that the SIM card knows. */
    head[len++] = part ? (CELL_SMS_SUBMIT | CELL_SMS_HAS_HEADER) : CELL_SMS_SUBMIT;
    head[len++] = 0U;
    head[len++] = (uint8_t)count;
    head[len++] = (number[0] == '+') ? 0x91U : 0x81U;

    /* Two digits in an octet, the first one low, and F for one that is missing. */
    for (i = 0U; i < count; i += 2U)
    {
        head[len++] = (uint8_t)((((i + 1U) < count) ? ((next[i + 1U] - '0') << 4) : 0xF0) |
                                (next[i] - '0'));
    }

    head[len++] = 0U;
    head[len++] = wide ? 0x08U : 0x00U;
    head[len++] = CELL_SMS_DAYS_4;
    head[len++] = length;

    /* In digits, and Ctrl-Z at the end. The answer goes elsewhere, as its room is taken by this. */
    for (i = 0U; i < (len + octets); i++)
    {
        uint8_t octet = (i < len) ? head[i] : body[i - len];

        *out++ = digits[octet >> 4];
        *out++ = digits[octet & 0x0FU];
    }

    *out++ = '\x1A';

    (void)snprintf(cell.priv.command, sizeof(cell.priv.command), "AT+CMGS=%lu",
                   (unsigned long)(len + octets - 1U));

    return cell_run(cell.priv.command, cell.priv.answer, (uint16_t)(out - cell.priv.answer), "+CMGS:",
                    answer, sizeof(answer), CELL_SMS_MS);
}

/*****************************************************************************************************/
/**
 * @brief Pack as much of a text as one message holds.
 *
 * @param[in,out] text  The text, then what is left of it.
 * @param[in]     wide  true for UCS2.
 * @param[in]     part  true to leave room for the header of a part.
 * @param[out]    body  CELL_SMS_OCTETS bytes.
 * @return Its length with the header, in octets for UCS2 and in septets otherwise.
 */
static uint8_t cell_sms_pack(const char **text, bool wide, bool part, uint8_t *body)
{
    uint32_t   room  = wide ? CELL_SMS_WIDE : CELL_SMS_SEPTETS;
    uint32_t   place = 0U;
    bool       full  = false;
    uint16_t   units[2];
    const char *next;
    uint32_t   count;
    uint32_t   i;

    if (part)
    {
        place = wide ? (CELL_SMS_HEADER / 2U) : CELL_SMS_HEADER_SEPTETS;
    }

    memset(body, 0, CELL_SMS_OCTETS);

    while ((**text != '\0') && !full)
    {
        next  = *text;
        count = cell_sms_units(cell_sms_next(&next), wide, units);

        /* Two that are one character have to be in the same part. */
        full = ((place + count) > room);

        for (i = 0U; (i < count) && !full; i++)
        {
            cell_sms_put(body, place, units[i], wide);
            place++;
        }

        *text = full ? *text : next;
    }

    return (uint8_t)(wide ? (place * 2U) : place);
}

/*****************************************************************************************************/
/**
 * @brief Write one septet, or one character of UCS2.
 *
 * @param[in,out] body   What goes out, with zeros where nothing is yet.
 * @param[in]     place  Its place there, 0 for the first.
 * @param[in]     unit   Its number.
 * @param[in]     wide   true for UCS2.
 */
static void cell_sms_put(uint8_t *body, uint32_t place, uint16_t unit, bool wide)
{
    uint32_t octet = (place * 7U) / 8U;
    uint32_t shift = (place * 7U) % 8U;

    if (wide)
    {
        body[place * 2U]        = (uint8_t)(unit >> 8);
        body[(place * 2U) + 1U] = (uint8_t)unit;
    }
    else
    {
        body[octet] |= (uint8_t)(unit << shift);

        if (shift > 1U)
        {
            /* The rest of it is in the next octet. */
            body[octet + 1U] |= (uint8_t)(unit >> (8U - shift));
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Turn a character into what the network carries.
 *
 * @param[in]  code   Its number in Unicode.
 * @param[in]  wide   true for UCS2.
 * @param[out] units  One or two septets, or characters of UCS2.
 * @return How many, 0 for a character that the alphabet of GSM does not have.
 */
static uint32_t cell_sms_units(uint32_t code, bool wide, uint16_t units[2])
{
    uint32_t count = 0U;
    uint32_t i;

    if (wide && (code >= 0x10000U))
    {
        units[0] = (uint16_t)(0xD800U | ((code - 0x10000U) >> 10));
        units[1] = (uint16_t)(0xDC00U | (code & 0x3FFU));
        count    = 2U;
    }
    else if (wide)
    {
        units[0] = (uint16_t)code;
        count    = 1U;
    }
    else
    {
        for (i = 0U; (i < 128U) && (count == 0U); i++)
        {
            /* The place of the escape has a character for the way in only. */
            if ((cell_sms_alphabet[i] == code) && (i != CELL_SMS_ESCAPE))
            {
                units[0] = (uint16_t)i;
                count    = 1U;
            }
        }

        for (i = 0U; (cell_sms_second[i][1] != 0U) && (count == 0U); i++)
        {
            if (cell_sms_second[i][1] == code)
            {
                units[0] = CELL_SMS_ESCAPE;
                units[1] = cell_sms_second[i][0];
                count    = 2U;
            }
        }
    }

    return count;
}

/*****************************************************************************************************/
/**
 * @brief See whether a text has a character that the alphabet of GSM does not have.
 *
 * @param[in] text  The text.
 * @return true when it has to go in UCS2.
 */
static bool cell_sms_is_wide(const char *text)
{
    const char *next = text;
    bool       wide  = false;
    uint16_t   units[2];

    while ((*next != '\0') && !wide)
    {
        wide = (cell_sms_units(cell_sms_next(&next), false, units) == 0U);
    }

    return wide;
}

/*****************************************************************************************************/
/**
 * @brief Read one character of UTF-8.
 *
 * @param[in,out] text  Where it begins, then where the next one does.
 * @return Its number in Unicode, or that of a question mark when it is broken.
 */
static uint32_t cell_sms_next(const char **text)
{
    const uint8_t *next = (const uint8_t *)*text;
    uint32_t      code  = *next;
    uint32_t      more  = (code < 0x80U) ? 0U : (code < 0xE0U) ? 1U : (code < 0xF0U) ? 2U : 3U;

    /* The first byte has the fewer bits, the more come after it. */
    code = (more > 0U) ? (code & (0x3FU >> more)) : code;
    next++;

    /* The end of the text is none of these, so it is never passed. */
    while ((more > 0U) && ((*next & 0xC0U) == 0x80U))
    {
        code = (code << 6) | (*next & 0x3FU);
        next++;
        more--;
    }

    *text = (const char *)next;

    return ((more > 0U) || (code > 0x10FFFFU)) ? (uint32_t)CELL_SMS_UNKNOWN : code;
}

/*****************************************************************************************************/
/**
 * @brief See whether a message can go to a number.
 *
 * @param[in] number  The number.
 * @return true for 1 to 20 digits, with or without a plus in front.
 */
static bool cell_sms_is_number(const char *number)
{
    const char *next = (number[0] == '+') ? &number[1] : number;
    size_t     len   = strlen(next);

    return (len > 0U) && (len <= CELL_SMS_DIGITS) && (strspn(next, "0123456789") == len);
}

/*****************************************************************************************************/
/**
 * @brief Read the message in one place, and get it ready for the user once it is whole.
 *
 * @param[in] index  Where it lies.
 */
static void cell_sms_fetch(uint8_t index)
{
    cell_sms_part_t *row = NULL;
    cell_sms_head_t head;
    size_t          len = 0U;
    uint32_t        i;
    cell_err_t      err = cell_sms_read(index, &head);

    if (err == CELL_SMS_NOTHING)
    {
        /* An empty place, or one with a message that did not come in. */
    }
    else if (err != CELL_ERR_NONE)
    {
        /* It could not be read now. */
        cell_sms_mark(index);
    }
    else if (head.part.total == 0U)
    {
        cell.priv.sms.text[0]  = '\0';
        cell.priv.sms.complete = cell_sms_unpack(&head, &len);

        /* Gone before the user sees it. One that makes the device restart would be found again, and
           do so for ever. */
        cell_sms_delete(index);
        cell.priv.sms_ready = true;
    }
    else if (cell_sms_find(&head.part, head.part.part) != NULL)
    {
        /* The network brought it twice. */
        if (cell_sms_find(&head.part, head.part.part)->index != index)
        {
            cell_sms_delete(index);
        }
    }
    else
    {
        /* A part stays on the SIM card until all of them are there. */
        for (i = 0U; (i < CELL_SMS_PARTS) && (row == NULL); i++)
        {
            row = (cell.priv.sms_parts[i].total == 0U) ? &cell.priv.sms_parts[i] : NULL;
        }

        if (row != NULL)
        {
            *row       = head.part;
            row->index = index;
            row->start = HAL_GetTick();

            for (i = 1U; (i <= head.part.total) && (cell_sms_find(&head.part, (uint8_t)i) != NULL); i++)
            {
                /* This one is there. */
            }

            if (i > head.part.total)
            {
                cell_sms_join(row);
            }
        }
        else
        {
            /* No row is free. The message that began first has to go as it is, and this part is read
               again after it. */
            row = &cell.priv.sms_parts[0];

            for (i = 1U; i < CELL_SMS_PARTS; i++)
            {
                if ((cell.priv.sms_parts[i].start - row->start) > (UINT32_MAX / 2U))
                {
                    row = &cell.priv.sms_parts[i];
                }
            }

            cell_sms_mark(index);
            cell_sms_join(row);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Read what is in one place: who sent it and when into cell.priv.sms, and where its text is.
 *
 * @param[in]  index  The place.
 * @param[out] head   What it is. Its text is good until the next command.
 * @return CELL_ERR_NONE, CELL_SMS_NOTHING when no message that came in is there, or another CELL_ERR_
 *         value.
 */
static cell_err_t cell_sms_read(uint8_t index, cell_sms_head_t *head)
{
    cell_err_t err = cell_send("OK", CELL_ANSWER_MS, "AT+CMGR=%u", index);
    const char *line = cell_find("+CMGR:");
    const char *pdu  = &line[strcspn(line, "\n")];
    uint32_t   octets;
    uint32_t   at;
    uint32_t   scheme;
    uint32_t   length;

    memset(head, 0, sizeof(*head));

    if (err == CELL_ERR_NONE)
    {
        err    = CELL_SMS_NOTHING;
        pdu   += (*pdu == '\n') ? 1 : 0;
        octets = strspn(pdu, "0123456789ABCDEFabcdef") / 2U;

        /* The number of the centre, the kind, then the number of the sender. */
        at = (octets > 0U) ? (1U + cell_hex(pdu)) : 0U;

        /* 0 and 1 are those that came in. The others are the user's own. */
        if ((cell_int(line, 0U) <= 1) && (at > 0U) && ((at + 3U) <= octets) &&
            ((cell_hex(&pdu[at * 2U]) & 0x03U) == CELL_SMS_DELIVER))
        {
            head->has_header = ((cell_hex(&pdu[at * 2U]) & CELL_SMS_HAS_HEADER) != 0U);
            length           = cell_hex(&pdu[(at + 1U) * 2U]);
            scheme           = cell_hex(&pdu[(at + 2U) * 2U]);

            /* Then ten octets: the protocol, the alphabet, the time and the length of the text. */
            if ((at + 13U + ((length + 1U) / 2U)) <= octets)
            {
                cell_sms_sender(&pdu[(at + 3U) * 2U], length, scheme);
                at    += 3U + ((length + 1U) / 2U);
                scheme = cell_hex(&pdu[(at + 1U) * 2U]);
                length = cell_hex(&pdu[(at + 9U) * 2U]);
                cell_sms_stamp(&pdu[(at + 2U) * 2U]);

                head->text = &pdu[(at + 10U) * 2U];
                octets    -= at + 10U;

                /* The two kinds of schemes for a text. All others are the alphabet of GSM. */
                if (((scheme & 0x8CU) == 0x08U) || ((scheme & 0xF0U) == 0xE0U))
                {
                    head->alphabet = CELL_SMS_UCS2;
                }
                else if (((scheme & 0x8CU) == 0x04U) || ((scheme & 0xF4U) == 0xF4U))
                {
                    head->alphabet = CELL_SMS_BYTE;
                }
                else
                {
                    head->alphabet = CELL_SMS_GSM;
                }

                if (((head->alphabet == CELL_SMS_GSM) ? (((length * 7U) + 7U) / 8U) : length) <= octets)
                {
                    cell_sms_header(head, length);
                    err = CELL_ERR_NONE;
                }
            }
        }
    }

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Read the number of the sender, or the name in its place.
 *
 * @param[in] digits  Where it begins.
 * @param[in] length  Digits, four bits each.
 * @param[in] type    The kind of number.
 */
static void cell_sms_sender(const char *digits, uint32_t length, uint32_t type)
{
    char     *number = cell.priv.sms.number;
    size_t   len     = 0U;
    uint32_t digit;
    uint32_t i;

    number[0] = '\0';

    if ((type & 0x70U) == 0x50U)
    {
        /* A name, in septets. */
        (void)cell_sms_letters(digits, 0U, (length * 4U) / 7U, number, sizeof(cell.priv.sms.number),
                               &len);
    }
    else
    {
        if ((type & 0x70U) == 0x10U)
        {
            (void)cell_utf8(number, sizeof(cell.priv.sms.number), &len, '+');
        }

        for (i = 0U; i < length; i++)
        {
            /* The second one of each octet comes first. */
            digit = ((i % 2U) == 0U) ? (cell_hex(&digits[i]) & 0x0FU) : (cell_hex(&digits[i - 1U]) >> 4);
            (void)cell_utf8(number, sizeof(cell.priv.sms.number), &len,
                            (uint32_t)"0123456789*#abc "[digit]);
        }
    }
}

/*****************************************************************************************************/
/**
 * @brief Read the time of a message.
 *
 * @param[in] digits  Where it begins.
 */
static void cell_sms_stamp(const char *digits)
{
    cell_time_t *time = &cell.priv.sms.time;
    uint8_t     zone  = cell_hex(&digits[12]);

    time->year   = 2000U + cell_sms_two(&digits[0]);
    time->month  = cell_sms_two(&digits[2]);
    time->day    = cell_sms_two(&digits[4]);
    time->hour   = cell_sms_two(&digits[6]);
    time->minute = cell_sms_two(&digits[8]);
    time->second = cell_sms_two(&digits[10]);

    /* The highest bit of its first digit is a minus. */
    time->zone = (int8_t)(((zone & 0x07U) * 10U) + (zone >> 4));
    time->zone = ((zone & 0x08U) != 0U) ? (int8_t)-time->zone : time->zone;
}

/*****************************************************************************************************/
/**
 * @brief Read an octet with two decimal digits, the first one low.
 *
 * @param[in] digits  Where it is.
 * @return The number.
 */
static uint8_t cell_sms_two(const char *digits)
{
    uint8_t octet = cell_hex(digits);

    return (uint8_t)(((octet & 0x0FU) * 10U) + (octet >> 4));
}

/*****************************************************************************************************/
/**
 * @brief See which part of a long message it is, and where the text begins behind that.
 *
 * @param[in,out] head    The message, with its text and alphabet.
 * @param[in]     length  The length it gives for its text: septets for GSM, octets for the others.
 */
static void cell_sms_header(cell_sms_head_t *head, uint32_t length)
{
    uint32_t   octets = (head->alphabet == CELL_SMS_GSM) ? (((length * 7U) + 7U) / 8U) : length;
    uint32_t   size   = head->has_header ? (1U + cell_hex(head->text)) : 0U;
    uint32_t   at     = 1U;
    uint32_t   hash   = 0U;
    const char *next;
    uint32_t   kind;

    /* Not more than there is, whatever it says. */
    size = (size < octets) ? size : octets;

    /* Elements, each with its kind and its length. 0 and 8 have the reference, how many and which. */
    while ((at + 2U) < size)
    {
        next = &head->text[at * 2U];
        kind = cell_hex(next);

        if (((kind == 0x00U) || (kind == 0x08U)) && ((at + ((kind == 0U) ? 5U : 6U)) <= size))
        {
            head->part.ref   = cell_hex(&next[4]);
            head->part.ref   = (kind == 0U) ? head->part.ref
                                            : (uint16_t)((head->part.ref << 8) | cell_hex(&next[6]));
            next             = (kind == 0U) ? next : &next[2];
            head->part.total = cell_hex(&next[6]);
            head->part.part  = cell_hex(&next[8]);
        }

        at += 2U + cell_hex(&head->text[(at * 2U) + 2U]);
    }

    /* A long one with one part is not long. */
    if ((head->part.total < 2U) || (head->part.part == 0U) || (head->part.part > head->part.total))
    {
        head->part.total = 0U;
    }

    /* Two senders may use the same reference at the same time. */
    for (next = cell.priv.sms.number; *next != '\0'; next++)
    {
        hash = (hash * 31U) + (uint8_t)*next;
    }

    head->part.sender = hash;

    if (head->alphabet == CELL_SMS_GSM)
    {
        /* Septets are counted from the header on, and the text begins with a whole one. */
        head->first = (uint16_t)(((size * 8U) + 6U) / 7U);
        head->end   = (uint16_t)length;
    }
    else
    {
        head->text = &head->text[size * 2U];
        head->end  = (uint16_t)((size < length) ? (length - size) : 0U);
        head->end  = (head->alphabet == CELL_SMS_UCS2) ? (head->end / 2U) : head->end;
    }
}

/*****************************************************************************************************/
/**
 * @brief Add the text of a message to that in cell.priv.sms.
 *
 * @param[in]     head  The message.
 * @param[in,out] len   The length of the text there.
 * @return true when all of it fitted.
 */
static bool cell_sms_unpack(const cell_sms_head_t *head, size_t *len)
{
    char     *text = cell.priv.sms.text;
    bool     fits  = true;
    uint32_t i;

    if (head->alphabet == CELL_SMS_UCS2)
    {
        fits = cell_ucs2(text, CELL_SMS_SIZE, len, head->text, head->end);
    }
    else if (head->alphabet == CELL_SMS_BYTE)
    {
        for (i = 0U; (i < head->end) && fits; i++)
        {
            fits = cell_utf8(text, CELL_SMS_SIZE, len, cell_hex(&head->text[i * 2U]));
        }
    }
    else
    {
        fits = cell_sms_letters(head->text, head->first, head->end, text, CELL_SMS_SIZE, len);
    }

    return fits;
}

/*****************************************************************************************************/
/**
 * @brief Add characters of the alphabet of GSM to a text in UTF-8.
 *
 * @param[in]     digits  The octets they are packed in, in hexadecimal digits.
 * @param[in]     first   The first one.
 * @param[in]     end     The one behind the last.
 * @param[in,out] out     The text.
 * @param[in]     size    The room there.
 * @param[in,out] len     Its length.
 * @return true when all of them fitted.
 */
static bool cell_sms_letters(const char *digits, uint32_t first, uint32_t end, char *out, size_t size,
                             size_t *len)
{
    bool     escaped = false;
    bool     fits    = true;
    uint32_t octet;
    uint32_t shift;
    uint32_t letter;
    uint32_t code;
    uint32_t i;
    uint32_t k;

    for (i = first; (i < end) && fits; i++)
    {
        octet  = (i * 7U) / 8U;
        shift  = (i * 7U) % 8U;
        letter = (uint32_t)cell_hex(&digits[octet * 2U]) >> shift;

        if (shift > 1U)
        {
            letter |= (uint32_t)cell_hex(&digits[(octet + 1U) * 2U]) << (8U - shift);
        }

        letter &= 0x7FU;
        code    = cell_sms_alphabet[letter];

        if (escaped)
        {
            /* One that is not in the second table is meant to be shown as in the first. */
            for (k = 0U; cell_sms_second[k][1] != 0U; k++)
            {
                code = (cell_sms_second[k][0] == letter) ? cell_sms_second[k][1] : code;
            }
        }

        escaped = !escaped && (letter == CELL_SMS_ESCAPE);
        fits    = escaped || cell_utf8(out, size, len, code);
    }

    return fits;
}

/*****************************************************************************************************/
/**
 * @brief Put a long message together from the parts that are there, and get it ready for the user.
 *
 * @param[in] like  One of its parts.
 */
static void cell_sms_join(const cell_sms_part_t *like)
{
    cell_sms_part_t all   = *like;
    size_t          len   = 0U;
    bool            whole = true;
    bool            fits  = true;
    cell_sms_part_t *row;
    cell_sms_head_t head;
    cell_err_t      err;
    uint32_t        part;

    cell.priv.sms.text[0] = '\0';

    for (part = 1U; part <= all.total; part++)
    {
        row = cell_sms_find(&all, (uint8_t)part);
        err = (row != NULL) ? cell_sms_read(row->index, &head) : CELL_SMS_NOTHING;

        whole = whole && (err == CELL_ERR_NONE);

        if (err == CELL_ERR_NONE)
        {
            /* After one that did not fit nothing more does. */
            fits = fits && cell_sms_unpack(&head, &len);
            cell_sms_delete(row->index);
        }
        else if (err != CELL_SMS_NOTHING)
        {
            /* It is there, and is read again as one that has just come. */
            cell_sms_mark(row->index);
        }
        else
        {
            /* It never came. */
        }

        if (row != NULL)
        {
            row->total = 0U;
        }
    }

    /* Somebody else may have emptied the SIM card. */
    cell.priv.sms.complete = whole && fits;
    cell.priv.sms_ready    = (len > 0U);
}

/*****************************************************************************************************/
/**
 * @brief Find a part of a long message among those that wait.
 *
 * @param[in] like  Any part of it.
 * @param[in] part  Which one.
 * @return Its row, or NULL.
 */
static cell_sms_part_t *cell_sms_find(const cell_sms_part_t *like, uint8_t part)
{
    cell_sms_part_t *row = NULL;
    cell_sms_part_t *next;
    uint32_t        i;

    for (i = 0U; (i < CELL_SMS_PARTS) && (row == NULL); i++)
    {
        next = &cell.priv.sms_parts[i];
        row  = ((next->total == like->total) && (next->ref == like->ref) &&
                (next->sender == like->sender) && (next->part == part))
                   ? next
                   : NULL;
    }

    return row;
}

/*****************************************************************************************************/
/**
 * @brief Take a message off the SIM card.
 *
 * @param[in] index  Where it lies.
 */
static void cell_sms_delete(uint8_t index)
{
    (void)cell_send("OK", CELL_ANSWER_MS, "AT+CMGD=%u", index);
}

/*****************************************************************************************************/
/**
 * @brief Note a place that may have a message.
 *
 * @param[in] index  The place.
 */
static void cell_sms_mark(uint8_t index)
{
    cell.priv.sms_waiting[index / 8U] |= (uint8_t)(1U << (index % 8U));
}

#endif /* CELL_USE_SMS */
