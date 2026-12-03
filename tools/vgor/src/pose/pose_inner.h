/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef POSE_INNER_H
#define POSE_INNER_H

/* The pose's parts: a document's indexes, a symbol's runner, numbers as JavaScript reckons
   them, and a label's text. */

#include "pose.h"

#define POSE_NONE 0xFFFFFFFFu
#define POSE_PI 3.141592653589793

/* Math.min and Math.max: NaN when either is. */
double PoseMath_Min(double a, double b);
double PoseMath_Max(double a, double b);
/* Math.round: halves up. */
double PoseMath_Round(double value);
double PoseMath_NaN(void);
/* A value as a number: a colour's NaN, nothing's NaN. */
double PoseValue_Number(PoseValue value);
PoseValue PoseValue_Of(double number);

/* A record's run of another chunk, none when it leaves the chunk: its records' count. */
uint32_t PoseIndex_Run(const GrphDoc *doc, GrphChunk chunk, uint32_t first, uint32_t count, const void **records);

typedef enum PoseMemberKind
{
    POSE_MEMBER_PATH = 0,
    POSE_MEMBER_LABEL,
    POSE_MEMBER_GROUP,
    POSE_MEMBER_INSTANCE
} PoseMemberKind;

/* A record's place in a sorted index: by key, then as it came. */
typedef struct PoseKey
{
    uint32_t key[3];
    uint32_t record;
    PoseMemberKind kind;
} PoseKey;

typedef struct PoseIds
{
    PoseKey *keys;
    uint32_t count;
} PoseIds;

/* A document's objects by id, kind by kind, and every group's drawn members, keyed by
   their group, order and id, in the order paths, labels, groups and instances come. */
typedef struct PoseIndex
{
    const GrphDoc *doc;
    PoseIds points;
    PoseIds styles;
    PoseIds textStyles;
    PoseIds paths;
    PoseIds groups;
    PoseIds symbols;
    PoseIds members;
} PoseIndex;

DcStatus PoseIndex_Build(const GrphDoc *doc, Arena *arena, PoseIndex *index);
/* The record of id, the last of that id as a map keeps it; POSE_NONE when none. */
uint32_t PoseIndex_Find(const PoseIds *ids, uint32_t id);
/* The members of group, 0 the drawing's own, in their order: the first's key and count. */
uint32_t PoseIndex_Members(const PoseIndex *index, uint32_t group, const PoseKey **members);

typedef struct PoseInputValue
{
    uint32_t id;
    PoseValue value;
} PoseInputValue;

typedef struct PoseMachineRun
{
    const GrphMachine *machine;
    const GrphState *state;     /* 0 when its state is none */
    double since;
    double phase;
} PoseMachineRun;

/* One instance's own: its inputs' values by id, and each machine's state and loop's place. */
typedef struct PoseRunner
{
    const GrphDoc *doc;
    const GrphSymbol *symbol;
    const GrphInput *inputs;
    uint32_t inputCount;
    PoseInputValue *values;
    uint32_t valueCount;
    PoseMachineRun *machines;
    uint32_t machineCount;
    double last;
} PoseRunner;

/* What a drive or a timeline sets: object's property to value. */
typedef struct PoseSet
{
    uint32_t object;
    uint16_t property;
    PoseValue value;
} PoseSet;

typedef struct PoseValues
{
    PoseSet *sets;
    uint32_t count;
} PoseValues;

DcStatus PoseRunner_Init(PoseRunner *runner, const GrphDoc *doc, const GrphSymbol *symbol, double now, Arena *arena);
/* 1 when the runner has an input of name, given value. */
int PoseRunner_SetInput(PoseRunner *runner, DcStr name, PoseValue value, double at);
void PoseRunner_Tick(PoseRunner *runner, double at);
/* 1 and the input's value when the runner has an input of id. */
int PoseRunner_Input(const PoseRunner *runner, uint32_t id, PoseValue *value);
/* What the drives and the states' timelines set at at, the later over the earlier. */
DcStatus PoseRunner_Values(const PoseRunner *runner, double at, Arena *arena, PoseValues *values);
/* A track's value at at ms: the first key's before it, the last's after it, eased between
   two by the earlier key's easing, never when stepped; 0 for no keys. */
int PoseTrack_Value(const GrphKey *keys, uint32_t count, double at, int stepped, double *value);

/* A label's text: its pattern's {} its input's value divided and rounded to its decimals,
   6 at most; the text alone without a value. */
DcStatus PoseLabel_Text(const GrphDoc *doc, const GrphLabel *label, int hasValue, double value, Arena *arena,
                        DcStr *text);
/* Number.prototype.toFixed: value with decimals digits after the point, 0 to 6, into out of
   at least POSE_FIXED_MAX octets; its length. */
#define POSE_FIXED_MAX 48
uint32_t PoseLabel_Fixed(double value, uint32_t decimals, char *out);

#endif /* POSE_INNER_H */
