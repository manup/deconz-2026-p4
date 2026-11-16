/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JS_PARSE_H
#define JS_PARSE_H

/* A DDF script read into a tree (docs/plan.md D26): the ES5 program the DDFs write,
   without functions (docs/internals/ddf-js-survey.md §2), with automatic semicolon
   insertion as 7.9 has it. `var`, `let` and `const` all declare as `var` does, which
   is what legacy's rewrite of `let` amounts to. Anything else, a function or a
   keyword the DDFs never use among it, is a syntax error, at its position.

   The tree and its strings are in the caller's arena, made once, when the DDF is
   compiled, and run as often as wanted (js_run.h). Nesting is limited, so no input can
   exhaust the stack. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "js_value.h"

/* Nesting a compile takes and a run evaluates: the corpus needs 12; 64 fits the core
   queue's 512 KiB of stack in the address build too (unit.js runs the deepest there). */
#define JS_DEPTH_MAX 64

typedef enum JsNodeKind
{
    JS_NODE_PROGRAM = 0,            /* first: the statements */
    JS_NODE_VAR,                    /* first: its declarations */
    JS_NODE_DECLARATION,            /* text: the name; a: the initialiser, or 0 */
    JS_NODE_EXPRESSION,             /* a */
    JS_NODE_IF,                     /* a: the test, b: then, c: else or 0 */
    JS_NODE_FOR,                    /* a: init or 0, b: test or 0, c: update or 0, d: body */
    JS_NODE_WHILE,                  /* a: test, d: body */
    JS_NODE_BLOCK,                  /* first */
    JS_NODE_SWITCH,                 /* a: the discriminant, first: its cases */
    JS_NODE_CASE,                   /* a: the test, 0 for default; first: its statements */
    JS_NODE_BREAK,
    JS_NODE_THROW,                  /* a */
    JS_NODE_EMPTY,
    JS_NODE_NUMBER,                 /* number */
    JS_NODE_STRING,                 /* text, unescaped */
    JS_NODE_NAME,                   /* text */
    JS_NODE_LITERAL,                /* op: a JsKeyword, true, false or null */
    JS_NODE_ARRAY,                  /* first: the elements */
    JS_NODE_OBJECT,                 /* first: its properties */
    JS_NODE_PROPERTY,               /* text: the key, a: the value */
    JS_NODE_MEMBER,                 /* a: the object, text: the name */
    JS_NODE_INDEX,                  /* a: the object, b: the index */
    JS_NODE_CALL,                   /* a: the callee, first: the arguments */
    JS_NODE_NEW,                    /* a: the constructor, first: the arguments */
    JS_NODE_UNARY,                  /* op: a JsPunct, a */
    JS_NODE_UPDATE,                 /* op: ++ or --, isPrefix, a: the target */
    JS_NODE_BINARY,                 /* op, a, b */
    JS_NODE_LOGICAL,                /* op: && or ||, a, b */
    JS_NODE_CONDITIONAL,            /* a ? b : c */
    JS_NODE_ASSIGN                  /* op: = or a compound one, a: the target, b: the value */
} JsNodeKind;

typedef struct JsNode
{
    uint8_t kind;                   /* JsNodeKind */
    uint8_t op;
    uint8_t isPrefix;
    uint32_t position;
    double number;
    const char *text;               /* terminated */
    uint32_t length;
    const struct JsNode *a;
    const struct JsNode *b;
    const struct JsNode *c;
    const struct JsNode *d;
    const struct JsNode *first;     /* a list, its nodes linked by next */
    const struct JsNode *next;
} JsNode;

typedef struct JsProgram
{
    const JsNode *body;
    const char *source;             /* the program's own copy, for nothing but the log and a guard */
    uint32_t sourceLength;
} JsProgram;

/* DC_ERR_INVALID with error set for a syntax error or nesting too deep; DC_ERR_NO_SPACE
   when the arena runs out. The arena is as it was on any failure. */
DcStatus Js_Compile(const char *source, uint32_t length, Arena *arena, const JsProgram **out, JsError *error);

#endif /* JS_PARSE_H */
