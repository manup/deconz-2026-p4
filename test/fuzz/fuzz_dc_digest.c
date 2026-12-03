/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* SHA-1 over any octets, taken in any parts.

   Held: the digest does not depend on how the octets are split between updates, and
   an update of none changes nothing. The digest's value against FIPS 180 is unit.base's. */

#include "dc_mem.h"
#include "fuzz.h"
#include "dc_digest.h"

#define FUZZ_OCTETS_MAX 300

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t octets[FUZZ_OCTETS_MAX];
    uint8_t whole[DC_SHA1_SIZE];
    uint8_t parts[DC_SHA1_SIZE];
    uint32_t length;
    uint32_t done = 0;
    uint32_t part;
    DcSha1 sha;
    FuzzInput in;
    uint32_t i;

    Fuzz_Begin(&in, data, size);
    length = (((uint32_t)Fuzz_Byte(&in) << 8) | Fuzz_Byte(&in)) % (FUZZ_OCTETS_MAX + 1);

    for (i = 0; i < length; i++)
        octets[i] = Fuzz_Byte(&in);

    DcSha1_Init(&sha);
    DcSha1_Update(&sha, octets, length);
    DcSha1_Final(&sha, whole);

    DcSha1_Init(&sha);

    while (done < length)
    {
        part = Fuzz_Byte(&in) % 130;

        if (part > length - done)
            part = length - done;

        DcSha1_Update(&sha, octets + done, part);
        done += part;

        if (Fuzz_AtEnd(&in) && done < length)
        {
            DcSha1_Update(&sha, octets + done, length - done);
            done = length;
        }
    }

    DcSha1_Update(&sha, octets, 0);
    DcSha1_Final(&sha, parts);
    FUZZ_REQUIRE(Dc_memcmp(whole, parts, DC_SHA1_SIZE) == 0);
    return 0;
}
