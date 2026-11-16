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

int DcStr_StartsWith(DcStr text, DcStr prefix)
{
    return prefix.length <= text.length && Dc_memcmp(text.text, prefix.text, prefix.length) == 0;
}

int DcStr_EndsWith(DcStr text, DcStr suffix)
{
    return suffix.length <= text.length &&
           Dc_memcmp(text.text + text.length - suffix.length, suffix.text, suffix.length) == 0;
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

DcStatus DcText_Set(char *field, uint32_t size, DcStr value)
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

DcStr DcText_Get(const char *field, uint32_t size)
{
    U_BStream bs;
    uint32_t length;
    uint32_t prefix;

    U_bstream_init_read(&bs, field, size);
    length = (uint32_t)U_bstream_get_leb128_u32(&bs);
    prefix = (uint32_t)U_bstream_pos(&bs);

    if (bs.status != U_BSTREAM_OK || length >= size - prefix || field[prefix + length] != '\0')
        return DcStr_Make("", 0);

    return DcStr_Make(field + prefix, length);
}
