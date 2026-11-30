/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_compile.h"
#include "dc_mem.h"
#include "json_parse.h"
#include "dc_str.h"
#include "u_sstream_ex.h"

#define DDF_ROOT 0
#define DDF_HEX_DIGITS_MAX 16           /* what a uint64_t holds; leading zeros do not count */

/* One compile: the document, the arena it fills and what it met. */
typedef struct DdfCompiler
{
    JsonParse json;
    Arena *arena;
    DdfCompileReport *report;
    const DdfIndex *constants;
    const DdfGeneric *generic;
    DcAtoms *atoms;                 /* the generic items' */
    const DdfScriptReader *scripts;
    const char *path;               /* the file compiled, which scripts are relative to */
} DdfCompiler;

/* documentation, or what the index has read already */
static const char *const s_ignoredKeys[] = {
    "schema", "$schema", "uuid", "manufacturername", "modelid", "vendor", "product", "status",
    "comment", "description", "deprecated", "ddfvalidate", "path", "version", "version_deconz", "doc:path",
    "doc:hdr", "md:changelogs", "md:info", "md:warning", "md:known_issues", "id", "cppsrc"
};

/* known, not used yet */
static const char *const s_skippedKeys[] = { "values", "meta", "buttons", "example", "virtual" };

static int ddfRefuse(DdfCompiler *c, const char *why)
{
    if (!c->report->refusal)
        c->report->refusal = why;

    return 0;
}

static uint32_t ddfLength(const char *text)
{
    return Dc_strnlen(text, 0xffffffffu);
}

/* The name token's text is key. */
static int ddfKeyIs(const DdfCompiler *c, cj_size name, const char *key)
{
    const cj_token *token = &c->json.ctx.tokens[name];
    uint32_t length = ddfLength(key);

    return token->len == length && Dc_memcmp(c->json.ctx.buf + token->pos, key, length) == 0;
}

static int ddfKeyIn(const DdfCompiler *c, cj_size name, const char *const *keys, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (ddfKeyIs(c, name, keys[i]))
            return 1;
    }

    return 0;
}

/* A key none of the readers took: ignored, skipped and counted, or unknown and counted. */
static void ddfOtherKey(DdfCompiler *c, cj_size name)
{
    if (ddfKeyIn(c, name, s_ignoredKeys, sizeof(s_ignoredKeys) / sizeof(s_ignoredKeys[0])))
        return;

    if (ddfKeyIn(c, name, s_skippedKeys, sizeof(s_skippedKeys) / sizeof(s_skippedKeys[0])))
        c->report->skipped++;
    else
        c->report->unknownKeys++;
}

/* The next member of object at or after *at: its name token, the value two tokens on; 0 at the end. */
static int ddfNextMember(const DdfCompiler *c, cj_token_ref object, cj_size *at, cj_size *name)
{
    cj_size i;

    for (i = *at; i + 2 < c->json.ctx.tokens_pos; i++)
    {
        if (c->json.ctx.tokens[i].parent == object && c->json.ctx.tokens[i + 1].type == CJ_TOKEN_NAME_SEP)
        {
            *name = i;
            *at = i + 3;
            return 1;
        }
    }

    return 0;
}

/* A string into the arena; 0 when it is none or does not fit. */
static const char *ddfString(DdfCompiler *c, cj_token_ref ref)
{
    char *out;
    uint32_t cap;

    if (!JsonParse_IsString(&c->json, ref))
        return 0;

    /* unescaping only shortens a string */
    cap = (uint32_t)c->json.ctx.tokens[ref].len + 1;
    out = (char *)Arena_Alloc(c->arena, cap, 1);

    if (!out || !JsonParse_String(&c->json, ref, out, cap))
        return 0;

    return out;
}

/* "0x" and hex digits, at most a uint64_t's worth that are not leading zeros. */
static int ddfHexText(const char *text, uint64_t *out)
{
    DcStr hex = DcStr_Bounded(text, DDF_HEX_DIGITS_MAX * 2 + 4);
    unsigned long long value;
    const char *end;
    int err;

    if (hex.length < 3 || text[0] != '0' || (text[1] != 'x' && text[1] != 'X'))
        return 0;

    value = U_strtou64(text + 2, hex.length - 2, 16, &end, &err);

    if (err != 0 || end != text + hex.length)
        return 0;

    *out = value;
    return 1;
}

int DdfCompile_Number(JsonParse *json, cj_token_ref ref, uint64_t max, uint64_t *out)
{
    char text[DDF_HEX_DIGITS_MAX * 2 + 4];
    long number;

    if (JsonParse_IsString(json, ref))
    {
        if (!JsonParse_String(json, ref, text, sizeof(text)) || !ddfHexText(text, out))
            return 0;
    }
    else if (ref < json->ctx.tokens_pos && json->ctx.tokens[ref].type == CJ_TOKEN_PRIMITIVE &&
             cj_ref_to_long(&json->ctx, &number, ref) == 1 && number >= 0)
    {
        *out = (uint64_t)number;
    }
    else
    {
        return 0;
    }

    return *out <= max;
}

static int ddfU8(DdfCompiler *c, cj_token_ref ref, uint8_t *out)
{
    uint64_t value;

    if (!DdfCompile_Number(&c->json, ref, 0xff, &value))
        return ddfRefuse(c, "a number out of an octet's range");

    *out = (uint8_t)value;
    return 1;
}

static int ddfU16(DdfCompiler *c, cj_token_ref ref, uint16_t *out)
{
    uint64_t value;

    if (!DdfCompile_Number(&c->json, ref, 0xffff, &value))
        return ddfRefuse(c, "a number out of 16 bits' range");

    *out = (uint16_t)value;
    return 1;
}

/* A 32-bit number written as a hex string, without refusing the DDF when it is not one. */
static int ddfU32Text(DdfCompiler *c, cj_token_ref ref, uint32_t *out)
{
    uint64_t value;

    if (!DdfCompile_Number(&c->json, ref, 0xffffffffu, &value))
        return 0;

    *out = (uint32_t)value;
    return 1;
}

static int ddfU32(DdfCompiler *c, cj_token_ref ref, uint32_t *out)
{
    uint64_t value;

    if (!DdfCompile_Number(&c->json, ref, 0xffffffffu, &value))
        return ddfRefuse(c, "a number out of 32 bits' range");

    *out = (uint32_t)value;
    return 1;
}

/* A signed JSON integer. */
static int ddfSigned(DdfCompiler *c, cj_token_ref ref, int64_t *out)
{
    long number;

    if (ref >= c->json.ctx.tokens_pos || c->json.ctx.tokens[ref].type != CJ_TOKEN_PRIMITIVE ||
        cj_ref_to_long(&c->json.ctx, &number, ref) != 1)
        return ddfRefuse(c, "no integer where one is due");

    *out = (int64_t)number;
    return 1;
}

static int ddfFlag(DdfCompiler *c, cj_token_ref ref, uint8_t *out)
{
    const cj_token *token;

    if (ref >= c->json.ctx.tokens_pos || c->json.ctx.tokens[ref].type != CJ_TOKEN_PRIMITIVE)
        return ddfRefuse(c, "no true or false where one is due");

    token = &c->json.ctx.tokens[ref];

    if (token->len == 4 && c->json.ctx.buf[token->pos] == 't')
        *out = 1;
    else if (token->len == 5 && c->json.ctx.buf[token->pos] == 'f')
        *out = 0;
    else
        return ddfRefuse(c, "no true or false where one is due");

    return 1;
}

/* A default or static value: a string, a bool, an integer or null. */
static int ddfValue(DdfCompiler *c, cj_token_ref ref, DdfValue *value)
{
    const cj_token *token;
    long number;

    Dc_memset(value, 0, sizeof(*value));

    if (JsonParse_IsString(&c->json, ref))
    {
        value->kind = DDF_VALUE_STRING;
        value->text = ddfString(c, ref);
        return value->text != 0 || ddfRefuse(c, "no room for a value");
    }

    if (ref >= c->json.ctx.tokens_pos || c->json.ctx.tokens[ref].type != CJ_TOKEN_PRIMITIVE)
        return ddfRefuse(c, "a value that is no string, number or bool");

    token = &c->json.ctx.tokens[ref];

    if (c->json.ctx.buf[token->pos] == 'n')
        return 1;

    if (c->json.ctx.buf[token->pos] == 't' || c->json.ctx.buf[token->pos] == 'f')
    {
        value->kind = DDF_VALUE_BOOL;
        value->number = c->json.ctx.buf[token->pos] == 't';
        return 1;
    }

    if (cj_ref_to_long(&c->json.ctx, &number, ref) != 1)
        return ddfRefuse(c, "a number that is no integer");

    value->kind = DDF_VALUE_NUMBER;
    value->number = (int64_t)number;
    return 1;
}

/* the native functions, by their names; any other is a function file's */
static const char *const s_fnNames[] = { "", "none", "zcl:attr", "zcl:cmd", "ias:zonestatus", "numtostr", "time" };

static int ddfFnOf(DdfCompiler *c, cj_token_ref ref, DdfFunction *f)
{
    char text[DC_ATOM_LENGTH_MAX + 1];
    uint32_t i;

    if (!JsonParse_String(&c->json, ref, text, sizeof(text)))
        return ddfRefuse(c, "a function named by no string");

    /* legacy's deprecated name of zcl:attr, which it still takes */
    if (Dc_streq(text, "zcl"))
    {
        f->fn = DDF_FN_ZCL_ATTR;
        return 1;
    }

    for (i = DDF_FN_NONE; i < sizeof(s_fnNames) / sizeof(s_fnNames[0]); i++)
    {
        if (Dc_streq(text, s_fnNames[i]))
        {
            f->fn = (uint8_t)i;
            return 1;
        }
    }

    f->fn = DDF_FN_SCRIPTED;

    if (DcAtoms_Add(c->atoms, DcStr_Bounded(text, DC_ATOM_LENGTH_MAX), &f->name) != DC_OK)
        return ddfRefuse(c, "no room for a function's name");

    return 1;
}

static int ddfAt(DdfCompiler *c, cj_token_ref ref, DdfFunction *f)
{
    uint32_t count;
    uint32_t i;

    if (!JsonParse_IsArray(&c->json, ref))
    {
        f->atCount = 1;
        return ddfU16(c, ref, &f->at[0]);
    }

    count = JsonParse_Count(&c->json, ref);

    if (count > DDF_AT_MAX)
        return ddfRefuse(c, "more attributes than a function holds");

    for (i = 0; i < count; i++)
    {
        if (!ddfU16(c, JsonParse_Element(&c->json, ref, i), &f->at[i]))
            return 0;
    }

    f->atCount = (uint8_t)count;
    return 1;
}

/* numtostr's "to": number and string, by turns. */
static int ddfNumToStr(DdfCompiler *c, cj_token_ref ref, DdfFunction *f)
{
    uint32_t count = JsonParse_Count(&c->json, ref);
    DdfNumToStr *to;
    uint32_t i;

    if (count == 0 || count % 2 != 0 || count / 2 > DDF_NUMTOSTR_MAX)
        return ddfRefuse(c, "numtostr's \"to\" is no list of number and text pairs");

    to = (DdfNumToStr *)Arena_Alloc(c->arena, (count / 2) * (uint32_t)sizeof(DdfNumToStr), ARENA_ALIGN_MAX);

    if (!to)
        return ddfRefuse(c, "no room for numtostr's table");

    for (i = 0; i < count / 2; i++)
    {
        if (!ddfSigned(c, JsonParse_Element(&c->json, ref, 2 * i), &to[i].number))
            return 0;

        to[i].text = ddfString(c, JsonParse_Element(&c->json, ref, 2 * i + 1));

        if (!to[i].text)
            return ddfRefuse(c, "numtostr's \"to\" is no list of number and text pairs");
    }

    f->to = to;
    f->toCount = (uint8_t)(count / 2);
    return 1;
}

/* A text member: copied, or the DDF refused. */
/* A name as an atom; an empty one is none. */
static int ddfAtomMember(DdfCompiler *c, cj_token_ref ref, DcAtom *out)
{
    char text[DC_ATOM_LENGTH_MAX + 1];

    if (!JsonParse_IsString(&c->json, ref) || !JsonParse_String(&c->json, ref, text, sizeof(text)))
        return ddfRefuse(c, "no string where a name is due, or one longer than an atom");

    if (DcAtoms_Add(c->atoms, DcStr_Bounded(text, sizeof(text)), out) != DC_OK)
        return ddfRefuse(c, "no room for a name");

    return 1;
}

static int ddfTextMember(DdfCompiler *c, cj_token_ref ref, const char **out)
{
    *out = ddfString(c, ref);
    return *out != 0 || ddfRefuse(c, "no string where one is due, or no room for it");
}

/* A scripted function's members but its fn, as Param gives them: its eval and script among them, which a
   legacy function may ask for by name, one taking no item without an eval. */
static int ddfFields(DdfCompiler *c, cj_token_ref ref, DdfFunction *f)
{
    DdfField fields[DDF_FIELD_MAX];
    DdfField *copy;
    cj_size at = ref + 1;
    cj_size name;
    cj_token_ref value;
    uint64_t number;
    uint32_t count = 0;
    long whole;
    int flag;

    while (ddfNextMember(c, ref, &at, &name))
    {
        value = name + 2;

        if (ddfKeyIs(c, name, "fn") || JsonParse_IsArray(&c->json, value) || JsonParse_IsObject(&c->json, value))
            continue;

        if (count == DDF_FIELD_MAX)
            return ddfRefuse(c, "a function with more fields than kept");

        Dc_memset(&fields[count], 0, sizeof(fields[count]));

        if (!ddfAtomMember(c, name, &fields[count].name))
            return 0;

        if (DdfCompile_Number(&c->json, value, UINT64_MAX, &number))
        {
            fields[count].number = (double)number;
        }
        else if (JsonParse_Bool(&c->json, value, &flag))
        {
            fields[count].isBool = 1;
            fields[count].number = flag != 0;
        }
        else if (JsonParse_Long(&c->json, value, &whole))
        {
            fields[count].number = (double)whole;
        }
        else if (JsonParse_IsString(&c->json, value))
        {
            fields[count].isText = 1;

            if (!ddfTextMember(c, value, &fields[count].text))
                return 0;
        }
        else
        {
            continue;
        }

        count++;
    }

    if (count == 0)
        return 1;

    copy = (DdfField *)Arena_Alloc(c->arena, count * (uint32_t)sizeof(DdfField), sizeof(double));

    if (!copy)
        return ddfRefuse(c, "no room for a function's fields");

    Dc_memcpy(copy, fields, count * sizeof(DdfField));
    f->fields = copy;
    f->fieldCount = (uint8_t)count;
    return 1;
}

static int ddfFunctionMember(DdfCompiler *c, cj_size name, cj_token_ref value, DdfFunction *f)
{
    int flag;

    if (ddfKeyIs(c, name, "fn"))
        return ddfFnOf(c, value, f);

    if (ddfKeyIs(c, name, "ep"))
    {
        f->hasEp = 1;
        return ddfU8(c, value, &f->ep);
    }

    if (ddfKeyIs(c, name, "cl"))
    {
        f->hasCluster = 1;
        return ddfU16(c, value, &f->cluster);
    }

    if (ddfKeyIs(c, name, "at"))
        return ddfAt(c, value, f);

    if (ddfKeyIs(c, name, "mf"))
    {
        f->hasMf = 1;
        return ddfU16(c, value, &f->mf);
    }

    if (ddfKeyIs(c, name, "cmd"))
    {
        f->hasCmd = 1;
        f->cmd = DDF_CMD_ANY;

        if (JsonParse_IsString(&c->json, value) && c->json.ctx.tokens[value].len == 3 &&
            c->json.ctx.buf[c->json.ctx.tokens[value].pos] == 'a')
            return 1;

        return ddfU16(c, value, &f->cmd);
    }

    if (ddfKeyIs(c, name, "fc"))
    {
        f->hasFc = 1;
        return ddfU8(c, value, &f->fc);
    }

    if (ddfKeyIs(c, name, "dt"))
    {
        f->hasDt = 1;
        return ddfU8(c, value, &f->dt);
    }

    if (ddfKeyIs(c, name, "noseq"))
    {
        if (!JsonParse_Bool(&c->json, value, &flag))
            return 0;

        f->isNoSeq = (uint8_t)(flag != 0);
        return 1;
    }

    if (ddfKeyIs(c, name, "state.timeout"))
        return ddfU32(c, value, &f->stateTimeout);

    if (ddfKeyIs(c, name, "change.timeout"))
        return ddfU32(c, value, &f->changeTimeout);

    if (ddfKeyIs(c, name, "eval"))
        return ddfTextMember(c, value, &f->eval);

    if (ddfKeyIs(c, name, "script"))
        return ddfTextMember(c, value, &f->script);

    if (ddfKeyIs(c, name, "mask"))
        return ddfTextMember(c, value, &f->mask);

    if (ddfKeyIs(c, name, "srcitem"))
        return ddfTextMember(c, value, &f->srcItem);

    if (ddfKeyIs(c, name, "op"))
        return ddfTextMember(c, value, &f->op);

    if (ddfKeyIs(c, name, "to"))
        return ddfNumToStr(c, value, f);

    if (f->fn != DDF_FN_SCRIPTED)
        ddfOtherKey(c, name);

    return 1;
}

/* JavaScript compiled into the arena: 0 when it does not compile, counted, the first reason kept. */
static int ddfProgram(DdfCompiler *c, const char *source, uint32_t length, const JsProgram **out)
{
    JsError error;
    DcStatus status = Js_Compile(source, length, c->arena, out, &error);

    if (status == DC_ERR_NO_SPACE)
        return ddfRefuse(c, "no room for its JavaScript");

    if (status == DC_OK)
    {
        c->report->scripts++;
        return 1;
    }

    *out = 0;
    c->report->scriptsRefused++;

    if (!c->report->scriptRefusal)
    {
        c->report->scriptRefusal = error.message;
        c->report->scriptPosition = error.position;
    }

    return 1;
}

/* A function's eval, or its script's content read and kept in the arena, compiled. */
static int ddfFunctionProgram(DdfCompiler *c, DdfFunction *f)
{
    const char *text = 0;
    uint32_t length = 0;
    char *copy;

    if (f->eval)
        return ddfProgram(c, f->eval, ddfLength(f->eval), &f->program);

    if (!f->script || !c->scripts || !c->scripts->read)
        return 1;

    if (c->scripts->read(c->scripts->context, c->path, f->script, &text, &length) != DC_OK)
    {
        c->report->scriptsRefused++;

        if (!c->report->scriptRefusal)
            c->report->scriptRefusal = "a script file that cannot be read";

        return 1;
    }

    copy = (char *)Arena_Alloc(c->arena, length + 1, 1);

    if (!copy)
        return ddfRefuse(c, "no room for its JavaScript");

    Dc_memcpy(copy, text, length);
    copy[length] = '\0';
    return ddfProgram(c, copy, length, &f->program);
}

/* A function's kind before its members, wherever fn stands: a scripted function's other members are its
   fields, none unknown. zcl:attr when it names none. */
static int ddfFunctionKind(DdfCompiler *c, cj_token_ref ref, DdfFunction *f)
{
    cj_token_ref kind = JsonParse_Member(&c->json, ref, "fn");

    f->fn = DDF_FN_ZCL_ATTR;
    return kind == JSON_PARSE_NONE || ddfFnOf(c, kind, f);
}

/* Its fields, when it is scripted, and its program, once its members are read. */
static int ddfFunctionEnd(DdfCompiler *c, cj_token_ref ref, DdfFunction *f)
{
    if (f->eval && f->script)
        return ddfRefuse(c, "a function with both an eval and a script");

    if (f->fn == DDF_FN_SCRIPTED && !ddfFields(c, ref, f))
        return 0;

    /* a name no file has: its item is not parsed, read or written, and the count says so */
    if (f->fn == DDF_FN_SCRIPTED && c->generic && !DdfGeneric_Function(c->generic, f->name))
        c->report->functionsUnknown++;

    return ddfFunctionProgram(c, f);
}

static int ddfFunction(DdfCompiler *c, cj_token_ref ref, DdfFunction *f)
{
    cj_size at = ref + 1;
    cj_size name;

    Dc_memset(f, 0, sizeof(*f));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a function that is no object");

    if (!ddfFunctionKind(c, ref, f))
        return 0;

    while (ddfNextMember(c, ref, &at, &name))
    {
        if (!ddfFunctionMember(c, name, name + 2, f))
            return 0;
    }

    return ddfFunctionEnd(c, ref, f);
}

static int ddfAccess(DdfCompiler *c, cj_token_ref ref, char *access)
{
    char text[4];

    if (!JsonParse_String(&c->json, ref, text, sizeof(text)))
        return ddfRefuse(c, "an access that is no R, W or RW");

    if (Dc_streq(text, "R"))
        *access = 'R';
    else if (Dc_streq(text, "W"))
        *access = 'W';
    else if (Dc_streq(text, "RW"))
        *access = 'B';
    else
        return ddfRefuse(c, "an access that is no R, W or RW");

    return 1;
}

static int ddfRange(DdfCompiler *c, cj_token_ref ref, DdfItem *item)
{
    if (JsonParse_Count(&c->json, ref) != 2)
        return ddfRefuse(c, "a range that is no pair");

    item->hasRange = 1;
    return ddfSigned(c, JsonParse_Element(&c->json, ref, 0), &item->rangeMin) &&
           ddfSigned(c, JsonParse_Element(&c->json, ref, 1), &item->rangeMax);
}

/* "keep.except": the values an item is not kept at, integers */
static int ddfKeepExcept(DdfCompiler *c, cj_token_ref ref, DdfItem *item)
{
    uint32_t count = 0;
    uint32_t i;

    if (JsonParse_IsArray(&c->json, ref))
        count = JsonParse_Count(&c->json, ref);

    if (!JsonParse_IsArray(&c->json, ref) || count > DDF_KEEP_EXCEPT_MAX)
        return ddfRefuse(c, "a keep.except that is no array of a few integers");

    for (i = 0; i < count; i++)
    {
        if (!ddfSigned(c, JsonParse_Element(&c->json, ref, i), &item->keepExcept[i]))
            return 0;
    }

    item->keepExceptCount = (uint8_t)count;
    return 1;
}

static int ddfItemMember(DdfCompiler *c, cj_size name, cj_token_ref value, DdfItem *item)
{
    int64_t interval;
    uint8_t isKept = 1;

    if (ddfKeyIs(c, name, "name") || (c->generic == 0 && ddfKeyIs(c, name, "id")))
        return ddfAtomMember(c, value, &item->name);

    if (ddfKeyIs(c, name, "datatype"))
        return ddfAtomMember(c, value, &item->datatype);

    if (ddfKeyIs(c, name, "format"))
        return ddfAtomMember(c, value, &item->format);

    if (ddfKeyIs(c, name, "zone"))
        return ddfAtomMember(c, value, &item->zone);

    if (ddfKeyIs(c, name, "stamp"))
        return ddfAtomMember(c, value, &item->stamp);

    if (ddfKeyIs(c, name, "keep") && !ddfFlag(c, value, &isKept))
        return 0;

    if (ddfKeyIs(c, name, "keep"))
    {
        item->isNotKept = !isKept;
        return 1;
    }

    if (ddfKeyIs(c, name, "keep.except"))
        return ddfKeepExcept(c, value, item);

    if (ddfKeyIs(c, name, "stamp.interval"))
    {
        if (!ddfSigned(c, value, &interval) || interval < 0 || interval > 0x7fffffff)
            return ddfRefuse(c, "a stamp interval out of range");

        item->stampInterval = (int32_t)interval;
        return 1;
    }

    if (ddfKeyIs(c, name, "access"))
        return ddfAccess(c, value, &item->access);

    if (ddfKeyIs(c, name, "public"))
    {
        item->hasPublic = 1;
        return ddfFlag(c, value, &item->isPublic);
    }

    if (ddfKeyIs(c, name, "implicit"))
        return ddfFlag(c, value, &item->isImplicit);

    if (ddfKeyIs(c, name, "managed"))
        return ddfFlag(c, value, &item->isManaged);

    if (ddfKeyIs(c, name, "awake"))
        return ddfFlag(c, value, &item->isAwake);

    if (ddfKeyIs(c, name, "default") && !item->isStatic)
        return ddfValue(c, value, &item->defaultValue);

    if (ddfKeyIs(c, name, "default"))
        return 1;

    if (ddfKeyIs(c, name, "static"))
    {
        item->isStatic = 1;
        return ddfValue(c, value, &item->defaultValue);
    }

    if (ddfKeyIs(c, name, "range"))
        return ddfRange(c, value, item);

    if (ddfKeyIs(c, name, "refresh.interval"))
    {
        if (!ddfSigned(c, value, &interval) || interval < 0 || interval > 0x7fffffff)
            return ddfRefuse(c, "a refresh interval out of range");

        item->refreshInterval = (int32_t)interval;
        return 1;
    }

    if (ddfKeyIs(c, name, "parse"))
        return ddfFunction(c, value, &item->parse);

    if (ddfKeyIs(c, name, "read"))
        return ddfFunction(c, value, &item->read);

    if (ddfKeyIs(c, name, "write"))
        return ddfFunction(c, value, &item->write);

    ddfOtherKey(c, name);
    return 1;
}

/* What a DDF item does not state, from the generic item of its name (DDF_MergeGenericItems);
   which functions it took, by bits: parse 1, read 2, write 4. */
static uint32_t ddfMerge(DdfItem *item, const DdfItem *generic)
{
    uint32_t taken = 0;

    item->isImplicit = generic->isImplicit;
    item->isManaged = generic->isManaged;
    item->datatype = generic->datatype;
    item->format = generic->format;
    item->zone = generic->zone;
    item->stamp = generic->stamp;
    item->stampInterval = generic->stampInterval;
    item->isNotKept = generic->isNotKept;
    item->keepExceptCount = generic->keepExceptCount;
    Dc_memcpy(item->keepExcept, generic->keepExcept, sizeof(item->keepExcept));

    if (!item->isStatic)
    {
        if (item->read.fn == DDF_FN_ABSENT)
        {
            item->read = generic->read;
            taken |= 2;
        }

        if (item->write.fn == DDF_FN_ABSENT)
        {
            item->write = generic->write;
            taken |= 4;
        }

        if (item->parse.fn == DDF_FN_ABSENT)
        {
            item->parse = generic->parse;
            taken |= 1;
        }

        /* an ias:zonestatus without a mask takes its generic item's: the zone status bits the
           item stands for, where legacy chooses them by the item's name */
        if (item->parse.fn == DDF_FN_IAS_ZONESTATUS && !item->parse.mask && generic->parse.fn == DDF_FN_IAS_ZONESTATUS)
            item->parse.mask = generic->parse.mask;

        if (item->refreshInterval < 0)
            item->refreshInterval = generic->refreshInterval;
    }

    if (item->access == 0)
        item->access = generic->access;

    if (!item->hasPublic)
    {
        item->hasPublic = generic->hasPublic;
        item->isPublic = generic->isPublic;
    }

    if (item->defaultValue.kind == DDF_VALUE_NONE && !item->isStatic)
        item->defaultValue = generic->defaultValue;

    return taken;
}

/* A script a function took from a generic item, read relative to the DDF taking it, as
   legacy's DDF_LoadScripts reads it after the merge. */
static int ddfGenericScripts(DdfCompiler *c, DdfItem *item, uint32_t taken)
{
    if ((taken & 1) && item->parse.script && !item->parse.program && !ddfFunctionProgram(c, &item->parse))
        return 0;

    if ((taken & 2) && item->read.script && !item->read.program && !ddfFunctionProgram(c, &item->read))
        return 0;

    if ((taken & 4) && item->write.script && !item->write.program && !ddfFunctionProgram(c, &item->write))
        return 0;

    return 1;
}

static int ddfItem(DdfCompiler *c, cj_token_ref ref, DdfItem *item)
{
    const DdfItem *generic;
    cj_size at = ref + 1;
    cj_size name;

    Dc_memset(item, 0, sizeof(*item));
    item->refreshInterval = -1;
    item->stampInterval = -1;

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "an item that is no object");

    while (ddfNextMember(c, ref, &at, &name))
    {
        if (!ddfItemMember(c, name, name + 2, item))
            return 0;
    }

    if (!item->name)
        return ddfRefuse(c, "an item without a name");

    if (c->generic)
    {
        generic = DdfGeneric_Item(c->generic, item->name);

        if (generic && !ddfGenericScripts(c, item, ddfMerge(item, generic)))
            return 0;
    }

    return 1;
}

static int ddfClusterList(DdfCompiler *c, cj_token_ref ref, uint8_t *count, uint16_t *clusters)
{
    uint32_t n = JsonParse_Count(&c->json, ref);
    uint32_t i;

    if (n > DDF_FINGERPRINT_CLUSTER_MAX)
        return ddfRefuse(c, "a fingerprint with more clusters than kept");

    for (i = 0; i < n; i++)
    {
        if (!ddfU16(c, JsonParse_Element(&c->json, ref, i), &clusters[i]))
            return 0;
    }

    *count = (uint8_t)n;
    return 1;
}

static int ddfFingerprint(DdfCompiler *c, cj_token_ref ref, DdfFingerprint *fp)
{
    cj_size at = ref + 1;
    cj_size name;
    int isOk = 1;

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a fingerprint that is no object");

    fp->isGiven = 1;

    while (isOk && ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "endpoint"))
            isOk = ddfU8(c, name + 2, &fp->endpoint);
        else if (ddfKeyIs(c, name, "profile"))
            isOk = ddfU16(c, name + 2, &fp->profileId);
        else if (ddfKeyIs(c, name, "device"))
            isOk = ddfU16(c, name + 2, &fp->deviceId);
        else if (ddfKeyIs(c, name, "in"))
            isOk = ddfClusterList(c, name + 2, &fp->inCount, fp->in);
        else if (ddfKeyIs(c, name, "out"))
            isOk = ddfClusterList(c, name + 2, &fp->outCount, fp->out);
        else
            ddfOtherKey(c, name);
    }

    return isOk;
}

/* The uniqueid template: "$address.ext", the endpoint, and a cluster when there are three. */
static int ddfUniqueId(DdfCompiler *c, cj_token_ref ref, DdfSubDevice *sub)
{
    uint32_t count = JsonParse_Count(&c->json, ref);

    if (count != 2 && count != 3)
        return ddfRefuse(c, "a sub-device uuid of neither two nor three parts");

    if (!ddfU8(c, JsonParse_Element(&c->json, ref, 1), &sub->endpoint))
        return 0;

    if (count == 3)
    {
        sub->hasCluster = 1;
        return ddfU16(c, JsonParse_Element(&c->json, ref, 2), &sub->cluster);
    }

    return 1;
}

static int ddfItems(DdfCompiler *c, cj_token_ref ref, DdfSubDevice *sub)
{
    uint32_t i;

    sub->itemCount = JsonParse_Count(&c->json, ref);

    if (sub->itemCount == 0)
        return ddfRefuse(c, "a sub-device without items");

    sub->items = (DdfItem *)Arena_Alloc(c->arena, sub->itemCount * (uint32_t)sizeof(DdfItem), ARENA_ALIGN_MAX);

    if (!sub->items)
        return ddfRefuse(c, "no room for its items");

    for (i = 0; i < sub->itemCount; i++)
    {
        c->report->item = i;

        if (!ddfItem(c, JsonParse_Element(&c->json, ref, i), &sub->items[i]))
            return 0;
    }

    return 1;
}

/* A command's parameter: its name and datatype, a range and a default when it has them. */
static int ddfParam(DdfCompiler *c, cj_token_ref ref, DdfParam *param)
{
    cj_size at = ref + 1;
    cj_size name;
    int isOk = 1;

    Dc_memset(param, 0, sizeof(*param));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a parameter that is no object");

    while (isOk && ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "name"))
        {
            isOk = ddfAtomMember(c, name + 2, &param->name);
        }
        else if (ddfKeyIs(c, name, "datatype"))
        {
            isOk = ddfAtomMember(c, name + 2, &param->datatype);
        }
        else if (ddfKeyIs(c, name, "default"))
        {
            isOk = ddfValue(c, name + 2, &param->defaultValue);
        }
        else if (ddfKeyIs(c, name, "range"))
        {
            param->hasRange = 1;
            isOk = (JsonParse_Count(&c->json, name + 2) == 2 || ddfRefuse(c, "a range that is no pair")) &&
                   ddfSigned(c, JsonParse_Element(&c->json, name + 2, 0), &param->rangeMin) &&
                   ddfSigned(c, JsonParse_Element(&c->json, name + 2, 1), &param->rangeMax);
        }
        else
        {
            ddfOtherKey(c, name);
        }
    }

    if (isOk && (!param->name || !param->datatype))
        return ddfRefuse(c, "a parameter without its name or datatype");

    return isOk;
}

static int ddfParams(DdfCompiler *c, cj_token_ref ref, DdfCommand *command)
{
    uint32_t count = JsonParse_Count(&c->json, ref);
    uint32_t i;

    if (!JsonParse_IsArray(&c->json, ref) || count > DDF_COMMAND_PARAM_MAX)
        return ddfRefuse(c, "parameters that are no list, or more than a command holds");

    command->hasParams = 1;
    command->paramCount = count;

    for (i = 0; i < count; i++)
    {
        if (!ddfParam(c, JsonParse_Element(&c->json, ref, i), &command->params[i]))
            return 0;
    }

    return 1;
}

/* Its targets: each member an item's name and the expression of its value, compiled. */
static int ddfTargets(DdfCompiler *c, cj_token_ref ref, DdfCommand *command)
{
    cj_size at = ref + 1;
    cj_size name;
    DdfTarget *target;

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "targets that are no object");

    command->hasTargets = 1;

    while (ddfNextMember(c, ref, &at, &name))
    {
        if (command->targetCount == DDF_COMMAND_TARGET_MAX)
            return ddfRefuse(c, "more targets than a command holds");

        target = &command->targets[command->targetCount];

        if (!ddfAtomMember(c, name, &target->item))
            return 0;

        target->expr = ddfString(c, name + 2);

        if (!target->expr)
            return ddfRefuse(c, "a target whose value is no expression");

        if (!ddfProgram(c, target->expr, ddfLength(target->expr), &target->program))
            return 0;

        command->targetCount++;
    }

    return 1;
}

static int ddfRequires(DdfCompiler *c, cj_token_ref ref, DdfCommand *command)
{
    uint32_t count = JsonParse_Count(&c->json, ref);
    uint32_t i;

    if (!JsonParse_IsArray(&c->json, ref) || count > DDF_COMMAND_REQUIRES_MAX)
        return ddfRefuse(c, "requires that is no list, or longer than a command holds");

    command->hasRequires = 1;
    command->requiresCount = count;

    for (i = 0; i < count; i++)
    {
        if (!ddfAtomMember(c, JsonParse_Element(&c->json, ref, i), &command->requires[i]))
            return 0;
    }

    return 1;
}

static int ddfClusters(DdfCompiler *c, cj_token_ref ref, DdfCommand *command)
{
    uint32_t count = JsonParse_Count(&c->json, ref);
    uint32_t i;

    if (!JsonParse_IsArray(&c->json, ref) || count > DDF_COMMAND_CLUSTERS_MAX)
        return ddfRefuse(c, "clusters that is no list, or longer than a command holds");

    command->hasClusters = 1;
    command->clusterCount = count;

    for (i = 0; i < count; i++)
    {
        if (!ddfU16(c, JsonParse_Element(&c->json, ref, i), &command->clusters[i]))
            return 0;
    }

    return 1;
}

/* Its send: a function as an item's write is, and a static payload. */
static int ddfSend(DdfCompiler *c, cj_token_ref ref, DdfCommand *command)
{
    DdfFunction *f = &command->send;
    cj_size at = ref + 1;
    cj_size name;

    Dc_memset(f, 0, sizeof(*f));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a send that is no object");

    command->hasSend = 1;

    if (!ddfFunctionKind(c, ref, f))
        return 0;

    while (ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "payload"))
        {
            if (!ddfTextMember(c, name + 2, &command->payload))
                return 0;
        }
        else if (!ddfFunctionMember(c, name, name + 2, f))
        {
            return 0;
        }
    }

    return ddfFunctionEnd(c, ref, f);
}

static int ddfCommandMember(DdfCompiler *c, cj_size name, cj_token_ref value, DdfCommand *command)
{
    if (ddfKeyIs(c, name, "name") || (c->generic == 0 && ddfKeyIs(c, name, "id")))
        return ddfAtomMember(c, value, &command->name);

    if (ddfKeyIs(c, name, "description"))
        return ddfTextMember(c, value, &command->description);

    if (ddfKeyIs(c, name, "disabled"))
        return ddfFlag(c, value, &command->isDisabled);

    if (ddfKeyIs(c, name, "params"))
        return ddfParams(c, value, command);

    if (ddfKeyIs(c, name, "targets"))
        return ddfTargets(c, value, command);

    if (ddfKeyIs(c, name, "requires"))
        return ddfRequires(c, value, command);

    if (ddfKeyIs(c, name, "clusters"))
        return ddfClusters(c, value, command);

    if (ddfKeyIs(c, name, "send"))
        return ddfSend(c, value, command);

    if (ddfKeyIs(c, name, "state.timeout"))
    {
        command->hasStateTimeout = 1;
        return ddfU32(c, value, &command->stateTimeout);
    }

    if (ddfKeyIs(c, name, "change.timeout"))
    {
        command->hasChangeTimeout = 1;
        return ddfU32(c, value, &command->changeTimeout);
    }

    ddfOtherKey(c, name);
    return 1;
}

/* A command: a generic command file's root, or an entry of a sub-device's commands. */
static int ddfCommand(DdfCompiler *c, cj_token_ref ref, DdfCommand *command)
{
    cj_size at = ref + 1;
    cj_size name;

    Dc_memset(command, 0, sizeof(*command));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a command that is no object");

    while (ddfNextMember(c, ref, &at, &name))
    {
        if (!ddfCommandMember(c, name, name + 2, command))
            return 0;
    }

    if (!command->name)
        return ddfRefuse(c, "a command without a name");

    return 1;
}

static int ddfCommands(DdfCompiler *c, cj_token_ref ref, DdfSubDevice *sub)
{
    uint32_t i;

    if (!JsonParse_IsArray(&c->json, ref))
        return ddfRefuse(c, "commands that are no list");

    sub->commandCount = JsonParse_Count(&c->json, ref);

    if (sub->commandCount == 0)
        return 1;

    if (sub->commandCount > DDF_SUBDEVICE_COMMAND_MAX)
        return ddfRefuse(c, "more commands than a sub-device holds");

    sub->commands = (DdfCommand *)Arena_Alloc(c->arena, sub->commandCount * (uint32_t)sizeof(DdfCommand),
                                              ARENA_ALIGN_MAX);

    if (!sub->commands)
        return ddfRefuse(c, "no room for its commands");

    for (i = 0; i < sub->commandCount; i++)
    {
        if (!ddfCommand(c, JsonParse_Element(&c->json, ref, i), &sub->commands[i]))
            return 0;
    }

    return 1;
}

static int ddfRestApi(DdfCompiler *c, cj_token_ref ref, DdfSubDevice *sub)
{
    char text[16];

    if (!JsonParse_String(&c->json, ref, text, sizeof(text)))
        return ddfRefuse(c, "a restapi that is neither /lights nor /sensors");

    if (Dc_streq(text, "/lights"))
        sub->isLight = 1;
    else if (!Dc_streq(text, "/sensors"))
        return ddfRefuse(c, "a restapi that is neither /lights nor /sensors");

    return 1;
}

static int ddfType(DdfCompiler *c, cj_token_ref ref, DdfSubDevice *sub)
{
    char text[DDF_ID_MAX];

    if (!JsonParse_String(&c->json, ref, text, sizeof(text)))
        return ddfRefuse(c, "a sub-device type that is no string");

    if (DcAtoms_Add(c->atoms, DcStr_Bounded(DdfIndex_Resolve(c->constants, text), DC_ATOM_LENGTH_MAX + 1),
                    &sub->type) != DC_OK)
        return ddfRefuse(c, "no room for a type");

    return 1;
}

/* buttonevents' keys, as deCONZ v2 takes them: each decimal one once; a value of no object
   ignored, as it ignores one, and a key past DDF_BUTTON_EVENT_MAX skipped */
static int ddfButtonEvents(DdfCompiler *c, cj_token_ref ref, DdfSubDevice *sub)
{
    char text[12];
    cj_size at = ref + 1;
    cj_size name;
    uint64_t event;
    uint32_t length;
    uint32_t i;
    int isKnown;

    if (!JsonParse_IsObject(&c->json, ref))
    {
        c->report->skipped++;
        return 1;
    }

    sub->buttonEvents = (uint32_t *)Arena_Alloc(c->arena, DDF_BUTTON_EVENT_MAX * (uint32_t)sizeof(uint32_t),
                                                (uint32_t)sizeof(uint32_t));

    if (!sub->buttonEvents)
        return ddfRefuse(c, "no room for its button events");

    while (ddfNextMember(c, ref, &at, &name))
    {
        event = 0;
        length = 0;

        if (JsonParse_String(&c->json, name, text, sizeof(text)))
            length = Dc_strnlen(text, sizeof(text));

        for (i = 0; i < length && text[i] >= '0' && text[i] <= '9'; i++)
            event = event * 10 + (uint64_t)(text[i] - '0');

        if (length == 0 || i < length || event > 0xffffffffu)
            continue;

        isKnown = 0;

        for (i = 0; i < sub->buttonEventCount; i++)
            isKnown |= sub->buttonEvents[i] == (uint32_t)event;

        if (isKnown)
            continue;

        if (sub->buttonEventCount == DDF_BUTTON_EVENT_MAX)
        {
            c->report->skipped++;
            continue;
        }

        sub->buttonEvents[sub->buttonEventCount] = (uint32_t)event;
        sub->buttonEventCount++;
    }

    return 1;
}

static int ddfSubDevice(DdfCompiler *c, cj_token_ref ref, DdfSubDevice *sub)
{
    cj_size at = ref + 1;
    cj_size name;
    int hasItems = 0;
    int isOk = 1;

    Dc_memset(sub, 0, sizeof(*sub));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a sub-device that is no object");

    while (isOk && ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "type"))
        {
            isOk = ddfType(c, name + 2, sub);
        }
        else if (ddfKeyIs(c, name, "restapi"))
        {
            isOk = ddfRestApi(c, name + 2, sub);
        }
        else if (ddfKeyIs(c, name, "uuid"))
        {
            isOk = ddfUniqueId(c, name + 2, sub);
        }
        else if (ddfKeyIs(c, name, "fingerprint"))
        {
            isOk = ddfFingerprint(c, name + 2, &sub->fingerprint);
        }
        else if (ddfKeyIs(c, name, "items"))
        {
            hasItems = 1;
            isOk = ddfItems(c, name + 2, sub);
        }
        else if (ddfKeyIs(c, name, "commands"))
        {
            isOk = ddfCommands(c, name + 2, sub);
        }
        else if (ddfKeyIs(c, name, "buttonevents"))
        {
            isOk = ddfButtonEvents(c, name + 2, sub);
        }
        else
        {
            ddfOtherKey(c, name);
        }
    }

    if (isOk && (!sub->type || !hasItems))
        return ddfRefuse(c, "a sub-device without its type or items");

    return isOk;
}

/* 1 for a report as legacy takes one: an object with at, dt, min and max, each in range. */
static int ddfReport(DdfCompiler *c, cj_token_ref ref, DdfReport *report)
{
    cj_size at = ref + 1;
    cj_size name;
    uint32_t given = 0;
    int isOk = 1;

    Dc_memset(report, 0, sizeof(*report));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a report that is no object");

    while (isOk && ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "at"))
        {
            given |= 1;
            isOk = ddfU16(c, name + 2, &report->at);
        }
        else if (ddfKeyIs(c, name, "dt"))
        {
            given |= 2;
            isOk = ddfU8(c, name + 2, &report->dt);
        }
        else if (ddfKeyIs(c, name, "mf"))
        {
            report->hasMf = 1;
            isOk = ddfU16(c, name + 2, &report->mf);
        }
        else if (ddfKeyIs(c, name, "min"))
        {
            given |= 4;
            isOk = ddfU16(c, name + 2, &report->min);
        }
        else if (ddfKeyIs(c, name, "max"))
        {
            given |= 8;
            isOk = ddfU16(c, name + 2, &report->max);
        }
        else if (ddfKeyIs(c, name, "change"))
        {
            /* legacy reads it as text to 32 bits (toString().toUInt()): a JSON number is no change to it */
            report->hasChange = 1;
            isOk = (JsonParse_IsString(&c->json, name + 2) && ddfU32Text(c, name + 2, &report->change)) ||
                   ddfRefuse(c, "a reportable change that is no hex string of 32 bits");
        }
        else
        {
            ddfOtherKey(c, name);
        }
    }

    return isOk && given == 15;
}

static int ddfReports(DdfCompiler *c, cj_token_ref ref, DdfBinding *binding)
{
    uint32_t count = JsonParse_Count(&c->json, ref);
    const char *refusal;
    uint32_t i;

    binding->reportCount = 0;

    if (count == 0)
        return 1;

    binding->reports = (DdfReport *)Arena_Alloc(c->arena, count * (uint32_t)sizeof(DdfReport), ARENA_ALIGN_MAX);

    if (!binding->reports)
        return ddfRefuse(c, "no room for its reports");

    for (i = 0; i < count; i++)
    {
        refusal = c->report->refusal;

        if (ddfReport(c, JsonParse_Element(&c->json, ref, i), &binding->reports[binding->reportCount]))
        {
            binding->reportCount++;
            continue;
        }

        /* left out, as legacy leaves it out: the DDF stands */
        c->report->refusal = refusal;
        c->report->droppedReports++;
    }

    return 1;
}

static int ddfBindKind(DdfCompiler *c, cj_token_ref ref, DdfBinding *binding)
{
    char text[16];

    if (!JsonParse_String(&c->json, ref, text, sizeof(text)))
        return ddfRefuse(c, "a binding neither unicast nor groupcast");

    if (Dc_streq(text, "groupcast"))
        binding->isGroupcast = 1;
    else if (!Dc_streq(text, "unicast"))
        return ddfRefuse(c, "a binding neither unicast nor groupcast");

    return 1;
}

static int ddfBinding(DdfCompiler *c, cj_token_ref ref, DdfBinding *binding)
{
    cj_size at = ref + 1;
    cj_size name;
    int isOk = 1;

    Dc_memset(binding, 0, sizeof(*binding));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a binding that is no object");

    while (isOk && ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "bind"))
        {
            isOk = ddfBindKind(c, name + 2, binding);
        }
        else if (ddfKeyIs(c, name, "src.ep"))
        {
            isOk = ddfU8(c, name + 2, &binding->srcEp);
        }
        else if (ddfKeyIs(c, name, "dst.ep"))
        {
            binding->hasDstEp = 1;
            isOk = ddfU8(c, name + 2, &binding->dstEp);
        }
        else if (ddfKeyIs(c, name, "cl"))
        {
            isOk = ddfU16(c, name + 2, &binding->cluster);
        }
        else if (ddfKeyIs(c, name, "config.group"))
        {
            isOk = ddfU8(c, name + 2, &binding->configGroup);
        }
        else if (ddfKeyIs(c, name, "report"))
        {
            isOk = ddfReports(c, name + 2, binding);
        }
        else
        {
            ddfOtherKey(c, name);
        }
    }

    return isOk;
}

static int ddfSubDevices(DdfCompiler *c, cj_token_ref ref, DdfDevice *device)
{
    uint32_t i;

    device->subDeviceCount = JsonParse_Count(&c->json, ref);

    if (device->subDeviceCount == 0)
        return ddfRefuse(c, "a DDF without sub-devices");

    device->subDevices = (DdfSubDevice *)Arena_Alloc(
        c->arena, device->subDeviceCount * (uint32_t)sizeof(DdfSubDevice), ARENA_ALIGN_MAX);

    if (!device->subDevices)
        return ddfRefuse(c, "no room for its sub-devices");

    for (i = 0; i < device->subDeviceCount; i++)
    {
        c->report->subDevice = i;

        if (!ddfSubDevice(c, JsonParse_Element(&c->json, ref, i), &device->subDevices[i]))
            return 0;
    }

    return 1;
}

static int ddfBindings(DdfCompiler *c, cj_token_ref ref, DdfDevice *device)
{
    uint32_t i;

    device->bindingCount = JsonParse_Count(&c->json, ref);

    if (device->bindingCount == 0)
        return 1;

    device->bindings = (DdfBinding *)Arena_Alloc(c->arena, device->bindingCount * (uint32_t)sizeof(DdfBinding),
                                                 ARENA_ALIGN_MAX);

    if (!device->bindings)
        return ddfRefuse(c, "no room for its bindings");

    for (i = 0; i < device->bindingCount; i++)
    {
        if (!ddfBinding(c, JsonParse_Element(&c->json, ref, i), &device->bindings[i]))
            return 0;
    }

    return 1;
}


/* The items a matchexpr names as R.item('name') or R.item("name"), each once: what the
   interview reads before the match. A name made at run time is not seen. */
static int ddfMatchItems(DdfCompiler *c, const char *text, DdfDevice *device)
{
    DcStr rest = DcStr_Make(text, ddfLength(text));
    DcStr call = DC_STR("R.item(");
    DcStr name;
    DcAtom atom;
    uint32_t length;
    uint32_t i;
    char quote;

    while (rest.length > 0)
    {
        if (!DcStr_StartsWith(rest, call))
        {
            rest = DcStr_Make(rest.text + 1, rest.length - 1);
            continue;
        }

        rest = DcStr_Make(rest.text + call.length, rest.length - call.length);

        while (rest.length > 0 && rest.text[0] == ' ')
            rest = DcStr_Make(rest.text + 1, rest.length - 1);

        if (rest.length == 0 || (rest.text[0] != '\'' && rest.text[0] != '"'))
            continue;

        quote = rest.text[0];
        rest = DcStr_Make(rest.text + 1, rest.length - 1);
        length = rest.length;

        /* a name without its closing quote is none */
        if (!DcStr_Split(&rest, quote, &name) || name.length == length ||
            DcAtoms_Add(c->atoms, name, &atom) != DC_OK)
            continue;

        for (i = 0; i < device->matchItemCount && device->matchItems[i] != atom; i++)
            ;

        if (i == device->matchItemCount && i < DDF_MATCH_ITEMS_MAX)
        {
            device->matchItems[i] = atom;
            device->matchItemCount++;
        }
    }

    return 1;
}

static int ddfDevice(DdfCompiler *c, const char *path, DdfDevice *device)
{
    const char *text;
    cj_size at = DDF_ROOT + 1;
    cj_size name;
    int hasSubDevices = 0;
    int isOk = 1;
    uint32_t length = ddfLength(path);
    char *copy = (char *)Arena_Alloc(c->arena, length + 1, 1);

    if (!copy)
        return ddfRefuse(c, "no room for its path");

    Dc_memcpy(copy, path, length + 1);
    device->path = copy;

    while (isOk && ddfNextMember(c, DDF_ROOT, &at, &name))
    {
        if (ddfKeyIs(c, name, "subdevices"))
        {
            hasSubDevices = 1;
            isOk = ddfSubDevices(c, name + 2, device);
        }
        else if (ddfKeyIs(c, name, "bindings"))
        {
            isOk = ddfBindings(c, name + 2, device);
        }
        else if (ddfKeyIs(c, name, "sleeper"))
        {
            isOk = ddfFlag(c, name + 2, &device->isSleeper);
        }
        else if (ddfKeyIs(c, name, "supportsMgmtBind"))
        {
            isOk = ddfFlag(c, name + 2, &device->supportsMgmtBind);
            device->hasMgmtBind = 1;
        }
        else if (ddfKeyIs(c, name, "matchexpr"))
        {
            text = ddfString(c, name + 2);
            isOk = (text && ddfProgram(c, text, ddfLength(text), &device->matchExpr) &&
                    ddfMatchItems(c, text, device)) ||
                   ddfRefuse(c, "a matchexpr that is no string");
        }
        else
        {
            ddfOtherKey(c, name);
        }
    }

    if (isOk && !hasSubDevices)
        return ddfRefuse(c, "a DDF without sub-devices");

    return isOk;
}

static DcStatus ddfBegin(DdfCompiler *c, const char *text, uint32_t length, Arena *arena, cj_token *tokens,
                         uint32_t tokenMax, DdfCompileReport *report)
{
    Dc_memset(report, 0, sizeof(*report));
    c->arena = arena;
    c->report = report;

    if (JsonParse_Document(&c->json, text, length, tokens, tokenMax) != DC_OK || !JsonParse_IsObject(&c->json, DDF_ROOT))
    {
        ddfRefuse(c, "no JSON object, or more of it than tokens");
        return DC_ERR_INVALID;
    }

    return DC_OK;
}

/* A refusal: the arena as it was, and the status that says why. */
static DcStatus ddfFail(DdfCompiler *c, ArenaMark mark, uint32_t refusedBefore)
{
    DcStatus status = DC_ERR_INVALID;

    if (c->arena->refused != refusedBefore)
        status = DC_ERR_NO_SPACE;

    Arena_Rewind(c->arena, mark);
    return status;
}

void DdfGeneric_Init(DdfGeneric *generic, DcAtoms *atoms)
{
    generic->atoms = atoms;
    generic->count = 0;
    generic->commandCount = 0;
    generic->deviceItemCount = 0;
}

/* One item of the device's own resource: its name a generic item's, its source a name. */
static int ddfDeviceItem(DdfCompiler *c, const DdfGeneric *generic, cj_token_ref ref, DdfDeviceItem *item)
{
    cj_size at = ref + 1;
    cj_size name;

    Dc_memset(item, 0, sizeof(*item));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a device item that is no object");

    while (ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "name") && !ddfAtomMember(c, name + 2, &item->name))
            return 0;

        if (ddfKeyIs(c, name, "source") && !ddfAtomMember(c, name + 2, &item->source))
            return 0;

        if (!ddfKeyIs(c, name, "name") && !ddfKeyIs(c, name, "source"))
            ddfOtherKey(c, name);
    }

    if (item->name == 0 || !DdfGeneric_Item(generic, item->name))
        return ddfRefuse(c, "a device item no item file defines");

    return 1;
}

static int ddfVirtualItem(DdfCompiler *c, const DdfGeneric *generic, cj_token_ref ref, DdfVirtualItem *item)
{
    cj_size at = ref + 1;
    cj_size name;
    uint8_t isPublic = 1;

    Dc_memset(item, 0, sizeof(*item));

    if (!JsonParse_IsObject(&c->json, ref))
        return ddfRefuse(c, "a virtual item that is no object");

    while (ddfNextMember(c, ref, &at, &name))
    {
        if (ddfKeyIs(c, name, "name") && !ddfAtomMember(c, name + 2, &item->name))
            return 0;
        else if (ddfKeyIs(c, name, "public") && !ddfFlag(c, name + 2, &isPublic))
            return 0;
        else if (ddfKeyIs(c, name, "optional") && !ddfFlag(c, name + 2, &item->isOptional))
            return 0;
        else if (ddfKeyIs(c, name, "default") && !ddfValue(c, name + 2, &item->defaultValue))
            return 0;
        else if (ddfKeyIs(c, name, "default"))
            item->hasDefault = 1;
        else if (!ddfKeyIs(c, name, "name") && !ddfKeyIs(c, name, "public") && !ddfKeyIs(c, name, "optional"))
            ddfOtherKey(c, name);
    }

    item->isHidden = (uint8_t)!isPublic;

    if (item->name == 0 || !DdfGeneric_Item(generic, item->name))
        return ddfRefuse(c, "a virtual item no item file defines");

    return 1;
}

/* a virtual type's name of key, a sensor of it made with it; 0 when it has none */
static int ddfVirtualName(DdfCompiler *c, const char *key, DcAtom *out)
{
    cj_token_ref ref = JsonParse_Member(&c->json, DDF_ROOT, key);

    *out = 0;
    return ref == JSON_PARSE_NONE || ddfAtomMember(c, ref, out);
}

DcStatus DdfGeneric_AddVirtualFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                   Arena *arena, cj_token *tokens, uint32_t tokenMax, DdfCompileReport *report)
{
    ArenaMark mark = Arena_Mark(arena);
    uint32_t refusedBefore = arena->refused;
    DdfVirtualType type;
    cj_token_ref array;
    DdfCompiler c;
    uint32_t count = 0;
    uint32_t i;

    Dc_memset(&c, 0, sizeof(c));
    Dc_memset(&type, 0, sizeof(type));
    c.path = path;
    c.atoms = generic->atoms;

    if (ddfBegin(&c, text, length, arena, tokens, tokenMax, report) != DC_OK)
        return DC_ERR_INVALID;

    array = JsonParse_Member(&c.json, DDF_ROOT, "items");

    if (JsonParse_IsArray(&c.json, array))
        count = JsonParse_Count(&c.json, array);

    if (!ddfAtomMember(&c, JsonParse_Member(&c.json, DDF_ROOT, "type"), &type.type) || type.type == 0)
    {
        ddfRefuse(&c, "a virtual type of no type");
        return ddfFail(&c, mark, refusedBefore);
    }

    if (!JsonParse_IsArray(&c.json, array) || count > DDF_VIRTUAL_ITEM_MAX)
    {
        ddfRefuse(&c, "no items, or more virtual items than kept");
        return ddfFail(&c, mark, refusedBefore);
    }

    if (!ddfVirtualName(&c, "modelid", &type.modelId) || !ddfVirtualName(&c, "manufacturername", &type.manufacturer) ||
        !ddfVirtualName(&c, "swversion", &type.swVersion))
        return ddfFail(&c, mark, refusedBefore);

    for (i = 0; i < count; i++)
    {
        if (!ddfVirtualItem(&c, generic, JsonParse_Element(&c.json, array, i), &type.items[i]))
            return ddfFail(&c, mark, refusedBefore);
    }

    type.itemCount = count;

    for (i = 0; i < generic->virtualTypeCount && generic->virtualTypes[i].type != type.type; i++)
    {
    }

    if (i == DDF_VIRTUAL_TYPE_MAX)
    {
        ddfRefuse(&c, "more virtual types than kept");
        Arena_Rewind(arena, mark);
        return DC_ERR_NO_SPACE;
    }

    generic->virtualTypes[i] = type;

    if (i == generic->virtualTypeCount)
        generic->virtualTypeCount++;

    return DC_OK;
}

const DdfVirtualType *DdfGeneric_VirtualType(const DdfGeneric *generic, DcAtom type)
{
    uint32_t i;

    for (i = 0; generic && i < generic->virtualTypeCount; i++)
    {
        if (generic->virtualTypes[i].type == type)
            return &generic->virtualTypes[i];
    }

    return 0;
}

DcStatus DdfGeneric_SetDeviceFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                  Arena *arena, cj_token *tokens, uint32_t tokenMax, DdfCompileReport *report)
{
    ArenaMark mark = Arena_Mark(arena);
    uint32_t refusedBefore = arena->refused;
    DdfDeviceItem items[DDF_DEVICE_ITEM_MAX];
    cj_token_ref array;
    DdfCompiler c;
    uint32_t count;
    uint32_t i;

    Dc_memset(&c, 0, sizeof(c));
    c.path = path;
    c.atoms = generic->atoms;

    if (ddfBegin(&c, text, length, arena, tokens, tokenMax, report) != DC_OK)
        return DC_ERR_INVALID;

    array = JsonParse_Member(&c.json, DDF_ROOT, "items");
    count = 0;

    if (JsonParse_IsArray(&c.json, array))
        count = JsonParse_Count(&c.json, array);

    if (!JsonParse_IsArray(&c.json, array) || count > DDF_DEVICE_ITEM_MAX)
    {
        ddfRefuse(&c, "no items, or more device items than kept");
        return ddfFail(&c, mark, refusedBefore);
    }

    for (i = 0; i < count; i++)
    {
        if (!ddfDeviceItem(&c, generic, JsonParse_Element(&c.json, array, i), &items[i]))
            return ddfFail(&c, mark, refusedBefore);
    }

    Dc_memcpy(generic->deviceItems, items, count * sizeof(items[0]));
    generic->deviceItemCount = count;
    return DC_OK;
}

DcStatus DdfGeneric_AddFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                            const DdfScriptReader *scripts, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                            DdfCompileReport *report)
{
    ArenaMark mark = Arena_Mark(arena);
    uint32_t refusedBefore = arena->refused;
    DdfItem item;
    DdfCompiler c;
    uint32_t i;

    Dc_memset(&c, 0, sizeof(c));
    c.scripts = scripts;
    c.path = path;
    c.atoms = generic->atoms;

    if (ddfBegin(&c, text, length, arena, tokens, tokenMax, report) != DC_OK)
        return DC_ERR_INVALID;

    if (!ddfItem(&c, DDF_ROOT, &item))
        return ddfFail(&c, mark, refusedBefore);

    /* a later location's item of the same id stands, as legacy's DDF load replaces it */
    for (i = 0; i < generic->count && generic->items[i].name != item.name; i++)
    {
    }

    if (i == DDF_GENERIC_MAX)
    {
        ddfRefuse(&c, "more generic items than kept");
        return ddfFail(&c, mark, refusedBefore);
    }

    generic->items[i] = item;

    if (i == generic->count)
        generic->count++;

    return DC_OK;
}

const DdfItem *DdfGeneric_Item(const DdfGeneric *generic, DcAtom name)
{
    uint32_t i;

    for (i = 0; name != 0 && i < generic->count; i++)
    {
        if (generic->items[i].name == name)
            return &generic->items[i];
    }

    return 0;
}

DcStatus DdfGeneric_AddCommandFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                   const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                                   uint32_t tokenMax, DdfCompileReport *report)
{
    ArenaMark mark = Arena_Mark(arena);
    uint32_t refusedBefore = arena->refused;
    DdfCommand command;
    DdfCompiler c;
    uint32_t i;

    Dc_memset(&c, 0, sizeof(c));
    c.scripts = scripts;
    c.path = path;
    c.atoms = generic->atoms;

    if (ddfBegin(&c, text, length, arena, tokens, tokenMax, report) != DC_OK)
        return DC_ERR_INVALID;

    if (!ddfCommand(&c, DDF_ROOT, &command))
        return ddfFail(&c, mark, refusedBefore);

    /* a later location's command of the same id stands */
    for (i = 0; i < generic->commandCount && generic->commands[i].name != command.name; i++)
    {
    }

    if (i == DDF_GENERIC_COMMAND_MAX)
    {
        ddfRefuse(&c, "more generic commands than kept");
        return ddfFail(&c, mark, refusedBefore);
    }

    generic->commands[i] = command;

    if (i == generic->commandCount)
        generic->commandCount++;

    return DC_OK;
}

const DdfCommand *DdfGeneric_Command(const DdfGeneric *generic, DcAtom name)
{
    uint32_t i;

    for (i = 0; name != 0 && i < generic->commandCount; i++)
    {
        if (generic->commands[i].name == name)
            return &generic->commands[i];
    }

    return 0;
}

/* An access of a function file: absent, or a function of its own fn. */
static int ddfFunctionAccess(DdfCompiler *c, const char *key, uint8_t fn, DdfFunction *f)
{
    cj_token_ref ref = JsonParse_Member(&c->json, DDF_ROOT, key);

    Dc_memset(f, 0, sizeof(*f));

    if (ref == JSON_PARSE_NONE)
        return 1;

    if (!ddfFunction(c, ref, f))
        return 0;

    f->fn = fn;
    return 1;
}

DcStatus DdfGeneric_AddFunctionFile(DdfGeneric *generic, const char *text, uint32_t length, const char *path,
                                    const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                                    uint32_t tokenMax, DdfCompileReport *report)
{
    ArenaMark mark = Arena_Mark(arena);
    uint32_t refusedBefore = arena->refused;
    DdfFunctionFile file;
    DdfFunction named;
    DdfCompiler c;
    uint32_t i;

    Dc_memset(&c, 0, sizeof(c));
    Dc_memset(&file, 0, sizeof(file));
    Dc_memset(&named, 0, sizeof(named));
    c.scripts = scripts;
    c.path = path;
    c.atoms = generic->atoms;

    if (ddfBegin(&c, text, length, arena, tokens, tokenMax, report) != DC_OK)
        return DC_ERR_INVALID;

    if (!ddfFnOf(&c, JsonParse_Member(&c.json, DDF_ROOT, "fn"), &named) ||
        !ddfFunctionAccess(&c, "parse", DDF_FN_SCRIPTED, &file.parse) ||
        !ddfFunctionAccess(&c, "read", DDF_FN_ZCL_CMD, &file.read) ||
        !ddfFunctionAccess(&c, "write", DDF_FN_ZCL_CMD, &file.write))
        return ddfFail(&c, mark, refusedBefore);

    if (named.fn != DDF_FN_SCRIPTED)
    {
        ddfRefuse(&c, "a function file of a native function");
        return ddfFail(&c, mark, refusedBefore);
    }

    file.name = named.name;

    /* a later location's file of the same name stands */
    for (i = 0; i < generic->functionCount && generic->functions[i].name != file.name; i++)
    {
    }

    if (i == DDF_GENERIC_FUNCTION_MAX)
    {
        ddfRefuse(&c, "more function files than kept");
        return ddfFail(&c, mark, refusedBefore);
    }

    generic->functions[i] = file;

    if (i == generic->functionCount)
        generic->functionCount++;

    return DC_OK;
}

const DdfFunctionFile *DdfGeneric_Function(const DdfGeneric *generic, DcAtom name)
{
    uint32_t i;

    for (i = 0; name != 0 && i < generic->functionCount; i++)
    {
        if (generic->functions[i].name == name)
            return &generic->functions[i];
    }

    return 0;
}

DcStatus Ddf_Compile(const char *text, uint32_t length, const char *path, const DdfIndex *constants,
                     const DdfGeneric *generic, const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                     uint32_t tokenMax, const DdfDevice **out, DdfCompileReport *report)
{
    ArenaMark mark = Arena_Mark(arena);
    uint32_t refusedBefore = arena->refused;
    DdfDevice *device;
    DdfCompiler c;

    Dc_memset(&c, 0, sizeof(c));
    c.constants = constants;
    c.generic = generic;
    c.atoms = constants->atoms;
    c.scripts = scripts;
    c.path = path;

    if (ddfBegin(&c, text, length, arena, tokens, tokenMax, report) != DC_OK)
        return DC_ERR_INVALID;

    device = (DdfDevice *)Arena_Alloc(arena, (uint32_t)sizeof(DdfDevice), ARENA_ALIGN_MAX);

    if (!device)
    {
        ddfRefuse(&c, "no room for the device");
        return ddfFail(&c, mark, refusedBefore);
    }

    Dc_memset(device, 0, sizeof(*device));

    if (!ddfDevice(&c, path, device))
        return ddfFail(&c, mark, refusedBefore);

    *out = device;
    return DC_OK;
}
