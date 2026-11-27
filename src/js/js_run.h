/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JS_RUN_H
#define JS_RUN_H

/* A DDF script run, as legacy deCONZ runs one with duk_peval_string:
   global, non-strict code, whose result is its completion value (ECMA-262 5.1 12),
   undefined when it has none. Every name it declares is hoisted; one it assigns
   without declaring becomes a global; nothing of it outlives the run.

   The built-ins are those the DDFs use (docs/internal/ddf-js-survey.md §3), with
   legacy's own String.prototype.padStart. The host objects, Item, Attr, R and the
   items R.item() names, and ZclFrame, are the host's to answer through JsHost; which
   of them a run has depends on what it runs for, as in legacy. A command's run has
   Param too, which legacy has not (docs/internal/ddf-commands.md §4). An uncaught throw, an
   error the language raises or a limit reached ends the run, with the error.

   Everything a run makes is in the scratch arena, which the caller rewinds after. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "js_parse.h"
#include "js_value.h"

#define JS_STEPS_MAX 100000             /* statements and loop turns in one run */
#define JS_ENDPOINTS_MAX 16

typedef struct JsHost
{
    void *context;
    int hasItem;                    /* parse, read and write have Item; matchexpr has not */
    int hasAttr;                    /* parse of an attribute */
    int hasFrame;                   /* parse of a frame */
    int hasParam;                   /* a command's: Param */
    int32_t srcEp;                  /* 255 without an indication, as legacy sets it */
    int32_t clusterId;              /* 0xFFFF without one */
    double nowMs;                   /* the wall clock, for new Date() */
    uint32_t endpointCount;         /* R.endpoints */
    uint8_t endpoints[JS_ENDPOINTS_MAX];

    /* An item's value: name 0 for Item itself, else an R.item()'s, which as in legacy is
       the current item when the resource has none of that name. DC_ERR_NOT_FOUND, no item
       at all (a matchexpr has no current one), is a ReferenceError; DC_ERR_INVALID, a
       type the item cannot give (Double, Array), a TypeError; as legacy's getter throws.
       DC_ERR_NO_SPACE, here and from every callback, ends the run as the arena's own. */
    DcStatus (*itemGet)(void *context, Arena *arena, const char *name, JsValue *out);
    /* Given only a bool, a number or a string, the rest being a TypeError already.
       DC_ERR_NOT_FOUND is a ReferenceError; DC_ERR_INVALID, a value the item does not
       take, a TypeError; as legacy's setter throws. */
    DcStatus (*itemSet)(void *context, const char *name, const JsValue *value);
    /* Attr's members, val and id among them; DC_ERR_NOT_FOUND gives undefined. */
    DcStatus (*attrGet)(void *context, Arena *arena, const char *member, JsValue *out);
    /* ZclFrame.at(index); DC_ERR_INVALID for one out of the frame: a RangeError. */
    DcStatus (*frameAt)(void *context, uint32_t index, uint8_t *out);
    /* ZclFrame's other members: cmd, payloadSize, isClCmd; DC_ERR_NOT_FOUND gives undefined. */
    DcStatus (*frameGet)(void *context, const char *member, JsValue *out);
    int (*hasCluster)(void *context, uint32_t endpoint, uint32_t cluster);
    /* Param.<name>: a parameter's value; DC_ERR_NOT_FOUND gives undefined. It takes no
       value: an assignment is ignored, as non-strict code ignores one to a property
       without a setter. */
    DcStatus (*paramGet)(void *context, Arena *arena, const char *name, JsValue *out);

    /* A DDF function's own script (docs/internal/ddf-function-scripts.md), which legacy
       has not: 0 in every other run, where these members are not there. */
    /* Attr.<member> = value; 0: ignored, as legacy's Attr has no setter. */
    DcStatus (*attrSet)(void *context, Arena *arena, const char *member, const JsValue *value);
    /* ZclFrame.length(offset, type): the octets of the payload's value of the ZCL type at
       offset, as legacy's library reads one; 0 for one it does not read or that does not fit. */
    uint32_t (*frameLength)(void *context, uint32_t offset, uint32_t type);
    /* ZclFrame.value(offset, type): that value as Attr.val gives a value of the type;
       DC_ERR_INVALID for one whose length is 0, a RangeError. */
    DcStatus (*frameValue)(void *context, Arena *arena, uint32_t offset, uint32_t type, JsValue *out);
} JsHost;

/* DC_OK with the result; DC_ERR_INVALID with error for a throw, an error or a limit;
   DC_ERR_NO_SPACE when the scratch arena runs out. */
DcStatus Js_Run(const JsProgram *program, const JsHost *host, Arena *scratch, JsValue *result, JsError *error);

/* JSON.stringify(value) (15.12.3) into arena; undefined for a value with no JSON form. */
DcStatus Js_Stringify(Arena *arena, const JsValue *value, JsValue *out);

#endif /* JS_RUN_H */
