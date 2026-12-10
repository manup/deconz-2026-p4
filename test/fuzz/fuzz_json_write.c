/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The JSON writer under any sequence of calls, values and buffer sizes.

   Held: nothing is written past the buffer; a refusal is kept, and the text then never
   finishes; a finished text is terminated, well-formed UTF-8 without a raw control,
   and JSON that CJ parses whole, each of its primitives true, false, null or a number
   in JSON's grammar. deCONZ v2's own text for each value is unit.json_write's. */

#include <string.h>
#include "fuzz.h"
#include "cj.h"
#include "json_write.h"

#define FUZZ_BUFFER_MAX 512
#define FUZZ_CANARY 0x5a
#define FUZZ_TOKENS_MAX 256

static int fuzzIsNumber(const char *text, cj_size length)
{
    cj_size at = 0;
    cj_size digits;

    if (at < length && text[at] == '-')
        at++;

    digits = at;

    while (at < length && text[at] >= '0' && text[at] <= '9')
        at++;

    if (at == digits || (text[digits] == '0' && at - digits > 1))
        return 0;

    if (at < length && text[at] == '.')
    {
        at++;
        digits = at;

        while (at < length && text[at] >= '0' && text[at] <= '9')
            at++;

        if (at == digits)
            return 0;
    }

    return at == length;
}

static void fuzzCheckText(DcStr text)
{
    cj_token tokens[FUZZ_TOKENS_MAX];
    const char *primitive;
    cj_ctx ctx;
    uint32_t at = 0;
    cj_size i;
    int isWhole;

    FUZZ_REQUIRE(text.text[text.length] == '\0');

    while (at < text.length)
    {
        FUZZ_REQUIRE((uint8_t)text.text[at] >= 0x20);
        at += DcStr_Utf8Sequence(text, at, &isWhole);
        FUZZ_REQUIRE(isWhole);
    }

    cj_parse_init(&ctx, text.text, text.length, tokens, FUZZ_TOKENS_MAX);
    cj_parse(&ctx);

    if (ctx.status == CJ_PARSE_TOKENS_EXHAUSTED)
        return;

    FUZZ_REQUIRE(ctx.status == CJ_OK);

    for (i = 0; i < ctx.tokens_pos; i++)
    {
        if (tokens[i].type != CJ_TOKEN_PRIMITIVE)
            continue;

        primitive = text.text + tokens[i].pos;
        FUZZ_REQUIRE((tokens[i].len == 4 && memcmp(primitive, "true", 4) == 0) ||
                     (tokens[i].len == 5 && memcmp(primitive, "false", 5) == 0) ||
                     (tokens[i].len == 4 && memcmp(primitive, "null", 4) == 0) || fuzzIsNumber(primitive, tokens[i].len));
    }
}

static DcStr fuzzText(FuzzInput *in, char *out)
{
    static const char *const pieces[] = {"a", "Z", "\"", "\\", "\n", "\x01", "\x1f", "\x7f", "\xc3\xa9", "\xe2\x82\xac",
                                         "\xf0\x9f\x98\x80", "\x80", "\xc3", "\xed\xa0\x80", "\xff", "\xef\xbb\xbf", "/"};
    uint32_t count = Fuzz_Byte(in) % 6;
    uint32_t length = 0;
    uint32_t piece;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        piece = Fuzz_Byte(in) % (sizeof(pieces) / sizeof(pieces[0]));
        memcpy(out + length, pieces[piece], strlen(pieces[piece]));
        length += (uint32_t)strlen(pieces[piece]);
    }

    return DcStr_Make(out, length);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char buffer[FUZZ_BUFFER_MAX + 8];
    char text[32];
    char key[4];
    uint8_t keyCount[JSON_DEPTH_MAX + 1];
    uint32_t cap;
    uint64_t bits;
    double value;
    DcStatus status = DC_OK;
    DcStr finished;
    JsonWrite out;
    FuzzInput in;
    uint32_t steps;
    uint32_t i;

    Fuzz_Begin(&in, data, size);
    cap = Fuzz_Byte(&in) * 2u % (FUZZ_BUFFER_MAX + 1);
    memset(buffer, FUZZ_CANARY, sizeof(buffer));
    memset(keyCount, 0, sizeof(keyCount));
    JsonWrite_Init(&out, buffer, cap);

    for (steps = 0; steps < 200 && !Fuzz_AtEnd(&in); steps++)
    {
        switch (Fuzz_Byte(&in) % 11)
        {
        case 0:
            JsonWrite_ObjectBegin(&out);
            keyCount[out.depth] = 0;
            break;
        case 1:
            JsonWrite_ObjectEnd(&out);
            break;
        case 2:
            JsonWrite_ArrayBegin(&out);
            break;
        case 3:
            JsonWrite_ArrayEnd(&out);
            break;
        case 4:
            /* mostly keys in order, now and then one that is not */
            if (Fuzz_Byte(&in) % 8 == 0)
                JsonWrite_Key(&out, fuzzText(&in, text));
            else
            {
                key[0] = 'k';
                key[1] = (char)('a' + keyCount[out.depth] / 26 % 26);
                key[2] = (char)('a' + keyCount[out.depth] % 26);
                keyCount[out.depth]++;
                JsonWrite_Key(&out, DcStr_Make(key, 3));
            }
            break;
        case 5:
            JsonWrite_String(&out, fuzzText(&in, text));
            break;
        case 6:
            bits = 0;

            for (i = 0; i < 8; i++)
                bits = (bits << 8) | Fuzz_Byte(&in);

            memcpy(&value, &bits, sizeof(value));
            JsonWrite_Double(&out, value);
            break;
        case 7:
            JsonWrite_Int(&out, (int64_t)((uint64_t)Fuzz_Byte(&in) << 56 | Fuzz_Byte(&in)));
            break;
        case 8:
            JsonWrite_UInt(&out, (uint64_t)Fuzz_Byte(&in) << 40);
            break;
        case 9:
            JsonWrite_Bool(&out, Fuzz_Byte(&in) & 1);
            break;
        default:
            JsonWrite_Null(&out);
            break;
        }

        FUZZ_REQUIRE(status == DC_OK || out.status == status);
        status = out.status;
    }

    for (i = cap; i < sizeof(buffer); i++)
        FUZZ_REQUIRE((uint8_t)buffer[i] == FUZZ_CANARY);

    if (JsonWrite_Finish(&out, &finished) == DC_OK)
    {
        FUZZ_REQUIRE(status == DC_OK && finished.length < cap);
        fuzzCheckText(finished);
    }

    return 0;
}
