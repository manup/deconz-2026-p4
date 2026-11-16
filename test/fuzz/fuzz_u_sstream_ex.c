/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The additions to u_sstream over any text and values.

   Held: a number read in any base is the C library's strtoull of the same digits, an
   error exactly when there is no digit or the value passes 2^64 - 1, and the position
   past the digits either way. A value written in hex, of any width and case, reads
   back as itself with at least that many digits. A put into a buffer of any size
   either fits whole and terminated or writes nothing, the status saying so. */

#include <errno.h>
#include <string.h>
#include "fuzz.h"
#include "u_sstream_ex.h"

#define FUZZ_TEXT_MAX 48

static void fuzzNumber(const char *text, unsigned length, unsigned base)
{
    char copy[FUZZ_TEXT_MAX + 1];
    unsigned long long expected;
    unsigned long long value;
    unsigned digits = 0;
    U_SStream ss;
    char *end;

    while (digits < length && U_digit_value(text[digits], base) >= 0)
        digits++;

    memcpy(copy, text, digits);
    copy[digits] = '\0';
    errno = 0;
    expected = strtoull(copy, &end, (int)base);

    U_sstream_init_read(&ss, text, length);
    value = U_sstream_get_u64(&ss, base);
    FUZZ_REQUIRE(U_sstream_pos(&ss) == digits);

    if (digits == 0)
        FUZZ_REQUIRE(ss.status == U_SSTREAM_ERR_INVALID && value == 0);
    else if (errno == ERANGE)
        FUZZ_REQUIRE(ss.status == U_SSTREAM_ERR_RANGE && value == 0);
    else
        FUZZ_REQUIRE(ss.status == U_SSTREAM_OK && value == expected);
}

static void fuzzHex(unsigned long long value, unsigned width, int isUpper)
{
    char text[U_SSTREAM_HEX_DIGITS_MAX + 1];
    U_SStream ss;
    unsigned i;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_hex_u64(&ss, value, width, isUpper);
    FUZZ_REQUIRE(ss.status == U_SSTREAM_OK && text[U_sstream_pos(&ss)] == '\0');
    FUZZ_REQUIRE(U_sstream_pos(&ss) >= width && U_sstream_pos(&ss) <= U_SSTREAM_HEX_DIGITS_MAX);

    for (i = 0; i < U_sstream_pos(&ss); i++)
        FUZZ_REQUIRE((text[i] >= '0' && text[i] <= '9') || (isUpper && text[i] >= 'A' && text[i] <= 'F') ||
                     (!isUpper && text[i] >= 'a' && text[i] <= 'f'));

    FUZZ_REQUIRE(U_sstream_pos(&ss) == width || U_sstream_pos(&ss) == 1 || text[0] != '0');
    U_sstream_init_read(&ss, text, (unsigned)strlen(text));
    FUZZ_REQUIRE(U_sstream_get_u64(&ss, 16) == value && ss.status == U_SSTREAM_OK);
}

static void fuzzPut(const char *text, unsigned length, unsigned cap)
{
    char buffer[FUZZ_TEXT_MAX + 2];
    U_SStream ss;

    memset(buffer, '#', sizeof(buffer));
    U_sstream_init(&ss, buffer, cap);
    U_sstream_put_char(&ss, 'x');
    U_sstream_put_strn(&ss, text, length);

    if (cap >= length + 2)
    {
        FUZZ_REQUIRE(ss.status == U_SSTREAM_OK && U_sstream_pos(&ss) == length + 1);
        FUZZ_REQUIRE(buffer[0] == 'x' && memcmp(buffer + 1, text, length) == 0 && buffer[length + 1] == '\0');
    }
    else
    {
        FUZZ_REQUIRE(ss.status != U_SSTREAM_OK && U_sstream_pos(&ss) <= 1);
        FUZZ_REQUIRE(U_sstream_pos(&ss) == 0 || (buffer[0] == 'x' && buffer[1] == '\0'));
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const char alphabet[] = "0123456789abcdefABCDEFghxzGZ-+ ";
    char text[FUZZ_TEXT_MAX];
    unsigned long long value = 0;
    unsigned length;
    unsigned base;
    FuzzInput in;
    unsigned i;

    Fuzz_Begin(&in, data, size);
    base = 2 + Fuzz_Byte(&in) % 35;
    length = Fuzz_Byte(&in) % (FUZZ_TEXT_MAX + 1);

    for (i = 0; i < length; i++)
        text[i] = alphabet[Fuzz_Byte(&in) % (sizeof(alphabet) - 1)];

    fuzzNumber(text, length, base);

    for (i = 0; i < 8; i++)
        value = (value << 8) | Fuzz_Byte(&in);

    value >>= Fuzz_Byte(&in) % 64;
    fuzzHex(value, Fuzz_Byte(&in) % (U_SSTREAM_HEX_DIGITS_MAX + 1), Fuzz_Byte(&in) & 1);
    fuzzPut(text, length, 1 + Fuzz_Byte(&in) % (FUZZ_TEXT_MAX + 2));
    return 0;
}
