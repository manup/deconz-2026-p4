/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_quirks.h"
#include "dc_mem.h"
#include "dc_str.h"
#include "ddf_compile.h"
#include "js_parse.h"
#include "zcl_codec.h"

#define DDF_QUIRK_NAME_MAX 64

/* the statuses a Query Next Image Request may be answered with, by R8's names */
static const struct
{
    const char *name;
    uint8_t status;
} s_otaStatuses[] = { { "ABORT", ZCL_STATUS_ABORT }, { "NO_IMAGE_AVAILABLE", ZCL_STATUS_NO_IMAGE_AVAILABLE } };

/* key's name into *out, a constant resolved; 0 when the file names none */
static int ddfQuirkName(JsonParse *json, DcAtoms *atoms, const DdfIndex *index, const char *key, DcAtom *out)
{
    cj_token_ref ref = JsonParse_Member(json, 0, key);
    char text[DDF_QUIRK_NAME_MAX];

    *out = 0;

    if (ref == JSON_PARSE_NONE)
        return 1;

    if (!JsonParse_String(json, ref, text, sizeof(text)))
        return 0;

    return DcAtoms_Add(atoms, DcStr_Bounded(DdfIndex_Resolve(index, text), DDF_QUIRK_NAME_MAX), out) == DC_OK;
}

static int ddfQuirkIsFixed(uint8_t type)
{
    return !(type >= ZCL_TYPE_OCTET_STRING && type <= ZCL_TYPE_LONG_CHARACTER_STRING) && type != ZCL_TYPE_ARRAY &&
           type != ZCL_TYPE_STRUCTURE && type != ZCL_TYPE_SET && type != ZCL_TYPE_BAG;
}

static int ddfQuirkAnswer(JsonParse *json, cj_token_ref ref, DdfQuirkAnswer *out)
{
    static const uint8_t zeros[DDF_QUIRK_VALUE_MAX] = { 0 };
    cj_token_ref mf = JsonParse_Member(json, ref, "mf");
    uint64_t cluster;
    uint64_t attribute;
    uint64_t type;
    uint64_t value;
    uint64_t code = 0;
    uint32_t i;

    if (!JsonParse_IsObject(json, ref) ||
        !DdfCompile_Number(json, JsonParse_Member(json, ref, "cluster"), 0xffff, &cluster) ||
        !DdfCompile_Number(json, JsonParse_Member(json, ref, "attribute"), 0xffff, &attribute) ||
        !DdfCompile_Number(json, JsonParse_Member(json, ref, "type"), 0xff, &type) ||
        !DdfCompile_Number(json, JsonParse_Member(json, ref, "value"), UINT64_MAX, &value) ||
        (mf != JSON_PARSE_NONE && !DdfCompile_Number(json, mf, 0xffff, &code)) || !ddfQuirkIsFixed((uint8_t)type))
        return 0;

    out->length = (uint8_t)ZclCodec_ValueLength((uint8_t)type, zeros, sizeof(zeros));

    if (out->length == 0 || (out->length < 8 && (value >> (8u * out->length)) != 0))
        return 0;

    out->cluster = (uint16_t)cluster;
    out->attribute = (uint16_t)attribute;
    out->manufacturerCode = (uint16_t)code;
    out->type = (uint8_t)type;

    for (i = 0; i < out->length; i++)
        out->value[i] = (uint8_t)(value >> (8u * i));

    return 1;
}

static int ddfQuirkOta(JsonParse *json, cj_token_ref coordinator, DdfQuirk *out)
{
    cj_token_ref ota = JsonParse_Member(json, coordinator, "ota");
    char name[24];
    uint32_t i;

    if (ota == JSON_PARSE_NONE)
        return 1;

    if (!JsonParse_String(json, JsonParse_Member(json, ota, "status"), name, sizeof(name)))
        return 0;

    for (i = 0; i < sizeof(s_otaStatuses) / sizeof(s_otaStatuses[0]); i++)
    {
        if (Dc_streq(name, s_otaStatuses[i].name))
        {
            out->hasOtaStatus = 1;
            out->otaStatus = s_otaStatuses[i].status;
            return 1;
        }
    }

    return 0;
}

/* A reply's script, read beside the file at path, its source copied into arena and compiled there. */
static int ddfQuirkScript(JsonParse *json, cj_token_ref ref, const char *path, const DdfScriptReader *scripts,
                          Arena *arena, const JsProgram **out)
{
    char name[DDF_QUIRK_NAME_MAX];
    const char *text = 0;
    uint32_t length = 0;
    JsError error;
    char *copy;

    if (!scripts || !JsonParse_String(json, ref, name, sizeof(name)) ||
        scripts->read(scripts->context, path, name, &text, &length) != DC_OK)
        return 0;

    copy = (char *)Arena_Alloc(arena, length + 1, 1);

    if (!copy)
        return 0;

    Dc_memcpy(copy, text, length);
    copy[length] = '\0';
    return Js_Compile(copy, length, arena, out, &error) == DC_OK;
}

/* "frame": the cluster command a quirk answers; "coordinator"."reply": the command, frame control and script it
   answers with. */
static int ddfQuirkFrame(JsonParse *json, cj_token_ref frame, cj_token_ref coordinator, const char *path,
                         const DdfScriptReader *scripts, Arena *arena, DdfQuirk *out)
{
    cj_token_ref reply = JsonParse_Member(json, coordinator, "reply");
    uint64_t cluster;
    uint64_t command;
    uint64_t replyCommand;
    uint64_t control;

    if (!DdfCompile_Number(json, JsonParse_Member(json, frame, "cl"), 0xffff, &cluster) ||
        !DdfCompile_Number(json, JsonParse_Member(json, frame, "cmd"), 0xff, &command) ||
        !DdfCompile_Number(json, JsonParse_Member(json, reply, "cmd"), 0xff, &replyCommand) ||
        !DdfCompile_Number(json, JsonParse_Member(json, reply, "fc"), 0xff, &control) ||
        !ddfQuirkScript(json, JsonParse_Member(json, reply, "script"), path, scripts, arena, &out->reply))
        return 0;

    out->hasFrame = 1;
    out->frameCluster = (uint16_t)cluster;
    out->frameCommand = (uint8_t)command;
    out->replyCommand = (uint8_t)replyCommand;
    out->replyControl = (uint8_t)control;
    return 1;
}

DcStatus DdfQuirks_Add(DdfQuirks *quirks, DcAtoms *atoms, const DdfIndex *index, const char *text, uint32_t length,
                       const char *path, const DdfScriptReader *scripts, Arena *arena, cj_token *tokens,
                       uint32_t tokenMax)
{
    ArenaMark mark = Arena_Mark(arena);
    cj_token_ref frame;
    DdfQuirk quirk;
    JsonParse json;
    cj_token_ref coordinator;
    cj_token_ref answers;
    cj_token_ref code;
    uint64_t number;
    uint32_t i;

    Dc_memset(&quirk, 0, sizeof(quirk));

    if (JsonParse_Document(&json, text, length, tokens, tokenMax) != DC_OK || !JsonParse_IsObject(&json, 0) ||
        !ddfQuirkName(&json, atoms, index, "manufacturername", &quirk.manufacturer) ||
        !ddfQuirkName(&json, atoms, index, "modelid", &quirk.model))
        return DC_ERR_INVALID;

    code = JsonParse_Member(&json, 0, "manufacturercode");

    if (code != JSON_PARSE_NONE)
    {
        if (!DdfCompile_Number(&json, code, 0xffff, &number))
            return DC_ERR_INVALID;

        quirk.hasManufacturerCode = 1;
        quirk.manufacturerCode = (uint16_t)number;
    }

    coordinator = JsonParse_Member(&json, 0, "coordinator");
    frame = JsonParse_Member(&json, 0, "frame");

    /* a frame's quirk names no device; a device's needs one, and a model alone would match a device of any
       manufacturer */
    if (frame != JSON_PARSE_NONE && (quirk.manufacturer != 0 || quirk.model != 0 || quirk.hasManufacturerCode))
        return DC_ERR_INVALID;

    if (frame == JSON_PARSE_NONE &&
        ((quirk.manufacturer == 0 && !quirk.hasManufacturerCode) || (quirk.model != 0 && quirk.manufacturer == 0)))
        return DC_ERR_INVALID;

    answers = JsonParse_Member(&json, coordinator, "answers");

    if (!JsonParse_IsObject(&json, coordinator) || !ddfQuirkOta(&json, coordinator, &quirk) ||
        (answers != JSON_PARSE_NONE && !JsonParse_IsArray(&json, answers)))
        return DC_ERR_INVALID;

    for (i = 0; answers != JSON_PARSE_NONE && i < JsonParse_Count(&json, answers); i++)
    {
        if (quirk.answerCount == DDF_QUIRK_ANSWER_MAX)
            return DC_ERR_NO_SPACE;

        if (!ddfQuirkAnswer(&json, JsonParse_Element(&json, answers, i), &quirk.answers[quirk.answerCount]))
            return DC_ERR_INVALID;

        quirk.answerCount++;
    }

    if (quirks->count == DDF_QUIRK_MAX)
        return DC_ERR_NO_SPACE;

    /* the reply's script last: a file refused before it leaves the arena as it was */
    if (frame != JSON_PARSE_NONE && !ddfQuirkFrame(&json, frame, coordinator, path, scripts, arena, &quirk))
    {
        Arena_Rewind(arena, mark);
        return DC_ERR_INVALID;
    }

    quirks->quirks[quirks->count] = quirk;
    quirks->count++;
    return DC_OK;
}

const DdfQuirk *DdfQuirks_Find(const DdfQuirks *quirks, const DcAtoms *atoms, DcAtom manufacturer, DcAtom model,
                               int hasManufacturerCode, uint16_t manufacturerCode)
{
    const DdfQuirk *best = 0;
    const DdfQuirk *quirk;
    uint32_t bestRank = 0;
    uint32_t rank;
    uint32_t i;

    for (i = 0; i < quirks->count; i++)
    {
        quirk = &quirks->quirks[i];

        if (quirk->hasFrame)
            continue;

        if ((quirk->manufacturer != 0 &&
             (manufacturer == 0 ||
              !DcStr_EqualCaseless(DcAtoms_Text(atoms, quirk->manufacturer), DcAtoms_Text(atoms, manufacturer)))) ||
            (quirk->model != 0 && quirk->model != model) ||
            (quirk->hasManufacturerCode && (!hasManufacturerCode || quirk->manufacturerCode != manufacturerCode)))
            continue;

        rank = 1;

        if (quirk->manufacturer != 0)
            rank += 2;

        if (quirk->model != 0)
            rank += 4;

        if (rank > bestRank)
        {
            best = quirk;
            bestRank = rank;
        }
    }

    return best;
}

const DdfQuirk *DdfQuirks_FrameReply(const DdfQuirks *quirks, uint16_t cluster, uint8_t command)
{
    uint32_t i;

    for (i = 0; quirks && i < quirks->count; i++)
    {
        if (quirks->quirks[i].hasFrame && quirks->quirks[i].frameCluster == cluster &&
            quirks->quirks[i].frameCommand == command)
            return &quirks->quirks[i];
    }

    return 0;
}
