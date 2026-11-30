/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_COMPILE_H
#define DDF_COMPILE_H

/* A DDF compiled: its sub-devices with their items, each item's
   parse, read and write functions, and its bindings with their reports, in an arena
   of the caller's, immutable once made. The generic items (generic/items/) are
   compiled the same way, and a DDF's item takes from the generic item of its name
   what it does not state, as legacy deCONZ's DDF_MergeGenericItems does: the three
   functions unless the item is static, the refresh interval, access, public and the
   default, and always the generic item's implicit and managed flags.

   The shape is the DDF schema's (ddf-tools' validator, devcap1 and resourceitem1).
   What a DDF says that p4 does not use yet (an item's values and description, a
   sub-device's meta, buttons and button events) is skipped and counted; a key the
   schema does not know is counted too. A malformed report is left out of its binding
   and counted, as legacy's DDF_ParseZclReport leaves it out; anything else malformed
   refuses the DDF, naming where, and leaves the arena as it was. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "ddf_index.h"
#include "js_parse.h"
#include "dc_atom.h"
#include "json_parse.h"

#define DDF_AT_MAX 8                    /* attributes one function names: the corpus's most is 7 */
#define DDF_NUMTOSTR_MAX 16
#define DDF_FINGERPRINT_CLUSTER_MAX 32
#define DDF_GENERIC_MAX 512             /* generic items: legacy has 232 */
#define DDF_GENERIC_COMMAND_MAX 64
#define DDF_SUBDEVICE_COMMAND_MAX 32    /* a sub-device's own command entries in its DDF */
#define DDF_BUTTON_EVENT_MAX 32         /* a sub-device's buttonevents: the corpus's most is 18 */
#define DDF_OFFERED_COMMAND_MAX (DDF_GENERIC_COMMAND_MAX + DDF_SUBDEVICE_COMMAND_MAX) /* a sub-device offered */
#define DDF_GENERIC_FUNCTION_MAX 16     /* function files (devices/generic/functions/) */
#define DDF_FIELD_MAX 16                /* a scripted function's fields */
#define DDF_DEVICE_ITEM_MAX 16          /* the device's own items: legacy's Device has 11 */
#define DDF_VIRTUAL_TYPE_MAX 24        /* virtual sensors' types: legacy's 18 CLIP types and Daylight */
#define DDF_VIRTUAL_ITEM_MAX 16        /* a virtual type's items: CLIPLightLevel has 13 */
#define DDF_KEEP_EXCEPT_MAX 4           /* values an item is not kept at: attr/mode has one */
#define DDF_COMMAND_PARAM_MAX 8
#define DDF_COMMAND_TARGET_MAX 8        /* as a state change's (STATE_CHANGE_TARGET_MAX) */
#define DDF_COMMAND_REQUIRES_MAX 8
#define DDF_COMMAND_CLUSTERS_MAX 4
#define DDF_MATCH_ITEMS_MAX 4           /* items a matchexpr names: the corpus's most is 1 */
#define DDF_EP_ANY 0xff                 /* a function's endpoint: any */
#define DDF_EP_AUTO 0x00                /* the sub-device's own */
#define DDF_CMD_ANY 0x100

typedef enum DdfFn
{
    DDF_FN_ABSENT = 0,              /* the item states no such function */
    DDF_FN_NONE = 1,                /* "none": it explicitly has none */
    DDF_FN_ZCL_ATTR = 2,            /* the default when an object names no fn */
    DDF_FN_ZCL_CMD = 3,
    DDF_FN_IAS_ZONESTATUS = 4,
    DDF_FN_NUMTOSTR = 5,
    DDF_FN_TIME = 6,
    DDF_FN_SCRIPTED = 7             /* any other name: a function file's */
} DdfFn;

/* A member of a scripted function as its DDF writes it, but its fn, for the script's Param: a JSON
   number, or a string a DDF writes a number as ("0x01"), a number; another string a
   string; a bool a bool. An array or an object is not kept. */
typedef struct DdfField
{
    DcAtom name;
    uint8_t isText;
    uint8_t isBool;
    double number;
    const char *text;
} DdfField;

typedef enum DdfValueKind
{
    DDF_VALUE_NONE = 0,
    DDF_VALUE_BOOL = 1,
    DDF_VALUE_NUMBER = 2,
    DDF_VALUE_STRING = 3
} DdfValueKind;

typedef struct DdfValue
{
    uint8_t kind;                   /* DdfValueKind */
    int64_t number;                 /* a bool as 0 or 1 */
    const char *text;
} DdfValue;

typedef struct DdfNumToStr
{
    int64_t number;
    const char *text;
} DdfNumToStr;

typedef struct DdfFunction
{
    uint8_t fn;                     /* DdfFn */
    uint8_t hasEp;
    uint8_t ep;                     /* DDF_EP_ANY, DDF_EP_AUTO or an endpoint */
    uint8_t hasCluster;
    uint16_t cluster;
    uint8_t atCount;
    uint16_t at[DDF_AT_MAX];
    uint8_t hasMf;
    uint16_t mf;
    uint8_t hasCmd;
    uint16_t cmd;                   /* or DDF_CMD_ANY */
    uint8_t hasFc;
    uint8_t fc;
    uint8_t hasDt;
    uint8_t dt;
    uint8_t isNoSeq;                /* a read's answer of any sequence number */
    DcAtom name;                    /* a scripted function's, as its DDF writes it */
    uint8_t fieldCount;
    const DdfField *fields;         /* a scripted function's members, in the arena */
    uint32_t stateTimeout;          /* write, seconds; 0: none */
    uint32_t changeTimeout;
    const char *eval;               /* 0: none */
    const char *script;             /* a .js file, relative to the DDF's directory; 0: none */
    const JsProgram *program;       /* the eval, or the script's content, compiled; 0: none, or it did not compile */
    const char *mask;               /* ias:zonestatus, as written */
    const char *srcItem;            /* numtostr */
    const char *op;
    uint8_t toCount;
    const DdfNumToStr *to;          /* numtostr's table, in the arena */
} DdfFunction;

typedef struct DdfItem
{
    DcAtom name;                    /* atoms of the generic items' table */
    DcAtom datatype;                /* the generic item's; 0: not known */
    char access;                    /* 'R', 'W', 'B' for RW; 0: not stated */
    uint8_t hasPublic;
    uint8_t isPublic;
    uint8_t isImplicit;
    uint8_t isManaged;
    uint8_t isAwake;
    uint8_t isStatic;
    uint8_t hasRange;
    int64_t rangeMin;
    int64_t rangeMax;
    int32_t refreshInterval;        /* seconds; -1: none */
    DcAtom format;                  /* a time's, of the generic item; 0: none */
    DcAtom zone;
    DcAtom stamp;                   /* a time's, of the generic item; 0: none */
    int32_t stampInterval;          /* seconds; -1: none */
    uint8_t isNotKept;              /* the generic item's "keep": false */
    uint8_t keepExceptCount;        /* its "keep.except": values it is not kept at */
    int64_t keepExcept[DDF_KEEP_EXCEPT_MAX];
    DdfValue defaultValue;          /* or the static value, when isStatic */
    DdfFunction parse;
    DdfFunction read;
    DdfFunction write;
} DdfItem;

typedef struct DdfFingerprint
{
    uint8_t isGiven;
    uint8_t endpoint;
    uint16_t profileId;
    uint16_t deviceId;
    uint8_t inCount;
    uint16_t in[DDF_FINGERPRINT_CLUSTER_MAX];
    uint8_t outCount;
    uint16_t out[DDF_FINGERPRINT_CLUSTER_MAX];
} DdfFingerprint;

/* A command's parameter. */
typedef struct DdfParam
{
    DcAtom name;
    DcAtom datatype;                /* an item's datatype's name */
    uint8_t hasRange;
    int64_t rangeMin;
    int64_t rangeMax;
    DdfValue defaultValue;          /* DDF_VALUE_NONE: it must be given */
} DdfParam;

/* A target: an item and the expression of its value. */
typedef struct DdfTarget
{
    DcAtom item;
    const char *expr;
    const JsProgram *program;       /* 0: it did not compile */
} DdfTarget;

/* A command: a generic one, or a DDF's entry, which changes the generic one of its name
   by the fields it has, takes it away, or is the DDF's own. */
typedef struct DdfCommand
{
    DcAtom name;
    const char *description;        /* 0: none */
    uint8_t isDisabled;             /* a DDF's entry: taken from the sub-device */
    uint8_t hasParams;              /* the fields it gives, which take the generic's place whole */
    uint8_t hasTargets;
    uint8_t hasRequires;
    uint8_t hasClusters;
    uint8_t hasSend;
    uint8_t hasStateTimeout;
    uint8_t hasChangeTimeout;
    uint32_t stateTimeout;          /* seconds */
    uint32_t changeTimeout;
    uint32_t paramCount;
    DdfParam params[DDF_COMMAND_PARAM_MAX];
    uint32_t targetCount;
    DdfTarget targets[DDF_COMMAND_TARGET_MAX];
    uint32_t requiresCount;
    DcAtom requires[DDF_COMMAND_REQUIRES_MAX];
    uint32_t clusterCount;
    uint16_t clusters[DDF_COMMAND_CLUSTERS_MAX];   /* the server clusters its endpoint must have */
    DdfFunction send;               /* fn DDF_FN_ABSENT: none */
    const char *payload;            /* the send's static payload, hex; 0: none */
} DdfCommand;

typedef struct DdfSubDevice
{
    DcAtom type;                    /* resolved from its $TYPE_ constant */
    uint8_t isLight;                /* restapi /lights; else /sensors */
    uint8_t endpoint;               /* the uniqueid's endpoint */
    uint8_t hasCluster;             /* the uniqueid's cluster, its third part */
    uint16_t cluster;
    DdfFingerprint fingerprint;
    uint32_t itemCount;
    DdfItem *items;
    uint32_t commandCount;          /* its DDF's command entries, which a lookup merges with the generic ones */
    DdfCommand *commands;
    uint32_t buttonEventCount;      /* its buttonevents' keys, each once, in the file's order */
    uint32_t *buttonEvents;
} DdfSubDevice;

typedef struct DdfReport
{
    uint16_t at;
    uint8_t dt;
    uint8_t hasMf;
    uint16_t mf;
    uint16_t min;
    uint16_t max;
    uint8_t hasChange;
    uint32_t change;
} DdfReport;

typedef struct DdfBinding
{
    uint8_t isGroupcast;
    uint8_t srcEp;
    uint8_t hasDstEp;
    uint8_t dstEp;
    uint16_t cluster;
    uint8_t configGroup;
    uint32_t reportCount;
    DdfReport *reports;
} DdfBinding;

typedef struct DdfDevice
{
    const char *path;
    const JsProgram *matchExpr;     /* compiled; 0: none, or it did not compile */
    uint32_t matchItemCount;        /* the items its matchexpr names in R.item('...'), which the interview reads */
    DcAtom matchItems[DDF_MATCH_ITEMS_MAX];
    uint8_t isSleeper;
    uint8_t hasMgmtBind;            /* supportsMgmtBind is stated; legacy reads the table when it is not */
    uint8_t supportsMgmtBind;
    uint32_t subDeviceCount;
    DdfSubDevice *subDevices;
    uint32_t bindingCount;
    DdfBinding *bindings;
} DdfDevice;

/* An item of the device's own resource, and the field of the device it mirrors. */
typedef struct DdfDeviceItem
{
    DcAtom name;                    /* a generic item's */
    DcAtom source;                  /* 0: none, its item file's default */
} DdfDeviceItem;

/* An item of a virtual sensor's type: its default, legacy's for the type, beside its item
   file's; hidden, kept but not public; optional, made only when a client gives it. */
typedef struct DdfVirtualItem
{
    DcAtom name;                    /* a generic item's */
    uint8_t isHidden;
    uint8_t isOptional;
    uint8_t hasDefault;
    DdfValue defaultValue;
} DdfVirtualItem;

/* A virtual sensor's type (devices/generic/resources/, "virtual": true): a CLIP sensor's, the
   Daylight sensor's, and its items. */
typedef struct DdfVirtualType
{
    DcAtom type;
    DcAtom modelId;                         /* the one a sensor of the type is made with; 0: none */
    DcAtom manufacturer;
    DcAtom swVersion;
    uint32_t itemCount;
    DdfVirtualItem items[DDF_VIRTUAL_ITEM_MAX];
} DdfVirtualType;

/* A function file: what a scripted function of name does for each access. parse's
   program finds the item's value in a frame; read and write are a zcl:cmd's frames,
   write's program making its payload. An access the file does not name is DDF_FN_ABSENT. */
typedef struct DdfFunctionFile
{
    DcAtom name;
    DdfFunction parse;
    DdfFunction read;
    DdfFunction write;
} DdfFunctionFile;

typedef struct DdfGeneric
{
    DcAtoms *atoms;                 /* the names of these items and of every DDF compiled with them */
    uint32_t count;
    DdfItem items[DDF_GENERIC_MAX];
    uint32_t commandCount;
    DdfCommand commands[DDF_GENERIC_COMMAND_MAX];
    uint32_t deviceItemCount;       /* the device's own resource (devices/generic/resources/device.json) */
    DdfDeviceItem deviceItems[DDF_DEVICE_ITEM_MAX];
    uint32_t functionCount;
    DdfFunctionFile functions[DDF_GENERIC_FUNCTION_MAX];
    uint32_t virtualTypeCount;
    DdfVirtualType virtualTypes[DDF_VIRTUAL_TYPE_MAX];
} DdfGeneric;

/* What a compile met besides what it made. */
typedef struct DdfCompileReport
{
    const char *refusal;            /* why a DDF was refused, 0 when it was not */
    uint32_t subDevice;             /* where: the sub-device and item, when they apply */
    uint32_t item;
    uint32_t skipped;               /* parts known and not used yet */
    uint32_t droppedReports;        /* malformed reports left out, as legacy leaves them out */
    uint32_t scripts;               /* evals, scripts and matchexprs compiled */
    uint32_t scriptsRefused;        /* that did not compile, or whose file could not be read */
    const char *scriptRefusal;      /* why the first did not, when one did not */
    uint32_t scriptPosition;
    uint32_t unknownKeys;
    uint32_t functionsUnknown;      /* scripted functions no function file of the generic set's has */
} DdfCompileReport;

/* Reads a function's script, named relative to the directory of the file at path: DC_OK,
   its text, valid until the next read, and its length. The scan gives one; without
   one, scripts are not compiled. */
typedef struct DdfScriptReader
{
    DcStatus (*read)(void *context, const char *path, const char *script, const char **text, uint32_t *length);
    void *context;
} DdfScriptReader;

/* No generic items yet; names become atoms of atoms, which outlives generic. */
void DdfGeneric_Init(DdfGeneric *generic, DcAtoms *atoms);
/* One generic item file (resourceitem1) at path into generic, its strings and its evals'
   programs in arena; one of an id generic has takes its place, so a later location's
   file of the same id stands. Its scripts are read by each DDF that takes the item, relative to
   that DDF, as legacy reads them after the merge; scripts is for a caller that wants them
   read relative to the item's own file instead, which legacy never does. */
DcStatus DdfGeneric_AddFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                            const DdfScriptReader *scripts, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                            DdfCompileReport *report);
const DdfItem *DdfGeneric_Item(const DdfGeneric *generic, DcAtom name);
/* One generic command file (resourcecommand1) into
   generic, its strings and programs in arena; one of an id generic has takes its place,
   so a later location's file of the same id stands. Scripts are read relative to the
   file, by scripts when it is given. */
DcStatus DdfGeneric_AddCommandFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                   const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                                   uint32_t tokenMax, DdfCompileReport *report);
const DdfCommand *DdfGeneric_Command(const DdfGeneric *generic, DcAtom name);
/* One function file into generic, its scripts
   read relative to it by scripts; one of a name generic has takes its place. */
DcStatus DdfGeneric_AddFunctionFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                    const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                                    uint32_t tokenMax, DdfCompileReport *report);
const DdfFunctionFile *DdfGeneric_Function(const DdfGeneric *generic, DcAtom name);
/* A virtual sensor's type from its resource file into generic, of its items (DdfGeneric_AddFile
   first); a type of the same name replaced. DC_ERR_INVALID with report->refusal for a file of
   no type, of an item no item file defines, or of too many; DC_ERR_NO_SPACE when full. */
DcStatus DdfGeneric_AddVirtualFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                   Arena *arena, cj_token *tokens, uint32_t tokenMax, DdfCompileReport *report);

/* The virtual type of name; 0 for none. */
const DdfVirtualType *DdfGeneric_VirtualType(const DdfGeneric *generic, DcAtom type);

/* The device's own resource file (p4-resource1: "items", each a "name" of an item generic
   has and the "source" it mirrors) into generic, in the place of one it had; refused for an
   item no file of generic defines, or more than DDF_DEVICE_ITEM_MAX. */
DcStatus DdfGeneric_SetDeviceFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                  Arena *arena, cj_token *tokens, uint32_t tokenMax, DdfCompileReport *report);


/* A device DDF into arena, merged with generic; constants resolve its $TYPE_ names,
   and its names join the constants' atom table, which must be generic's too.
   Every eval, script and matchexpr is compiled into the arena (js_parse.h). One that
   does not compile is counted and leaves its function without a program, the DDF
   standing, as legacy keeps a DDF whose JavaScript does not compile. */
DcStatus Ddf_Compile(const char *text, uint32_t length, const char *path, const DdfIndex *constants,
                     const DdfGeneric *generic, const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                     uint32_t tokenMax, const DdfDevice **out, DdfCompileReport *report);

/* A number of a DDF, written as a JSON integer or as a hex string ("0x0006"), within max. */
int DdfCompile_Number(JsonParse *json, cj_token_ref ref, uint64_t max, uint64_t *out);

#endif /* DDF_COMPILE_H */
