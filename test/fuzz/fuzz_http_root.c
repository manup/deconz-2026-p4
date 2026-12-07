/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A request's path as a path under a web root (src/http/http_root.h), over any octets.

   Held: a path taken is terminated within its room, of its length, never empty and never
   starting with "/"; none of its segments is empty or starts with a dot, and none of its
   octets is a backslash, a colon or a control octet, so joined to a root it never leaves
   it. It is decoded once: written back with each "%" escaped, it reads as itself. A path
   refused leaves its room empty. In a smaller room the same path is taken alike exactly
   when it fits, else refused for room; one refused in any room is refused in a smaller.
   Any name has a type. Half the inputs are paths of real and hostile pieces. */

#include <string.h>
#include "fuzz.h"
#include "pl.h"
#include "http_root.h"

#define FUZZ_PATH_MAX 512

static char s_path[FUZZ_PATH_MAX];
static char s_out[PL_PATH_MAX];
static char s_small[PL_PATH_MAX];
static char s_again[PL_PATH_MAX];
static char s_written[PL_PATH_MAX * 3];

/* A path of pieces the input picks. */
static uint32_t fuzzMake(FuzzInput *in)
{
    static const char *const pieces[] = {"/", "js", "main.js", "index.html", "..", ".", ".git", "%2e%2e", "%2E",
                                         "%2f", "%2F", "%00", "%5c", "\\", ":", "%", "%g1", "%4", "a%20b", "//",
                                         "%25", "%252e", "css", "app.css", "\x01", "\x7f", "%7f", "\xc3\xa9", "x.",
                                         ".x", "~", "?", "#"};
    uint32_t count = (uint32_t)(Fuzz_Byte(in) % 12u);
    uint32_t length = 0;
    const char *piece;
    uint32_t pieceLength;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        piece = pieces[Fuzz_Byte(in) % (sizeof(pieces) / sizeof(pieces[0]))];
        pieceLength = (uint32_t)strlen(piece);

        if (length + pieceLength > FUZZ_PATH_MAX)
            break;

        memcpy(s_path + length, piece, pieceLength);
        length += pieceLength;
    }

    return length;
}

static int fuzzIsRefused(uint8_t octet)
{
    return octet < 0x20 || octet == 0x7f || octet == '\\' || octet == ':';
}

static void fuzzTaken(const char *out, uint32_t length)
{
    uint32_t segmentAt = 0;
    uint32_t written = 1;
    uint32_t again = 0;
    uint32_t i;

    FUZZ_REQUIRE(length > 0 && length < PL_PATH_MAX && out[length] == '\0' && strlen(out) == length);
    FUZZ_REQUIRE(out[0] != '/' && out[length - 1] != '/');

    for (i = 0; i < length; i++)
    {
        FUZZ_REQUIRE(!fuzzIsRefused((uint8_t)out[i]));
        FUZZ_REQUIRE(out[i] != '/' || i > segmentAt);
        FUZZ_REQUIRE(i != segmentAt || out[i] != '.');

        if (out[i] == '/')
            segmentAt = i + 1;
    }

    s_written[0] = '/';

    for (i = 0; i < length; i++)
    {
        if (out[i] == '%')
        {
            memcpy(s_written + written, "%25", 3);
            written += 3;
        }
        else
        {
            s_written[written] = out[i];
            written++;
        }
    }

    FUZZ_REQUIRE(HttpRoot_Path(DcStr_Make(s_written, written), s_again, sizeof(s_again), &again) == DC_OK &&
                 again == length && memcmp(s_again, out, length) == 0);
    FUZZ_REQUIRE(HttpRoot_Type(DcStr_Make(out, length)).length > 0);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzInput in;
    uint32_t length = 0;
    uint32_t taken = 0;
    uint32_t small = 0;
    uint32_t cap;
    DcStatus whole;
    DcStatus inSmall;

    Fuzz_Begin(&in, data, size);
    cap = 1u + (uint32_t)Fuzz_Byte(&in) % 64u;

    if (Fuzz_Byte(&in) & 1u)
        length = fuzzMake(&in);
    else
    {
        while (length < FUZZ_PATH_MAX && !Fuzz_AtEnd(&in))
        {
            s_path[length] = (char)Fuzz_Byte(&in);
            length++;
        }
    }

    whole = HttpRoot_Path(DcStr_Make(s_path, length), s_out, sizeof(s_out), &taken);
    inSmall = HttpRoot_Path(DcStr_Make(s_path, length), s_small, cap, &small);

    if (whole == DC_OK)
    {
        fuzzTaken(s_out, taken);
        FUZZ_REQUIRE(inSmall == DC_OK || inSmall == DC_ERR_NO_SPACE);
        FUZZ_REQUIRE((inSmall == DC_OK) == (taken < cap));
        FUZZ_REQUIRE(inSmall != DC_OK || (small == taken && memcmp(s_small, s_out, taken + 1) == 0));
    }
    else
    {
        FUZZ_REQUIRE(whole == DC_ERR_INVALID || whole == DC_ERR_NO_SPACE);
        FUZZ_REQUIRE(s_out[0] == '\0' && taken == 0);
        FUZZ_REQUIRE(inSmall != DC_OK);
    }

    if (inSmall != DC_OK)
        FUZZ_REQUIRE(s_small[0] == '\0' && small == 0);

    return 0;
}
