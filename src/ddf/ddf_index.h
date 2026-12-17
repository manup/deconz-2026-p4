/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_INDEX_H
#define DDF_INDEX_H

/* Which DDF describes a device: the identity of every DDF read, and the match of a
   device's manufacturer name and model to the pairs its DDFs name, manufacturername[i]
   with modelid[i], a "$MF_" constant standing for a manufacturer. A pure module over the
   caller's struct, large enough for static storage: a pair's manufacturer and model are
   atoms of the caller's table, the one the model names its devices in; paths, matchexprs
   and constants live in its pool. It refuses rather than overwrites; its limits are twice
   what deCONZ v2's DDFs need (484 device DDFs, 1105 pairs). */

#include <stdint.h>
#include "dc_status.h"
#include "json_parse.h"
#include "dc_atom.h"

#define DDF_INDEX_MAX 1024
#define DDF_PAIR_MAX 2048
#define DDF_CONSTANT_MAX 128
#define DDF_POOL_BYTES (256 * 1024)
#define DDF_TOKEN_MAX 8192
#define DDF_ID_MAX 64                   /* a manufacturer name or model, with its terminator */
#define DDF_MATCHEXPR_MAX 256
#define DDF_MATCH_MAX 16                /* candidates kept */

typedef enum DdfStatus
{
    DDF_STATUS_UNKNOWN = 0,
    DDF_STATUS_DRAFT = 1,
    DDF_STATUS_BRONZE = 2,
    DDF_STATUS_SILVER = 3,
    DDF_STATUS_GOLD = 4
} DdfStatus;

#define DDF_STATUS_BIT(status) (1u << (status))
#define DDF_STATUS_DEFAULT DDF_STATUS_BIT(DDF_STATUS_GOLD)   /* deCONZ v2's ddf-filter: gold only */

typedef enum DdfLocation
{
    DDF_LOCATION_SYSTEM = 0,        /* the DDFs that come with the program */
    DDF_LOCATION_USER = 1           /* the user's own, which take precedence */
} DdfLocation;

typedef struct DdfEntry
{
    uint32_t length;                /* its file's, as indexed */
    uint64_t hash;                  /* of its file's text, FNV-1a: is it the one indexed */
    uint32_t path;                  /* pool offsets */
    uint32_t matchExpr;             /* 0: none */
    uint32_t firstPair;
    uint32_t pairCount;
    uint8_t status;                 /* DdfStatus */
    uint8_t location;               /* DdfLocation */
    uint8_t isSleeper;
} DdfEntry;

typedef struct DdfPair
{
    DcAtom manufacturer;            /* a constant resolved */
    DcAtom model;
    uint32_t entry;
} DdfPair;

typedef struct DdfConstant
{
    uint32_t name;
    uint32_t value;
} DdfConstant;

typedef struct DdfIndexStats
{
    uint32_t added;
    uint32_t notDevices;            /* JSON without modelid: items, sub-devices, constants */
    uint32_t refused;               /* malformed, or its pairs do not pair */
    uint32_t full;                  /* did not fit */
} DdfIndexStats;

typedef struct DdfIndex
{
    DcAtoms *atoms;
    uint32_t entryCount;
    DdfEntry entries[DDF_INDEX_MAX];
    uint32_t pairCount;
    DdfPair pairs[DDF_PAIR_MAX];
    uint32_t constantCount;
    DdfConstant constants[DDF_CONSTANT_MAX];
    uint32_t poolUsed;
    char pool[DDF_POOL_BYTES];
    DdfIndexStats stats;
} DdfIndex;

typedef struct DdfMatch
{
    uint32_t count;                 /* candidates of an enabled status: with a test, a matchexpr's only when true */
    uint32_t candidates[DDF_MATCH_MAX];
    uint32_t withScript;            /* without a test: of them, those with a matchexpr not evaluated */
    uint32_t scriptsFalse;          /* with a test: DDFs left out, their matchexpr false or failing */
    uint32_t refused;               /* DDFs left out, the caller unable to compile them */
    int hasChoice;
    uint32_t chosen;                /* an entry index, when hasChoice */
    int isTentative;                /* a matchexpr not evaluated might have chosen otherwise */
} DdfMatch;

typedef enum DdfMatchVerdict
{
    DDF_MATCH_FALSE = 0,            /* its matchexpr false of the device, or failing */
    DDF_MATCH_TRUE = 1,
    DDF_MATCH_REFUSED = 2           /* its DDF could not be compiled to tell */
} DdfMatchVerdict;

/* The entry's matchexpr of the device matched. Called once for each DDF with one, in the
   order they were read. */
typedef DdfMatchVerdict (*DdfMatchTest)(void *context, uint32_t entry);

/* An empty index whose pairs are atoms of atoms, which outlives it. */
void DdfIndex_Init(DdfIndex *index, DcAtoms *atoms);

/* generic/constants.json: its "manufacturers" and "device-types", parsed into the caller's tokens. */
DcStatus DdfIndex_AddConstants(DdfIndex *index, const char *text, uint32_t length, cj_token *tokens,
                               uint32_t tokenMax);
/* The constant's value, or text itself when it names none. */
const char *DdfIndex_Resolve(const DdfIndex *index, const char *text);

/* One JSON file, parsed into the caller's tokens: DC_OK added; DC_ERR_NOT_FOUND no device
   DDF; DC_ERR_INVALID malformed; DC_ERR_NO_SPACE no room. Each is counted in stats. */
DcStatus DdfIndex_AddFile(DdfIndex *index, const char *text, uint32_t length, const char *path, DdfLocation location,
                          cj_token *tokens, uint32_t tokenMax);

/* The DDFs for a device of manufacturer and model, atoms of the index's table: a pair
   of its model, and of its manufacturer or one equal to it but for case. test, when
   not 0, evaluates the matchexprs; without one, a DDF with a matchexpr is reported, never
   chosen. */
void DdfIndex_MatchAtoms(const DdfIndex *index, DcAtom manufacturer, DcAtom model, uint32_t statusMask,
                         DdfMatchTest test, void *context, DdfMatch *match);
/* The chosen candidate, which the caller could not compile, left out and counted, and the
   choice made again among the rest. For a match made with a test. */
void DdfIndex_RefuseChosen(const DdfIndex *index, DdfMatch *match);
/* The same for the texts, which no device need have been named by yet, without a test. */
void DdfIndex_Match(const DdfIndex *index, const char *manufacturer, const char *model, uint32_t statusMask,
                    DdfMatch *match);

const char *DdfIndex_Path(const DdfIndex *index, uint32_t entry);
int DdfIndex_IsUser(const DdfIndex *index, uint32_t entry);
/* The entry's matchexpr, or 0. */
const char *DdfIndex_MatchExpr(const DdfIndex *index, uint32_t entry);

#endif /* DDF_INDEX_H */
