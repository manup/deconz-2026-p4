/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A UTC time as legacy writes one (src/base/dc_time.h), against Python's datetime. */

#include <string.h>
#include "harness.h"
#include "dc_time.h"

static int testIs(uint64_t epochMs, const char *expected)
{
    char text[DC_TIME_TEXT_LENGTH + 1];

    DcTime_UtcText(epochMs, text);
    return strcmp(text, expected) == 0;
}

int main(void)
{
    CHECK(testIs(0, "1970-01-01T00:00:00"), "the epoch");
    CHECK(testIs(951782400000u, "2000-02-29T00:00:00"), "a leap day of a year divisible by 400");
    CHECK(testIs(1763640896123u, "2025-11-20T12:14:56"), "milliseconds dropped, not rounded");
    CHECK(testIs(4102444799999u, "2099-12-31T23:59:59"), "the last of a century");
    CHECK(testIs(253402300799000u, "9999-12-31T23:59:59") && testIs(0xffffffffffffffffu, "9999-12-31T23:59:59"),
          "the last a four-digit year holds, and nothing past it");
    return Harness_Finish("unit.dc_time");
}
