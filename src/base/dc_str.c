/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_str.h"
#include "dc_mem.h"
#include "u_bstream_ex.h"

static char dcStrFold(char c)
{
    if (c >= 'A' && c <= 'Z')
        return (char)(c - 'A' + 'a');

    return c;
}

DcStr DcStr_Make(const char *text, uint32_t length)
{
    DcStr str;

    str.text = text;
    str.length = length;
    return str;
}

DcStr DcStr_Bounded(const char *text, uint32_t max)
{
    return DcStr_Make(text, Dc_strnlen(text, max));
}

int DcStr_Equal(DcStr a, DcStr b)
{
    return a.length == b.length && Dc_memcmp(a.text, b.text, a.length) == 0;
}

int DcStr_EqualText(DcStr text, const char *other)
{
    uint32_t i;

    for (i = 0; i < text.length; i++)
    {
        if (other[i] == '\0' || other[i] != text.text[i])
            return 0;
    }

    return other[i] == '\0';
}

static int dcStrHexDigit(char c, uint8_t *out)
{
    if (c >= '0' && c <= '9')
        *out = (uint8_t)(c - '0');
    else if (c >= 'a' && c <= 'f')
        *out = (uint8_t)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F')
        *out = (uint8_t)(c - 'A' + 10);
    else
        return 0;

    return 1;
}

DcStatus DcStr_HexOctets(DcStr text, uint8_t *out, uint32_t cap, uint32_t *written)
{
    uint32_t digits = 0;
    uint32_t count;
    uint32_t at;
    uint8_t digit;
    uint32_t i;

    for (i = 0; i < text.length; i++)
        digits += (uint32_t)dcStrHexDigit(text.text[i], &digit);

    count = (digits + 1) / 2;

    if (count > cap)
        return DC_ERR_NO_SPACE;

    Dc_memset(out, 0, count);
    at = 0;

    /* from the last digit, the low nibble first */
    for (i = text.length; i > 0; i--)
    {
        if (!dcStrHexDigit(text.text[i - 1], &digit))
            continue;

        if (at % 2 == 0)
            out[count - 1 - at / 2] = digit;
        else
            out[count - 1 - at / 2] |= (uint8_t)(digit << 4);

        at++;
    }

    *written = count;
    return DC_OK;
}

int DcStr_EqualCaseless(DcStr a, DcStr b)
{
    uint32_t i;

    if (a.length != b.length)
        return 0;

    for (i = 0; i < a.length; i++)
    {
        if (dcStrFold(a.text[i]) != dcStrFold(b.text[i]))
            return 0;
    }

    return 1;
}

/* 1 for the white space QString::trimmed takes off, of ASCII */
static int dcStrIsSpace(char c)
{
    return c == ' ' || (c >= 0x09 && c <= 0x0d);
}

DcStr DcStr_Trimmed(DcStr text)
{
    while (text.length > 0 && dcStrIsSpace(text.text[0]))
    {
        text.text++;
        text.length--;
    }

    while (text.length > 0 && dcStrIsSpace(text.text[text.length - 1]))
        text.length--;

    return text;
}

int DcStr_StartsWith(DcStr text, DcStr prefix)
{
    return prefix.length <= text.length && Dc_memcmp(text.text, prefix.text, prefix.length) == 0;
}

int DcStr_EndsWith(DcStr text, DcStr suffix)
{
    return suffix.length <= text.length &&
           Dc_memcmp(text.text + text.length - suffix.length, suffix.text, suffix.length) == 0;
}

int DcStr_Contains(DcStr text, DcStr word)
{
    return word.length == 0 || DcStr_IndexOf(text, 0, word) < text.length;
}

uint32_t DcStr_IndexOf(DcStr text, uint32_t from, DcStr word)
{
    uint32_t i;

    for (i = from; word.length <= text.length && i <= text.length - word.length; i++)
    {
        if (Dc_memcmp(text.text + i, word.text, word.length) == 0)
            return i;
    }

    return text.length;
}

int DcStr_Compare(DcStr a, DcStr b)
{
    uint32_t shorter = a.length;
    int order;

    if (b.length < shorter)
        shorter = b.length;

    order = Dc_memcmp(a.text, b.text, shorter);

    if (order != 0)
        return order;

    if (a.length == b.length)
        return 0;

    if (a.length < b.length)
        return -1;

    return 1;
}

int DcStr_Split(DcStr *rest, char separator, DcStr *field)
{
    uint32_t i;

    if (!rest->text)
        return 0;

    for (i = 0; i < rest->length && rest->text[i] != separator; i++)
    {
    }

    *field = DcStr_Make(rest->text, i);

    /* past the last field the rest is none, so that an empty last field is still one */
    if (i == rest->length)
        *rest = DcStr_Make(0, 0);
    else
        *rest = DcStr_Make(rest->text + i + 1, rest->length - i - 1);

    return 1;
}

/* The range Table 3-7 allows the second octet after a lead; 0 for no lead. */
static uint32_t dcStrUtf8Lead(uint8_t lead, uint8_t *low, uint8_t *high)
{
    *low = 0x80;
    *high = 0xbf;

    if (lead >= 0xc2 && lead <= 0xdf)
        return 2;

    if (lead == 0xe0)
        *low = 0xa0;
    else if (lead == 0xed)
        *high = 0x9f;

    if (lead >= 0xe0 && lead <= 0xef)
        return 3;

    if (lead == 0xf0)
        *low = 0x90;
    else if (lead == 0xf4)
        *high = 0x8f;

    if (lead >= 0xf0 && lead <= 0xf4)
        return 4;

    return 0;
}

uint32_t DcStr_Utf8Sequence(DcStr text, uint32_t at, int *isWhole)
{
    uint8_t lead = (uint8_t)text.text[at];
    uint8_t low;
    uint8_t high;
    uint8_t octet;
    uint32_t length;
    uint32_t i;

    *isWhole = 1;

    if (lead < 0x80)
        return 1;

    length = dcStrUtf8Lead(lead, &low, &high);
    *isWhole = 0;

    if (length == 0)
        return 1;

    /* each following octet in its range, the first in the lead's own */
    for (i = 1; i < length; i++)
    {
        if (at + i >= text.length)
            return i;

        octet = (uint8_t)text.text[at + i];

        if (octet < low || octet > high)
            return i;

        low = 0x80;
        high = 0xbf;
    }

    *isWhole = 1;
    return length;
}

uint32_t DcStr_Utf16Length(DcStr text)
{
    uint32_t units = 0;
    uint32_t at = 0;
    uint32_t octets;
    int isWhole;

    while (at < text.length)
    {
        octets = DcStr_Utf8Sequence(text, at, &isWhole);
        units++;

        if (octets == 4)
            units++;

        at += octets;
    }

    return units;
}

DcStatus DcText_Set(uint8_t *field, uint32_t size, DcStr value)
{
    U_BStream bs;
    uint32_t prefix = (uint32_t)U_bstream_leb128_u32_size(value.length);

    if (value.length >= size || size - value.length < prefix + 1)
        return DC_ERR_NO_SPACE;

    U_bstream_init(&bs, field, size);
    U_bstream_put_leb128_u32(&bs, value.length);
    U_bstream_put_bytes(&bs, value.text, value.length);
    U_bstream_put_u8(&bs, 0);
    return DC_OK;
}

DcStr DcText_Get(const uint8_t *field, uint32_t size)
{
    U_BStream bs;
    uint32_t length;
    uint32_t prefix;

    U_bstream_init_read(&bs, field, size);
    length = (uint32_t)U_bstream_get_leb128_u32(&bs);
    prefix = (uint32_t)U_bstream_pos(&bs);

    if (bs.status != U_BSTREAM_OK || length >= size - prefix || field[prefix + length] != 0)
        return DcStr_Make("", 0);

    return DcStr_Make((const char *)field + prefix, length);
}
