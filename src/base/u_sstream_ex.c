/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_sstream_ex.h"

#define U_SSTREAM_U64_MAX 0xffffffffffffffffULL

static const char s_hexUpper[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                                    '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};
static const char s_hexLower[16] = {'0', '1', '2', '3', '4', '5', '6', '7',
                                    '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};

void U_sstream_init_read(U_SStream *ss, const char *str, unsigned len)
{
    U_sstream_init(ss, (void *)str, len);

    if (str && len == 0)
        ss->status = U_SSTREAM_OK;
}

/* 1 when len octets and the terminator fit; else the status says so. */
static int uSstreamFits(U_SStream *ss, unsigned len)
{
    if (ss->status != U_SSTREAM_OK)
        return 0;

    if (ss->pos >= ss->len || len >= ss->len - ss->pos)
    {
        ss->status = U_SSTREAM_ERR_NO_SPACE;
        return 0;
    }

    return 1;
}

void U_sstream_put_char(U_SStream *ss, char c)
{
    if (!uSstreamFits(ss, 1))
        return;

    ss->str[ss->pos] = c;
    ss->pos++;
    ss->str[ss->pos] = '\0';
}

void U_sstream_put_strn(U_SStream *ss, const char *str, unsigned len)
{
    unsigned i;

    if (!uSstreamFits(ss, len))
        return;

    for (i = 0; i < len; i++)
        ss->str[ss->pos + i] = str[i];

    ss->pos += len;
    ss->str[ss->pos] = '\0';
}

void U_sstream_put_hex_u64(U_SStream *ss, unsigned long long value, unsigned digits, int isUpper)
{
    char text[U_SSTREAM_HEX_DIGITS_MAX];
    const char *table = s_hexLower;
    unsigned count = 0;

    if (isUpper)
        table = s_hexUpper;

    if (digits > U_SSTREAM_HEX_DIGITS_MAX)
        digits = U_SSTREAM_HEX_DIGITS_MAX;

    /* the digits from the last, then as many 0 as the width wants */
    do
    {
        text[U_SSTREAM_HEX_DIGITS_MAX - 1 - count] = table[value & 0x0f];
        count++;
        value >>= 4;
    } while (value != 0);

    while (count < digits)
    {
        text[U_SSTREAM_HEX_DIGITS_MAX - 1 - count] = '0';
        count++;
    }

    U_sstream_put_strn(ss, text + U_SSTREAM_HEX_DIGITS_MAX - count, count);
}

void U_sstream_put_utf8(U_SStream *ss, unsigned long codepoint)
{
    char octets[4];

    if (codepoint > 0x10ffff)
        codepoint = 0xfffd;

    if (codepoint < 0x80)
    {
        octets[0] = (char)codepoint;
        U_sstream_put_strn(ss, octets, 1);
    }
    else if (codepoint < 0x800)
    {
        octets[0] = (char)(0xc0 | (codepoint >> 6));
        octets[1] = (char)(0x80 | (codepoint & 0x3f));
        U_sstream_put_strn(ss, octets, 2);
    }
    else if (codepoint < 0x10000)
    {
        octets[0] = (char)(0xe0 | (codepoint >> 12));
        octets[1] = (char)(0x80 | ((codepoint >> 6) & 0x3f));
        octets[2] = (char)(0x80 | (codepoint & 0x3f));
        U_sstream_put_strn(ss, octets, 3);
    }
    else
    {
        octets[0] = (char)(0xf0 | (codepoint >> 18));
        octets[1] = (char)(0x80 | ((codepoint >> 12) & 0x3f));
        octets[2] = (char)(0x80 | ((codepoint >> 6) & 0x3f));
        octets[3] = (char)(0x80 | (codepoint & 0x3f));
        U_sstream_put_strn(ss, octets, 4);
    }
}

void U_sstream_put_mac_address(U_SStream *ss, unsigned long long mac)
{
    char text[U_SSTREAM_MAC_ADDRESS_LEN];
    unsigned octet;
    unsigned i;

    for (i = 0; i < 8; i++)
    {
        octet = (unsigned)(mac >> (56 - 8 * i)) & 0xff;
        text[3 * i] = s_hexLower[octet >> 4];
        text[3 * i + 1] = s_hexLower[octet & 0x0f];

        if (i < 7)
            text[3 * i + 2] = ':';
    }

    U_sstream_put_strn(ss, text, U_SSTREAM_MAC_ADDRESS_LEN);
}

unsigned char U_sstream_get_hex_byte(U_SStream *ss)
{
    unsigned value = 0;
    unsigned i;
    int digit;

    if (ss->status != U_SSTREAM_OK)
        return 0;

    for (i = 0; i < 2 && ss->pos < ss->len; i++)
    {
        digit = U_digit_value(ss->str[ss->pos], 16);

        if (digit < 0)
            break;

        value = (value << 4) | (unsigned)digit;
        ss->pos++;
    }

    return (unsigned char)value;
}

int U_digit_value(char c, unsigned base)
{
    int value;

    if (c >= '0' && c <= '9')
        value = c - '0';
    else if (c >= 'a' && c <= 'z')
        value = c - 'a' + 10;
    else if (c >= 'A' && c <= 'Z')
        value = c - 'A' + 10;
    else
        return -1;

    if ((unsigned)value >= base)
        return -1;

    return value;
}

unsigned long long U_strtou64(const char *s, unsigned len, unsigned base, const char **endp, int *err)
{
    unsigned long long value = 0;
    unsigned i;
    int digit;

    *err = 0;

    if (base < 2 || base > 36)
        len = 0;

    for (i = 0; i < len; i++)
    {
        digit = U_digit_value(s[i], base);

        if (digit < 0)
            break;

        if (value > (U_SSTREAM_U64_MAX - (unsigned)digit) / base)
            *err = 0x02;

        value = value * base + (unsigned)digit;
    }

    *endp = s + i;

    if (i == 0)
        *err = 0x01;

    if (*err != 0)
        return 0;

    return value;
}

unsigned long long U_sstream_get_u64(U_SStream *ss, unsigned base)
{
    unsigned long long value;
    const char *start;
    const char *end;
    int err;

    if (ss->status != U_SSTREAM_OK || ss->pos > ss->len)
        return 0;

    start = ss->str + ss->pos;
    value = U_strtou64(start, ss->len - ss->pos, base, &end, &err);
    ss->pos += (unsigned)(end - start);

    if (err == 0x01)
        ss->status = U_SSTREAM_ERR_INVALID;
    else if (err == 0x02)
        ss->status = U_SSTREAM_ERR_RANGE;

    return value;
}
