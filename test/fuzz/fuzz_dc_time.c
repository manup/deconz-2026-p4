/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* ISO 8601 times read from any octets (src/base/dc_time.h).

   Held: any octets are read or refused, nothing read past them; a time read lies within
   the years 1970 to 9999, a day's offset either side. A UTC time written by DcTime_UtcText,
   with any milliseconds and a Z, reads back as itself; one read back to the second, as
   written, without its milliseconds. */

#include <string.h>
#include "fuzz.h"
#include "dc_time.h"

#define FUZZ_TEXT_MAX 64
#define FUZZ_DAY_MS 86400000LL
#define FUZZ_LAST_MS 253402300799999LL      /* 9999-12-31T23:59:59.999 */

static void fuzzParse(const char *text, uint32_t length)
{
    int64_t ms = 0;
    int hasZone = 0;

    if (DcTime_Parse(text, length, &ms, &hasZone) != DC_OK)
        return;

    FUZZ_REQUIRE(ms >= -FUZZ_DAY_MS && ms <= FUZZ_LAST_MS + FUZZ_DAY_MS && (hasZone == 0 || hasZone == 1));
}

static void fuzzRoundTrip(int64_t ms)
{
    char text[DC_TIME_TEXT_LENGTH + 6];
    int64_t got = -1;
    int hasZone = 0;

    DcTime_UtcText((uint64_t)ms, text);
    text[DC_TIME_TEXT_LENGTH] = 'Z';
    FUZZ_REQUIRE(DcTime_Parse(text, DC_TIME_TEXT_LENGTH + 1, &got, &hasZone) == DC_OK && hasZone &&
                 got == ms - ms % 1000);

    text[DC_TIME_TEXT_LENGTH] = '.';
    text[DC_TIME_TEXT_LENGTH + 1] = (char)('0' + ms / 100 % 10);
    text[DC_TIME_TEXT_LENGTH + 2] = (char)('0' + ms / 10 % 10);
    text[DC_TIME_TEXT_LENGTH + 3] = (char)('0' + ms % 10);
    text[DC_TIME_TEXT_LENGTH + 4] = 'Z';
    FUZZ_REQUIRE(DcTime_Parse(text, DC_TIME_TEXT_LENGTH + 5, &got, &hasZone) == DC_OK && got == ms);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char text[FUZZ_TEXT_MAX];
    uint64_t ms = 0;
    uint32_t length = 0;
    FuzzInput in;
    uint32_t i;

    Fuzz_Begin(&in, data, size);

    for (i = 0; i < 6; i++)
        ms = (ms << 8) | Fuzz_Byte(&in);

    fuzzRoundTrip((int64_t)(ms % (uint64_t)(FUZZ_LAST_MS + 1)));

    while (length < FUZZ_TEXT_MAX && !Fuzz_AtEnd(&in))
    {
        text[length] = (char)Fuzz_Byte(&in);
        length++;
    }

    fuzzParse(text, length);
    return 0;
}
