/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* u_base64 with src/base/u_base64_ex.h, over any octets and buffer sizes.

   Held: a decode of any text reads and writes only within its buffers (the sanitizers
   see the library's table), writes nothing past outlen, at most outlen - 1 octets and
   terminated, and gives 0 for text with an octet past 0x7f; a refused decode leaves
   none of its octets, only the terminator in out[0]. Any octets encode whole and
   terminated in U_BASE64_ENCODED_SIZE, are refused in less, and decode back to
   themselves. */

#include <string.h>
#include "fuzz.h"
#include "u_base64_ex.h"

#define FUZZ_OCTETS_MAX 48

static void fuzzDecode(const char *text, unsigned length, unsigned cap)
{
    unsigned char out[FUZZ_OCTETS_MAX + 1];
    int hasHigh = 0;
    unsigned i;
    int got;

    for (i = 0; i < length; i++)
    {
        if ((unsigned char)text[i] > 0x7f)
            hasHigh = 1;
    }

    memset(out, '#', sizeof(out));
    got = U_base64_decode(text, length, out, cap);
    FUZZ_REQUIRE(got >= 0);

    if (hasHigh || cap == 0)
        FUZZ_REQUIRE(got == 0);
    else
        FUZZ_REQUIRE((unsigned)got < cap);

    for (i = cap; i < sizeof(out); i++)
        FUZZ_REQUIRE(out[i] == '#');

    if (got > 0)
        FUZZ_REQUIRE(out[got] == '\0');
    else
    {
        FUZZ_REQUIRE(cap == 0 || out[0] == '\0');

        for (i = 1; i < cap; i++)
            FUZZ_REQUIRE(out[i] == '#' || out[i] == '\0');
    }
}

static void fuzzRoundTrip(const unsigned char *octets, unsigned length, int flags)
{
    unsigned char text[U_BASE64_ENCODED_SIZE(FUZZ_OCTETS_MAX)];
    unsigned char back[FUZZ_OCTETS_MAX + 1];
    unsigned size = U_BASE64_ENCODED_SIZE(length);

    FUZZ_REQUIRE(U_base64_encode(octets, length, text, size - 1, flags) == 0);
    FUZZ_REQUIRE(U_base64_encode(octets, length, text, size, flags) == 1);
    FUZZ_REQUIRE(strlen((const char *)text) <= size - 1);

    if ((flags & U_B64_FLAG_NO_EQUALS) == 0)
        FUZZ_REQUIRE(strlen((const char *)text) == size - 1);

    FUZZ_REQUIRE(U_base64_decode((const char *)text, (unsigned)strlen((const char *)text), back, sizeof(back)) ==
                 (int)length);
    FUZZ_REQUIRE(memcmp(back, octets, length) == 0);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const char alphabet[] = "ABCMNYZabmnyz0189+/-_=\xff\x80 ";
    unsigned char octets[FUZZ_OCTETS_MAX];
    char text[FUZZ_OCTETS_MAX];
    unsigned length;
    FuzzInput in;
    unsigned i;

    Fuzz_Begin(&in, data, size);
    length = Fuzz_Byte(&in) % (FUZZ_OCTETS_MAX + 1);

    for (i = 0; i < length; i++)
    {
        octets[i] = Fuzz_Byte(&in);
        text[i] = alphabet[octets[i] % (sizeof(alphabet) - 1)];
    }

    fuzzDecode(text, length, Fuzz_Byte(&in) % (FUZZ_OCTETS_MAX + 2));
    fuzzDecode((const char *)octets, length, Fuzz_Byte(&in) % (FUZZ_OCTETS_MAX + 2));
    fuzzRoundTrip(octets, length, Fuzz_Byte(&in) % 4);
    return 0;
}
