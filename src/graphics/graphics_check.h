/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GRAPHICS_CHECK_H
#define GRAPHICS_CHECK_H

/* A graphic file's structure checked of its octets fed in pieces, as they are read: a
   pure machine of the caller's struct, no buffer of the file. The web app's grph.js
   checks the same of a whole file (checkStructure), and both refuse the same files.

   A RIFF of form GRPH whose size is the file's; every chunk inside it, padded to an even
   size; HEAD first, of a version known; no chunk twice, GRAPHICS_CHECK_CHUNKS_MAX at
   most; every chunk known a count u32, a record size u32 no smaller than this version's,
   and its records, 8 + count × size octets in all; STRS a count u32 and its texts, each a
   u16 length and its octets, filling it exactly. A chunk not known is skipped. Its
   references and its texts' UTF-8 are not checked: the renderer draws nothing for what it
   does not find. The file's SHA-1 is taken beside it. */

#include <stdint.h>
#include "dc_digest.h"

#define GRAPHICS_CHECK_VERSION 0
#define GRAPHICS_CHECK_CHUNKS_MAX 64

typedef enum GraphicsCheckVerdict
{
    GRAPHICS_CHECK_GOING = 0,       /* fine so far */
    GRAPHICS_CHECK_GOOD = 1,
    GRAPHICS_CHECK_NOT_GRPH = 2,    /* not a RIFF of form GRPH */
    GRAPHICS_CHECK_SIZE = 3,        /* the RIFF's size is not the file's, or a chunk leaves it */
    GRAPHICS_CHECK_HEAD = 4,        /* HEAD not first, too short, or of a version not known */
    GRAPHICS_CHECK_TWICE = 5,       /* a chunk twice, or more than GRAPHICS_CHECK_CHUNKS_MAX */
    GRAPHICS_CHECK_RECORDS = 6,     /* a known chunk not its count of records, or its records too short */
    GRAPHICS_CHECK_TEXTS = 7        /* STRS not its texts */
} GraphicsCheckVerdict;

typedef struct GraphicsCheck
{
    uint8_t verdict;                /* GraphicsCheckVerdict */
    uint8_t step;                   /* what the next octets are */
    uint8_t chunkCount;
    uint8_t isPadded;               /* the chunk ended odd: a pad octet comes next */
    uint32_t fed;                   /* octets so far */
    uint32_t riffEnd;               /* the file's length as its RIFF says */
    uint32_t have;                  /* of a field being gathered */
    uint32_t want;
    uint32_t left;                  /* of the chunk's body */
    uint32_t texts;                 /* STRS: those not walked yet */
    uint32_t minRecord;             /* the chunk's records: this version's size */
    uint8_t field[12];
    uint8_t tags[GRAPHICS_CHECK_CHUNKS_MAX][4];
    DcSha1 sha;
} GraphicsCheck;

void GraphicsCheck_Init(GraphicsCheck *check);

/* length octets more; the verdict so far, GRAPHICS_CHECK_GOING while nothing is wrong. */
GraphicsCheckVerdict GraphicsCheck_Feed(GraphicsCheck *check, const uint8_t *data, uint32_t length);

/* The verdict once every octet is fed, the file's SHA-1 in digest when GOOD. */
GraphicsCheckVerdict GraphicsCheck_Finish(GraphicsCheck *check, uint8_t digest[DC_SHA1_SIZE]);

/* What a verdict says, for a log line or an error's description. */
const char *GraphicsCheck_Text(GraphicsCheckVerdict verdict);

#endif /* GRAPHICS_CHECK_H */
