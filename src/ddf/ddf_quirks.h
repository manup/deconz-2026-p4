/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_QUIRKS_H
#define DDF_QUIRKS_H

/* What the coordinator answers a device differently from every other, as this tree's
   files say (devices/quirks/, docs/internal/ddf-quirks.md), so that no vendor is named
   in the C code. A file matches as a DDF does, by manufacturername and modelid, or by
   the node descriptor's manufacturercode, the most specific match a device's; or it
   matches a frame, a cluster command of any device, and answers it with a script's
   payload. */

#include <stdint.h>
#include "dc_atom.h"
#include "dc_status.h"
#include "arena.h"
#include "ddf_compile.h"
#include "ddf_index.h"
#include "http_files.h"

#define DDF_QUIRK_MAX 16
#define DDF_QUIRK_ANSWER_MAX 4
#define DDF_QUIRK_VALUE_MAX 8           /* an answer's value: an integer of a fixed length */

/* An attribute of a cluster the coordinator serves, answered with this value. */
typedef struct DdfQuirkAnswer
{
    uint16_t cluster;
    uint16_t attribute;
    uint16_t manufacturerCode;      /* the read's, 0 for one not manufacturer specific */
    uint8_t type;
    uint8_t length;
    uint8_t value[DDF_QUIRK_VALUE_MAX];
} DdfQuirkAnswer;

typedef struct DdfQuirk
{
    DcAtom manufacturer;            /* 0: any */
    DcAtom model;                   /* 0: any */
    uint16_t manufacturerCode;
    uint8_t hasManufacturerCode;
    uint8_t hasOtaStatus;
    uint8_t otaStatus;              /* a Query Next Image Request's answer */
    uint32_t answerCount;
    DdfQuirkAnswer answers[DDF_QUIRK_ANSWER_MAX];
    uint8_t hasFrame;               /* matched by a frame, not a device */
    uint16_t frameCluster;
    uint8_t frameCommand;
    uint8_t replyCommand;           /* the frame's answer: its command and frame control */
    uint8_t replyControl;
    const JsProgram *reply;         /* its payload as hex text, ZclFrame the frame, Param utc and local */
} DdfQuirk;

typedef struct DdfQuirks
{
    uint32_t count;
    DdfQuirk quirks[DDF_QUIRK_MAX];
} DdfQuirks;

const HttpFiles *DdfQuirkFiles(void);

/* One file at path; names are atoms of atoms, a "$MF_" constant of index resolved; a reply's
   script read beside the file by scripts and compiled into arena. DC_ERR_INVALID for a file
   of another shape or a script that does not compile, DC_ERR_NO_SPACE when no room is left. */
DcStatus DdfQuirks_Add(DdfQuirks *quirks, DcAtoms *atoms, const DdfIndex *index, const char *text, uint32_t length,
                       const char *path, const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                       uint32_t tokenMax);
/* Every built-in .json file (DdfQuirkFiles), its scripts beside it; how many were taken, a
   refused one's path in *refused. */
uint32_t DdfQuirks_Load(DdfQuirks *quirks, DcAtoms *atoms, const DdfIndex *index, Arena *arena, cj_token *tokens,
                        uint32_t tokenMax, const char **refused);
/* The quirk that answers a cluster command of cluster and command; 0 for none. */
const DdfQuirk *DdfQuirks_FrameReply(const DdfQuirks *quirks, uint16_t cluster, uint8_t command);

/* The quirk of a device of these atoms and, when it has one, this node descriptor's
   manufacturer code: one naming its model before one naming its manufacturer alone,
   before one naming its code; 0 for none. Manufacturers compare as DDFs do, but for case. */
const DdfQuirk *DdfQuirks_Find(const DdfQuirks *quirks, const DcAtoms *atoms, DcAtom manufacturer, DcAtom model,
                               int hasManufacturerCode, uint16_t manufacturerCode);

#endif /* DDF_QUIRKS_H */
