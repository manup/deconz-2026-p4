/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A file uploaded by anyone with a key, its octets fed in pieces as they are read.

   Held: the verdict and the SHA-1 are the same whatever the pieces, the first input octet
   choosing their size; nothing is read past what is fed; a verdict once given stays. */

#include "dc_mem.h"
#include "fuzz.h"
#include "graphics_check.h"

#define FUZZ_FILE_MAX (64u * 1024)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    GraphicsCheck whole;
    GraphicsCheck pieces;
    uint8_t a[DC_SHA1_SIZE];
    uint8_t b[DC_SHA1_SIZE];
    GraphicsCheckVerdict verdict;
    GraphicsCheckVerdict last = GRAPHICS_CHECK_GOING;
    uint32_t piece;
    uint32_t at = 0;
    uint32_t n;

    if (size < 1)
        return 0;
    if (size > FUZZ_FILE_MAX)
        size = FUZZ_FILE_MAX;

    piece = 1u + data[0] % 61u;
    data += 1;
    size -= 1;

    GraphicsCheck_Init(&whole);
    (void)GraphicsCheck_Feed(&whole, data, (uint32_t)size);
    GraphicsCheck_Init(&pieces);
    while (at < size)
    {
        n = (uint32_t)size - at;
        if (n > piece)
            n = piece;
        verdict = GraphicsCheck_Feed(&pieces, data + at, n);
        FUZZ_REQUIRE(last == GRAPHICS_CHECK_GOING || verdict == last);
        last = verdict;
        at += n;
    }

    FUZZ_REQUIRE(GraphicsCheck_Finish(&whole, a) == GraphicsCheck_Finish(&pieces, b) && Dc_memcmp(a, b, sizeof(a)) == 0);

    return 0;
}
