/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "graphics_check.h"

/* What the next octets are: a field gathered into field, or octets skipped. */
enum
{
    STEP_RIFF = 0,                  /* gathering the RIFF's 12 */
    STEP_CHUNK = 1,                 /* gathering a chunk's head, 8 */
    STEP_HEAD = 2,                  /* gathering HEAD's version and flags, 4 */
    STEP_TEXT_COUNT = 3,            /* gathering STRS's count, 4 */
    STEP_TEXT_LENGTH = 4,           /* gathering a text's length, 2 */
    STEP_RECORDS = 5,               /* gathering a known chunk's count and record size, 8 */
    STEP_SKIP = 6,                  /* skipping the rest of the chunk's body */
    STEP_TEXT = 7,                  /* skipping a text */
    STEP_PAD = 8,                   /* skipping the pad octet */
    STEP_END = 9                    /* the RIFF's end: nothing more */
};

/* The chunks of records this version knows, each record's size as grph.js's table has it. */
static const struct
{
    char tag[4];
    uint8_t size;
} s_records[] = {
    {{'P', 'N', 'T', 'S'}, 16}, {{'S', 'T', 'Y', 'L'}, 16}, {{'T', 'S', 'T', 'Y'}, 12}, {{'P', 'A', 'T', 'H'}, 28},
    {{'S', 'E', 'G', 'S'}, 16}, {{'G', 'R', 'U', 'P'}, 36}, {{'T', 'E', 'X', 'T'}, 36}, {{'S', 'Y', 'M', 'B'}, 20},
    {{'I', 'N', 'P', 'T'}, 24}, {{'I', 'N', 'S', 'T'}, 40}, {{'T', 'A', 'G', 'S'}, 12}, {{'H', 'I', 'T', 'S'}, 12},
    {{'E', 'M', 'I', 'T'}, 12}, {{'T', 'I', 'M', 'E'}, 20}, {{'T', 'R', 'A', 'K'}, 16}, {{'K', 'E', 'Y', 'S'}, 20},
    {{'S', 'T', 'M', 'C'}, 28}, {{'S', 'T', 'A', 'T'}, 28}, {{'T', 'R', 'A', 'N'}, 32}, {{'D', 'R', 'I', 'V'}, 12}
};

static uint32_t graphicsCheckU32(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

static int graphicsCheckIs(const uint8_t *at, const char *tag)
{
    return at[0] == (uint8_t)tag[0] && at[1] == (uint8_t)tag[1] && at[2] == (uint8_t)tag[2] && at[3] == (uint8_t)tag[3];
}

/* this version's record size of a known chunk, 0 for one not known */
static uint32_t graphicsCheckRecord(const uint8_t *tag)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_records) / sizeof(s_records[0]); i++)
    {
        if (graphicsCheckIs(tag, s_records[i].tag))
            return s_records[i].size;
    }

    return 0;
}

static void graphicsCheckFail(GraphicsCheck *check, GraphicsCheckVerdict verdict)
{
    check->verdict = (uint8_t)verdict;
}

static void graphicsCheckGather(GraphicsCheck *check, uint8_t step, uint32_t want)
{
    check->step = step;
    check->have = 0;
    check->want = want;
}

/* Between two chunks: the next one's head, or the RIFF's end. */
static void graphicsCheckNextChunk(GraphicsCheck *check)
{
    if (check->fed == check->riffEnd)
        check->step = STEP_END;
    else if (check->riffEnd - check->fed < 8)
        graphicsCheckFail(check, GRAPHICS_CHECK_SIZE);
    else
        graphicsCheckGather(check, STEP_CHUNK, 8);
}

/* The chunk's body ended: its pad octet, then the next. */
static void graphicsCheckBodyEnd(GraphicsCheck *check)
{
    if (check->isPadded)
        check->step = STEP_PAD;
    else
        graphicsCheckNextChunk(check);
}

/* The rest of the chunk's body skipped, its end at once when nothing is left. */
static void graphicsCheckSkipRest(GraphicsCheck *check)
{
    check->step = STEP_SKIP;

    if (check->left == 0)
        graphicsCheckBodyEnd(check);
}

static void graphicsCheckRiff(GraphicsCheck *check)
{
    uint32_t size = graphicsCheckU32(check->field + 4);

    if (!graphicsCheckIs(check->field, "RIFF") || !graphicsCheckIs(check->field + 8, "GRPH"))
    {
        graphicsCheckFail(check, GRAPHICS_CHECK_NOT_GRPH);
        return;
    }

    if (size > 0xffffffffu - 8u || size < 4)
    {
        graphicsCheckFail(check, GRAPHICS_CHECK_SIZE);
        return;
    }

    check->riffEnd = size + 8u;
    graphicsCheckNextChunk(check);
}

static void graphicsCheckChunk(GraphicsCheck *check)
{
    const uint8_t *tag = check->field;
    uint32_t size = graphicsCheckU32(check->field + 4);
    uint32_t i;

    if (size > check->riffEnd - check->fed)
    {
        graphicsCheckFail(check, GRAPHICS_CHECK_SIZE);
        return;
    }

    if (check->chunkCount == 0 && !graphicsCheckIs(tag, "HEAD"))
    {
        graphicsCheckFail(check, GRAPHICS_CHECK_HEAD);
        return;
    }

    for (i = 0; i < check->chunkCount; i++)
    {
        if (graphicsCheckIs(check->tags[i], (const char *)tag))
        {
            graphicsCheckFail(check, GRAPHICS_CHECK_TWICE);
            return;
        }
    }

    if (check->chunkCount == GRAPHICS_CHECK_CHUNKS_MAX)
    {
        graphicsCheckFail(check, GRAPHICS_CHECK_TWICE);
        return;
    }

    Dc_memcpy(check->tags[check->chunkCount], tag, 4);
    check->chunkCount += 1;
    check->left = size;
    check->isPadded = (uint8_t)(size & 1u);

    /* the pad octet inside the RIFF too */
    if (check->isPadded && size == check->riffEnd - check->fed)
    {
        graphicsCheckFail(check, GRAPHICS_CHECK_SIZE);
        return;
    }

    if (graphicsCheckIs(tag, "HEAD"))
    {
        if (size < 4)
            graphicsCheckFail(check, GRAPHICS_CHECK_HEAD);
        else
            graphicsCheckGather(check, STEP_HEAD, 4);
    }
    else if (graphicsCheckIs(tag, "STRS"))
    {
        if (size < 4)
            graphicsCheckFail(check, GRAPHICS_CHECK_TEXTS);
        else
            graphicsCheckGather(check, STEP_TEXT_COUNT, 4);
    }
    else if (graphicsCheckRecord(tag) != 0)
    {
        check->minRecord = graphicsCheckRecord(tag);
        if (size < 8)
            graphicsCheckFail(check, GRAPHICS_CHECK_RECORDS);
        else
            graphicsCheckGather(check, STEP_RECORDS, 8);
    }
    else
    {
        graphicsCheckSkipRest(check);
    }
}

/* The next text's length, or STRS's end: no text may be left, nor any octet. */
static void graphicsCheckNextText(GraphicsCheck *check)
{
    if (check->texts == 0)
    {
        if (check->left != 0)
            graphicsCheckFail(check, GRAPHICS_CHECK_TEXTS);
        else
            graphicsCheckBodyEnd(check);
    }
    else if (check->left < 2)
    {
        graphicsCheckFail(check, GRAPHICS_CHECK_TEXTS);
    }
    else
    {
        graphicsCheckGather(check, STEP_TEXT_LENGTH, 2);
    }
}

/* A field gathered whole: what it says. */
static void graphicsCheckGathered(GraphicsCheck *check)
{
    uint32_t count;
    uint32_t record;

    switch (check->step)
    {
    case STEP_RIFF:
        graphicsCheckRiff(check);
        break;
    case STEP_CHUNK:
        graphicsCheckChunk(check);
        break;
    case STEP_HEAD:
        if (((uint32_t)check->field[0] | (uint32_t)check->field[1] << 8) != GRAPHICS_CHECK_VERSION)
            graphicsCheckFail(check, GRAPHICS_CHECK_HEAD);
        else
            graphicsCheckSkipRest(check);
        break;
    case STEP_TEXT_COUNT:
        check->texts = graphicsCheckU32(check->field);
        graphicsCheckNextText(check);
        break;
    case STEP_TEXT_LENGTH:
        count = (uint32_t)check->field[0] | (uint32_t)check->field[1] << 8;
        check->texts -= 1;
        if (count > check->left)
        {
            graphicsCheckFail(check, GRAPHICS_CHECK_TEXTS);
            break;
        }
        check->want = count;
        check->step = STEP_TEXT;
        if (count == 0)
            graphicsCheckNextText(check);
        break;
    default:
        count = graphicsCheckU32(check->field);
        record = graphicsCheckU32(check->field + 4);
        if (record < check->minRecord || (uint64_t)count * record != check->left)
            graphicsCheckFail(check, GRAPHICS_CHECK_RECORDS);
        else
            graphicsCheckSkipRest(check);
        break;
    }
}

void GraphicsCheck_Init(GraphicsCheck *check)
{
    Dc_memset(check, 0, sizeof(*check));
    graphicsCheckGather(check, STEP_RIFF, 12);
    DcSha1_Init(&check->sha);
}

GraphicsCheckVerdict GraphicsCheck_Feed(GraphicsCheck *check, const uint8_t *data, uint32_t length)
{
    uint32_t take;
    uint32_t inBody;

    DcSha1_Update(&check->sha, data, length);

    while (length > 0 && check->verdict == GRAPHICS_CHECK_GOING)
    {
        inBody = check->step != STEP_RIFF && check->step != STEP_CHUNK && check->step != STEP_PAD &&
                 check->step != STEP_END;

        if (check->step == STEP_END)
        {
            graphicsCheckFail(check, GRAPHICS_CHECK_SIZE);
            break;
        }

        if (check->step == STEP_PAD)
        {
            take = 1;
            check->step = STEP_SKIP;
            check->left = 0;
            check->isPadded = 0;
        }
        else if (check->step == STEP_SKIP)
        {
            take = check->left;
            if (take > length)
                take = length;
        }
        else if (check->step == STEP_TEXT)
        {
            take = check->want;
            if (take > length)
                take = length;
            check->want -= take;
        }
        else
        {
            take = check->want - check->have;
            if (take > length)
                take = length;
            Dc_memcpy(check->field + check->have, data, take);
            check->have += take;
        }

        check->fed += take;
        if (inBody)
            check->left -= take;
        data += take;
        length -= take;

        if (check->step == STEP_SKIP && check->left == 0)
            graphicsCheckBodyEnd(check);
        else if (check->step == STEP_TEXT && check->want == 0)
            graphicsCheckNextText(check);
        else if (check->step != STEP_SKIP && check->step != STEP_TEXT && check->have == check->want)
            graphicsCheckGathered(check);
    }

    return (GraphicsCheckVerdict)check->verdict;
}

GraphicsCheckVerdict GraphicsCheck_Finish(GraphicsCheck *check, uint8_t digest[DC_SHA1_SIZE])
{
    if (check->verdict == GRAPHICS_CHECK_GOING)
    {
        if (check->step == STEP_RIFF && check->have < 12)
            graphicsCheckFail(check, GRAPHICS_CHECK_NOT_GRPH);
        else if (check->step != STEP_END)
            graphicsCheckFail(check, GRAPHICS_CHECK_SIZE);
        else if (check->chunkCount == 0)
            graphicsCheckFail(check, GRAPHICS_CHECK_HEAD);
        else
            check->verdict = GRAPHICS_CHECK_GOOD;
    }

    DcSha1_Final(&check->sha, digest);
    return (GraphicsCheckVerdict)check->verdict;
}

const char *GraphicsCheck_Text(GraphicsCheckVerdict verdict)
{
    switch (verdict)
    {
    case GRAPHICS_CHECK_GOING: return "not all read";
    case GRAPHICS_CHECK_GOOD: return "a graphic file";
    case GRAPHICS_CHECK_NOT_GRPH: return "not a RIFF of form GRPH";
    case GRAPHICS_CHECK_SIZE: return "its size not the file's, or a chunk past its end";
    case GRAPHICS_CHECK_HEAD: return "HEAD not first, or of a version not known";
    case GRAPHICS_CHECK_TWICE: return "a chunk twice, or too many";
    case GRAPHICS_CHECK_RECORDS: return "a chunk not its count of records";
    default: return "STRS not its texts";
    }
}
