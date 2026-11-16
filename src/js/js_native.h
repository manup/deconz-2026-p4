/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JS_NATIVE_H
#define JS_NATIVE_H

/* The interpreter's inside, js_run.c's and the built-ins': one run's state, and what
   the built-ins and host objects answer for property access, calls and `new`
   (ECMA-262 5.1 15, as far as docs/internals/ddf-js-survey.md §3 and §4 reach). Not for
   use beyond src/js/: js_run.h is the interface. */

#include <stdint.h>
#include "js_run.h"

typedef struct JsRun
{
    const JsHost *host;
    Arena *arena;
    JsError *error;
    uint32_t steps;
    uint32_t depth;
    JsObject *globals;              /* the script's own variables */
} JsRun;

/* An error raised in the run: always DC_ERR_INVALID. */
DcStatus JsRun_Raise(JsRun *run, JsErrorKind kind, const char *message);
/* The arena ran out: always DC_ERR_NO_SPACE, the error a limit's. */
DcStatus JsRun_NoSpace(JsRun *run);

/* A global that is no variable of the script's: a built-in, or a host object the run has.
   DC_ERR_NOT_FOUND for none. */
DcStatus JsNative_Global(JsRun *run, const char *name, uint32_t length, JsValue *out);
/* base[key]; a method comes with its object. */
DcStatus JsNative_Get(JsRun *run, const JsValue *base, const JsValue *key, JsValue *out);
/* base[key] = value; what has no setter ignores it, as non-strict code does. */
DcStatus JsNative_Set(JsRun *run, const JsValue *base, const JsValue *key, const JsValue *value);
DcStatus JsNative_Call(JsRun *run, const JsValue *callee, const JsValue *args, uint32_t count, JsValue *out);
DcStatus JsNative_New(JsRun *run, const JsValue *callee, const JsValue *args, uint32_t count, JsValue *out);
/* key in object (11.8.7). */
DcStatus JsNative_In(JsRun *run, const JsValue *key, const JsValue *object, int *isIn);

#endif /* JS_NATIVE_H */
