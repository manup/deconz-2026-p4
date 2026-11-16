/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The DDF interpreter over any source: the input itself, or, for half of the inputs,
   one of a few real DDF scripts damaged at the places and with the octets the input
   gives, so that replay reaches past the lexer into the parser and the run.

   Held: a compile or a run ends, within the limits, in DC_OK, DC_ERR_INVALID or
   DC_ERR_NO_SPACE, a failure always naming its kind; a refused compile leaves the arena
   as it was; and a program runs the same twice: the same status, the same result. */

#include <string.h>
#include "fuzz.h"
#include "js_run.h"

#define FUZZ_JS_MAX 1024
#define FUZZ_JS_ARENA (128 * 1024)

static const char *const s_templates[] = {
    "if (Attr.val != 65535) { Item.val = Math.round(Attr.val / 10) }",
    "var v = 13; var r = 0; while (v) { r += v & 1; v >>>= 1; } r",
    "switch (Item.val) { case 1: 'one'; break; case 2: 'two'; break; default: 'other'; }",
    "var s = ''; for (var i = 0; i < 4; i++) { s += Number(ZclFrame.at(i)).toString(16); } Item.val = s",
    "Item.val = ({ 0: 'off', 1: 'low', 2: 'medium' }[Attr.val])",
    "var t = R.item('state/on').val; Item.val = JSON.stringify([[t, 1], 'a'.padStart(4, '0')])",
    "Item.val = ('0000' + Attr.val.toString(16)).slice(-4).toUpperCase().split('').join('.')"
};

static Arena s_arena;
ARENA_STORAGE(s_storage, FUZZ_JS_ARENA);

static DcStatus fuzzItemGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    (void)context;
    (void)arena;
    (void)name;
    *out = Js_Number(2);
    return DC_OK;
}

static DcStatus fuzzItemSet(void *context, const char *name, const JsValue *value)
{
    (void)context;
    (void)name;

    if (value->type != JS_BOOL && value->type != JS_NUMBER && value->type != JS_STRING)
        return DC_ERR_INVALID;

    return DC_OK;
}

static DcStatus fuzzAttrGet(void *context, Arena *arena, const char *member, JsValue *out)
{
    (void)context;
    (void)arena;
    (void)member;
    *out = Js_Number(1200);
    return DC_OK;
}

static DcStatus fuzzFrameAt(void *context, uint32_t index, uint8_t *out)
{
    (void)context;

    if (index >= 8)
        return DC_ERR_INVALID;

    *out = (uint8_t)(index * 37);
    return DC_OK;
}

static uint32_t fuzzSource(const uint8_t *data, size_t size, char *text)
{
    const char *base;
    FuzzInput in;
    uint32_t length;
    uint32_t edits;
    uint32_t i;
    uint8_t pick;

    Fuzz_Begin(&in, data, size);
    pick = Fuzz_Byte(&in);

    if ((pick & 1) == 0)
    {
        length = (uint32_t)size;

        if (length > FUZZ_JS_MAX)
            length = FUZZ_JS_MAX;

        memcpy(text, data, length);
        return length;
    }

    base = s_templates[(pick >> 1) % (sizeof(s_templates) / sizeof(s_templates[0]))];
    length = (uint32_t)strlen(base);
    memcpy(text, base, length);
    edits = Fuzz_Byte(&in) % 4;

    for (i = 0; i < edits; i++)
        text[(Fuzz_Byte(&in) | (Fuzz_Byte(&in) << 8)) % length] = (char)Fuzz_Byte(&in);

    return length;
}

static int fuzzIsStatus(DcStatus status)
{
    return status == DC_OK || status == DC_ERR_INVALID || status == DC_ERR_NO_SPACE;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char source[FUZZ_JS_MAX];
    char firstText[FUZZ_JS_MAX];
    uint32_t firstLength = 0;
    int isTextKept = 0;
    const JsProgram *program = 0;
    JsValue first;
    JsValue second;
    JsError error;
    JsHost host;
    ArenaMark mark;
    uint32_t length = fuzzSource(data, size, source);
    DcStatus status;
    DcStatus again;

    Arena_Init(&s_arena, s_storage, FUZZ_JS_ARENA);
    memset(&host, 0, sizeof(host));
    host.hasItem = 1;
    host.hasAttr = 1;
    host.hasFrame = 1;
    host.itemGet = fuzzItemGet;
    host.itemSet = fuzzItemSet;
    host.attrGet = fuzzAttrGet;
    host.frameAt = fuzzFrameAt;

    mark = Arena_Mark(&s_arena);
    status = Js_Compile(source, length, &s_arena, &program, &error);
    FUZZ_REQUIRE(fuzzIsStatus(status));

    if (status != DC_OK)
    {
        FUZZ_REQUIRE(error.kind != JS_ERROR_NONE && Arena_Mark(&s_arena) == mark);
        return 0;
    }

    mark = Arena_Mark(&s_arena);
    status = Js_Run(program, &host, &s_arena, &first, &error);
    FUZZ_REQUIRE(fuzzIsStatus(status));
    FUZZ_REQUIRE(status == DC_OK || error.kind != JS_ERROR_NONE);
    FUZZ_REQUIRE(s_arena.used <= s_arena.size);

    /* the second run reuses the first's memory: its text is kept apart to be compared */
    if (status == DC_OK && first.type == JS_STRING && first.length <= sizeof(firstText))
    {
        memcpy(firstText, first.text, first.length);
        firstLength = first.length;
        isTextKept = 1;
    }

    Arena_Rewind(&s_arena, mark);
    again = Js_Run(program, &host, &s_arena, &second, &error);
    FUZZ_REQUIRE(again == status);

    if (status == DC_OK)
    {
        FUZZ_REQUIRE(first.type == second.type);
        FUZZ_REQUIRE(first.type != JS_NUMBER || first.number == second.number ||
                     (first.number != first.number && second.number != second.number));
        FUZZ_REQUIRE(!isTextKept ||
                     (firstLength == second.length && memcmp(firstText, second.text, firstLength) == 0));
    }

    return 0;
}
