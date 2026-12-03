/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GRPH_H
#define GRPH_H

/* The graphic format, version 0: its record tables, a file read into a document, a
   document written as a file, and a document's references checked.

   A document holds each chunk's records as a file lays them out, typed, and a parent's
   run as its first and count in the child chunk. Its texts are views of the octets it was
   read from, which outlive it; texts[0] is the empty text, the index a record holds for
   none. Pure: memory is the caller's arena. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "dc_str.h"

#define GRPH_VERSION 0
#define GRPH_CHUNKS_MAX 64
#define GRPH_FILE_MAX (1024u * 1024u)
#define GRPH_RUNS_MAX 2
#define GRPH_FIELDS_MAX 12

/* The chunks of records, in the order a file holds them: a run's chunk after the chunk
   whose records point into it. */
typedef enum GrphChunk
{
    GRPH_PNTS = 0,
    GRPH_STYL,
    GRPH_TSTY,
    GRPH_PATH,
    GRPH_SEGS,
    GRPH_GRUP,
    GRPH_TEXT,
    GRPH_SYMB,
    GRPH_INPT,
    GRPH_INST,
    GRPH_TAGS,
    GRPH_HITS,
    GRPH_EMIT,
    GRPH_TIME,
    GRPH_TRAK,
    GRPH_KEYS,
    GRPH_STMC,
    GRPH_STAT,
    GRPH_TRAN,
    GRPH_DRIV,
    GRPH_CHUNK_COUNT
} GrphChunk;

typedef enum GrphType
{
    GRPH_TYPE_U8 = 0,
    GRPH_TYPE_U16,
    GRPH_TYPE_I16,
    GRPH_TYPE_U32,
    GRPH_TYPE_I32,
    GRPH_TYPE_TEXT              /* a u32 index of a text */
} GrphType;

typedef struct GrphField
{
    const char *name;           /* 0: reserved, written 0 */
    GrphType type;
} GrphField;

/* A record's run in another chunk: its fields holding the run's first record and count. */
typedef struct GrphRun
{
    GrphChunk chunk;
    uint32_t firstField;
    uint32_t countField;
} GrphRun;

typedef struct GrphChunkSpec
{
    const char *tag;
    const GrphField *fields;
    uint32_t fieldCount;
    uint32_t recordSize;        /* in a file */
    uint32_t structSize;        /* in a document */
    GrphRun runs[GRPH_RUNS_MAX];
    uint32_t runCount;
} GrphChunkSpec;

const GrphChunkSpec *Grph_ChunkSpec(GrphChunk chunk);
uint32_t Grph_TypeSize(GrphType type);

/* An enumeration's values by their names, the name of a value not used 0. */
typedef struct GrphEnum
{
    GrphChunk chunk;
    const char *field;
    const char *const *names;
    uint32_t count;
} GrphEnum;

typedef struct GrphFlag
{
    GrphChunk chunk;
    const char *field;
    uint32_t bit;
} GrphFlag;

typedef enum GrphObjectKind
{
    GRPH_KIND_POINT = 0,
    GRPH_KIND_STYLE,
    GRPH_KIND_TEXT_STYLE,
    GRPH_KIND_PATH,
    GRPH_KIND_GROUP,
    GRPH_KIND_LABEL,
    GRPH_KIND_SYMBOL,
    GRPH_KIND_INPUT,
    GRPH_KIND_INSTANCE,
    GRPH_KIND_EVENT,
    GRPH_KIND_TIMELINE,
    GRPH_KIND_MACHINE,
    GRPH_KIND_STATE,
    GRPH_KIND_COUNT
} GrphObjectKind;

#define GRPH_KIND_BIT(kind) (1u << (kind))

typedef enum GrphUnit
{
    GRPH_UNIT_MM = 0,           /* tenths of a millimetre */
    GRPH_UNIT_DEG,              /* millidegrees */
    GRPH_UNIT_FRAC,             /* thousandths */
    GRPH_UNIT_ID,
    GRPH_UNIT_INDEX,            /* a colour's number */
    GRPH_UNIT_FLAG
} GrphUnit;

/* What a track keys or a drive sets, and the kinds of object it may be of. */
typedef struct GrphProperty
{
    uint16_t code;
    const char *name;
    uint32_t kinds;             /* GRPH_KIND_BIT of each */
    GrphUnit unit;
} GrphProperty;

/* Each property's code. */
enum
{
    GRPH_PROPERTY_X = 1,
    GRPH_PROPERTY_Y = 2,
    GRPH_PROPERTY_Z = 3,
    GRPH_PROPERTY_ROTATION = 16,
    GRPH_PROPERTY_SCALE_X = 17,
    GRPH_PROPERTY_SCALE_Y = 18,
    GRPH_PROPERTY_OPACITY = 19,
    GRPH_PROPERTY_TRIM_START = 32,
    GRPH_PROPERTY_TRIM_END = 33,
    GRPH_PROPERTY_STYLE = 34,
    GRPH_PROPERTY_TEXT_STYLE = 48,
    GRPH_PROPERTY_VISIBLE = 64,
    GRPH_PROPERTY_STROKE = 80,
    GRPH_PROPERTY_FILL = 81,
    GRPH_PROPERTY_WIDTH = 82,
    GRPH_PROPERTY_PLACE = 83
};

const GrphEnum *Grph_Enums(uint32_t *count);
const GrphFlag *Grph_Flags(uint32_t *count);
const GrphProperty *Grph_Properties(uint32_t *count);
/* 0 when no property has the code. */
const GrphProperty *Grph_PropertyByCode(uint16_t code);

enum
{
    GRPH_FILL_NONE = 0,
    GRPH_FILL_SOLID,
    GRPH_FILL_HATCHED,
    GRPH_FILL_RAMP,
    GRPH_FILL_GLOW
};

enum
{
    GRPH_LINE_SOLID = 0,
    GRPH_LINE_DASHED,
    GRPH_LINE_DOTTED,
    GRPH_LINE_NONE
};

enum
{
    GRPH_CAP_BUTT = 0,
    GRPH_CAP_ROUND,
    GRPH_CAP_SQUARE
};

enum
{
    GRPH_JOIN_MITER = 0,
    GRPH_JOIN_ROUND,
    GRPH_JOIN_BEVEL
};

enum
{
    GRPH_ALIGN_LEFT = 0,
    GRPH_ALIGN_CENTRE,
    GRPH_ALIGN_RIGHT
};

enum
{
    GRPH_SEGMENT_LINE = 1,
    GRPH_SEGMENT_ARC,
    GRPH_SEGMENT_CUBIC,
    GRPH_SEGMENT_MOVE
};

enum
{
    GRPH_INPUT_BOOL = 1,
    GRPH_INPUT_NUMBER,
    GRPH_INPUT_TRIGGER,
    GRPH_INPUT_COLOUR
};

enum
{
    GRPH_GESTURE_PRESS = 1,
    GRPH_GESTURE_RELEASE,
    GRPH_GESTURE_CLICK,
    GRPH_GESTURE_ENTER,
    GRPH_GESTURE_LEAVE
};

enum
{
    GRPH_EASING_STEP = 0,
    GRPH_EASING_LINEAR,
    GRPH_EASING_CUBIC
};

enum
{
    GRPH_MODE_ONCE = 0,
    GRPH_MODE_LOOP,
    GRPH_MODE_SCRUB
};

enum
{
    GRPH_TEST_EQUAL = 1,
    GRPH_TEST_UNEQUAL,
    GRPH_TEST_BELOW,
    GRPH_TEST_ABOVE,
    GRPH_TEST_WITHIN,
    GRPH_TEST_ANY
};

#define GRPH_PATH_CLOSED 0x0001u
#define GRPH_ARC_CLOCKWISE 0x01u
#define GRPH_ARC_CIRCLE 0x02u
#define GRPH_GROUP_SYMBOL 0x0001u
#define GRPH_INSTANCE_MIRROR_X 0x0001u
#define GRPH_INSTANCE_MIRROR_Y 0x0002u

/* The records, each chunk's fields in its table's order. */

typedef struct GrphPoint
{
    uint32_t id;
    int32_t x;
    int32_t y;
    int32_t z;
} GrphPoint;

typedef struct GrphStyle
{
    uint32_t id;
    int32_t width;
    uint16_t stroke;
    uint16_t fill;
    uint8_t fillKind;
    uint8_t line;
    uint8_t cap;
    uint8_t join;
} GrphStyle;

typedef struct GrphTextStyle
{
    uint32_t id;
    int32_t size;
    uint16_t colour;
    uint8_t weight;
    uint8_t align;
} GrphTextStyle;

typedef struct GrphPath
{
    uint32_t id;
    uint32_t group;
    uint32_t style;
    uint32_t start;
    uint16_t flags;
    int16_t order;
    uint32_t first;
    uint32_t count;
} GrphPath;

typedef struct GrphSegment
{
    uint8_t kind;
    uint8_t flags;
    uint32_t p1;
    uint32_t p2;
    uint32_t p3;
} GrphSegment;

typedef struct GrphGroup
{
    uint32_t id;
    uint32_t parent;
    uint32_t origin;
    uint32_t clip;
    int32_t rotation;
    int32_t scaleX;
    int32_t scaleY;
    int32_t opacity;
    int16_t order;
    uint16_t flags;
} GrphGroup;

typedef struct GrphLabel
{
    uint32_t id;
    uint32_t group;
    uint32_t style;
    uint32_t anchor;
    int32_t maxWidth;
    uint32_t text;
    int16_t order;
    uint8_t decimals;
    uint32_t input;
    int32_t divisor;
} GrphLabel;

typedef struct GrphSymbol
{
    uint32_t id;
    uint32_t name;
    uint32_t root;
    uint32_t first;
    uint32_t count;
} GrphSymbol;

typedef struct GrphInput
{
    uint32_t id;
    uint32_t name;
    uint8_t kind;
    int32_t min;
    int32_t max;
    int32_t initial;
} GrphInput;

typedef struct GrphInstance
{
    uint32_t id;
    uint32_t group;
    uint32_t symbol;
    uint32_t file;
    uint32_t symbolName;
    uint32_t position;
    int32_t rotation;
    int32_t scaleX;
    int32_t scaleY;
    uint16_t flags;
    int16_t order;
} GrphInstance;

typedef struct GrphTag
{
    uint32_t object;
    uint32_t key;
    uint32_t value;
} GrphTag;

typedef struct GrphHit
{
    uint32_t object;
    uint8_t gesture;
    uint32_t input;
} GrphHit;

typedef struct GrphEvent
{
    uint32_t id;
    uint32_t name;
    int32_t value;
} GrphEvent;

typedef struct GrphTimeline
{
    uint32_t id;
    uint32_t symbol;
    uint32_t length;
    uint32_t first;
    uint32_t count;
} GrphTimeline;

typedef struct GrphTrack
{
    uint32_t object;
    uint16_t property;
    uint32_t first;
    uint32_t count;
} GrphTrack;

typedef struct GrphKey
{
    uint32_t time;
    int32_t value;
    uint8_t easing;
    int16_t e1;
    int16_t e2;
    int16_t e3;
    int16_t e4;
} GrphKey;

typedef struct GrphMachine
{
    uint32_t id;
    uint32_t symbol;
    uint32_t initial;
    uint32_t first;
    uint32_t count;
    uint32_t firstTransition;
    uint32_t transitionCount;
} GrphMachine;

typedef struct GrphState
{
    uint32_t id;
    uint32_t timeline;
    uint8_t mode;
    uint32_t input;
    int32_t speed;
    uint32_t next;
    uint32_t event;
} GrphState;

typedef struct GrphTransition
{
    uint32_t from;
    uint32_t to;
    uint32_t input;
    uint8_t test;
    int32_t a;
    int32_t b;
    uint32_t crossfade;
    uint32_t event;
} GrphTransition;

typedef struct GrphDrive
{
    uint32_t input;
    uint32_t object;
    uint16_t property;
} GrphDrive;

typedef struct GrphRecords
{
    void *records;              /* the chunk's record type, count of them */
    uint32_t count;
} GrphRecords;

typedef struct GrphDoc
{
    uint16_t version;
    DcStr *texts;
    uint32_t textCount;         /* the empty text at 0 among them */
    GrphRecords chunks[GRPH_CHUNK_COUNT];
} GrphDoc;

/* Why a reader refuses a file, the specification's validity in its order. */
typedef enum GrphFault
{
    GRPH_FAULT_NONE = 0,
    GRPH_FAULT_NOT_RIFF,
    GRPH_FAULT_RIFF_SIZE,
    GRPH_FAULT_CHUNK_HEAD_PAST_END,
    GRPH_FAULT_CHUNK_PAST_END,
    GRPH_FAULT_HEAD_NOT_FIRST,
    GRPH_FAULT_CHUNK_TWICE,
    GRPH_FAULT_CHUNKS_TOO_MANY,
    GRPH_FAULT_HEAD_TOO_SHORT,
    GRPH_FAULT_VERSION_UNKNOWN,
    GRPH_FAULT_STRS_TOO_SHORT,
    GRPH_FAULT_STRS_PAST_SIZE,
    GRPH_FAULT_STRS_NOT_SIZE,
    GRPH_FAULT_CHUNK_TOO_SHORT,
    GRPH_FAULT_RECORD_TOO_SHORT,
    GRPH_FAULT_CHUNK_NOT_COUNT,
    GRPH_FAULT_PADDING_PAST_END,
    GRPH_FAULT_NO_HEAD,
    GRPH_FAULT_TEXT_NOT_UTF8,
    GRPH_FAULT_TEXT_PAST_STRS,
    GRPH_FAULT_COUNT
} GrphFault;

typedef struct GrphFaultAt
{
    GrphFault fault;
    uint32_t at;                /* the octet offset of the chunk or field it is found in */
} GrphFaultAt;

/* The conformance cases' name of a fault, and a sentence for a person. */
const char *Grph_FaultName(GrphFault fault);
const char *Grph_FaultText(GrphFault fault);

/* DC_OK: doc read, its records and texts in arena. DC_ERR_INVALID: refused, why in *fault.
   DC_ERR_NO_SPACE: arena too small. */
DcStatus Grph_Read(const uint8_t *octets, uint32_t length, Arena *arena, GrphDoc *doc, GrphFaultAt *fault);

/* The file of doc as the format's writer lays it out: every run in the order its parents
   come, a run past its chunk empty, each text once in the order first met, the empty text
   as 0, chunks without records left out. A file written by that writer reads and writes
   back to its own octets. DC_ERR_NO_SPACE when cap is too small, *length then the file's
   length, or when scratch is, *length then 0. */
DcStatus Grph_Write(const GrphDoc *doc, Arena *scratch, uint8_t *out, uint32_t cap, uint32_t *length);

typedef enum GrphProblemKind
{
    GRPH_PROBLEM_RUN_PAST_CHUNK = 0,
    GRPH_PROBLEM_ID_ZERO,
    GRPH_PROBLEM_ID_TWICE,
    GRPH_PROBLEM_REFERENCE_NONE,
    GRPH_PROBLEM_REFERENCE_WRONG_KIND,
    GRPH_PROBLEM_SEGMENT_KIND,
    GRPH_PROBLEM_PROPERTY_UNKNOWN,
    GRPH_PROBLEM_INSTANCE_EMPTY,
    GRPH_PROBLEM_GROUP_CYCLE,
    GRPH_PROBLEM_SYMBOL_PLACES_ITSELF,
    GRPH_PROBLEM_KIND_COUNT
} GrphProblemKind;

#define GRPH_FIELD_NONE 0xFFFFFFFFu

/* What a writer checks and a reader does not, found in a record: its chunk, its index
   there, the field and the value concerned when there is one. */
typedef struct GrphProblem
{
    GrphProblemKind kind;
    GrphChunk chunk;
    uint32_t record;
    uint32_t field;
    uint32_t value;
} GrphProblem;

typedef void (*GrphProblemSink)(void *context, const GrphProblem *problem);

const char *Grph_ProblemName(GrphProblemKind kind);
const char *Grph_ProblemText(GrphProblemKind kind);

/* Every problem of doc told to sink, in the order the format's checker finds them, and
   their number in *count. DC_ERR_NO_SPACE when scratch is too small. */
DcStatus Grph_Check(const GrphDoc *doc, Arena *scratch, GrphProblemSink sink, void *context, uint32_t *count);

#endif /* GRPH_H */
