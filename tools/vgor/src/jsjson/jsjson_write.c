/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "pl.h"
#include "u_sstream_ex.h"
#include "jsjson.h"

#define JSJSON_DIGITS_MAX 32

static void jsjsonPutZeros(U_SStream *ss, int32_t count)
{
    int32_t i;

    for (i = 0; i < count; i++)
        U_sstream_put_char(ss, '0');
}

void JsJson_PutNumber(U_SStream *ss, double value)
{
    char digits[JSJSON_DIGITS_MAX];
    uint32_t k;
    int32_t n;

    if (value != value)
    {
        U_sstream_put_str(ss, "NaN");
        return;
    }

    if (value == 0.0)
    {
        U_sstream_put_char(ss, '0');
        return;
    }

    if (value == Pl_Infinity() || value == -Pl_Infinity())
    {
        if (value < 0.0)
            U_sstream_put_char(ss, '-');

        U_sstream_put_str(ss, "Infinity");
        return;
    }

    if (value < 0.0)
    {
        U_sstream_put_char(ss, '-');
        value = -value;
    }

    if (Pl_ShortestDigits(value, digits, sizeof(digits), &k, &n) != DC_OK)
    {
        U_sstream_put_str(ss, "null");
        return;
    }

    if ((int32_t)k <= n && n <= 21)
    {
        U_sstream_put_strn(ss, digits, k);
        jsjsonPutZeros(ss, n - (int32_t)k);
    }
    else if (n > 0 && n <= 21)
    {
        U_sstream_put_strn(ss, digits, (unsigned)n);
        U_sstream_put_char(ss, '.');
        U_sstream_put_strn(ss, digits + n, k - (uint32_t)n);
    }
    else if (n > -6 && n <= 0)
    {
        U_sstream_put_str(ss, "0.");
        jsjsonPutZeros(ss, -n);
        U_sstream_put_strn(ss, digits, k);
    }
    else
    {
        U_sstream_put_char(ss, digits[0]);

        if (k > 1)
        {
            U_sstream_put_char(ss, '.');
            U_sstream_put_strn(ss, digits + 1, k - 1);
        }

        U_sstream_put_char(ss, 'e');

        if (n - 1 >= 0)
            U_sstream_put_char(ss, '+');

        U_sstream_put_long(ss, n - 1);
    }
}

void JsJson_PutString(U_SStream *ss, DcStr text)
{
    static const char hex[] = "0123456789abcdef";
    uint8_t c;
    uint32_t i;

    U_sstream_put_char(ss, '"');

    for (i = 0; i < text.length; i++)
    {
        c = (uint8_t)text.text[i];

        if (c == '"' || c == '\\')
        {
            U_sstream_put_char(ss, '\\');
            U_sstream_put_char(ss, (char)c);
        }
        else if (c == '\b')
        {
            U_sstream_put_str(ss, "\\b");
        }
        else if (c == '\f')
        {
            U_sstream_put_str(ss, "\\f");
        }
        else if (c == '\n')
        {
            U_sstream_put_str(ss, "\\n");
        }
        else if (c == '\r')
        {
            U_sstream_put_str(ss, "\\r");
        }
        else if (c == '\t')
        {
            U_sstream_put_str(ss, "\\t");
        }
        else if (c < 0x20)
        {
            U_sstream_put_str(ss, "\\u00");
            U_sstream_put_char(ss, hex[c >> 4]);
            U_sstream_put_char(ss, hex[c & 0x0F]);
        }
        else
        {
            U_sstream_put_char(ss, (char)c);
        }
    }

    U_sstream_put_char(ss, '"');
}
