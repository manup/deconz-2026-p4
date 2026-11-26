/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "ddf_json.h"
#include "u_sstream_ex.h"
#include "rest_frames.h"

#define REST_FRAMES_TOKENS_MAX 8u
#define REST_FRAMES_WINDOW_MS 1000u

void RestFrames_Init(RestFrames *frames)
{
    Dc_memset(frames, 0, sizeof(*frames));
}

int RestFrames_Add(RestFrames *frames, const CoreFrame *frame, uint32_t nowMs)
{
    if (nowMs - frames->windowMs >= REST_FRAMES_WINDOW_MS)
    {
        frames->windowMs = nowMs;
        frames->inWindow = 0;
    }

    if (frames->inWindow >= REST_FRAMES_PER_S || frames->count == REST_FRAMES_MAX)
    {
        frames->dropped++;
        return 0;
    }

    frames->inWindow++;
    frames->frames[(frames->head + frames->count) % REST_FRAMES_MAX] = *frame;
    frames->keptMs[(frames->head + frames->count) % REST_FRAMES_MAX] = nowMs;
    frames->count++;
    return 1;
}

void RestFrames_Pop(RestFrames *frames)
{
    if (frames->count == 0)
        return;

    frames->head = (frames->head + 1) % REST_FRAMES_MAX;
    frames->count--;
}

const CoreFrame *RestFrames_Oldest(RestFrames *frames, uint32_t nowMs)
{
    while (frames->count > 0 && nowMs - frames->keptMs[frames->head] > REST_FRAMES_STALE_MS)
    {
        RestFrames_Pop(frames);
        frames->dropped++;
    }

    if (frames->count == 0)
        return 0;

    return &frames->frames[frames->head];
}

static void restFramesHex(JsonOut *out, const char *key, uint32_t value)
{
    char text[8];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, value, 4, 0);
    JsonOut_Key(out, DcStr_Bounded(key, 16));
    JsonOut_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
}

void RestFrames_Event(const CoreFrame *frame, uint32_t startMs, JsonOut *out)
{
    /* the keys in legacy's order, as JsonOut takes them */
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("at"));
    JsonOut_Int(out, frame->atMs - startMs);
    restFramesHex(out, "cluster", frame->clusterId);
    JsonOut_Key(out, DC_STR("dir"));

    if (frame->isTx)
        JsonOut_String(out, DC_STR("tx"));
    else
        JsonOut_String(out, DC_STR("rx"));

    restFramesHex(out, "dst", frame->dst);
    JsonOut_Key(out, DC_STR("e"));
    JsonOut_String(out, DC_STR("frame"));

    if (frame->isGroup)
    {
        JsonOut_Key(out, DC_STR("group"));
        JsonOut_Bool(out, 1);
    }

    if (frame->isTx)
    {
        JsonOut_Key(out, DC_STR("ok"));
        JsonOut_Bool(out, frame->isOk);
    }
    else
    {
        JsonOut_Key(out, DC_STR("lqi"));
        JsonOut_Int(out, frame->lqi);
    }

    restFramesHex(out, "profile", frame->profileId);
    restFramesHex(out, "src", frame->src);
    JsonOut_Key(out, DC_STR("t"));
    JsonOut_String(out, DC_STR("event"));
    JsonOut_ObjectEnd(out);
}

int RestFrames_Command(DcStr text, uint8_t *kinds)
{
    cj_token tokens[REST_FRAMES_TOKENS_MAX];
    const cj_token *token;
    cj_token_ref ref;
    DdfJson json;

    if (DdfJson_Parse(&json, text.text, text.length, tokens, REST_FRAMES_TOKENS_MAX) != DC_OK ||
        !DdfJson_IsObject(&json, 0))
        return 0;

    ref = DdfJson_Member(&json, 0, "aps");

    if (ref == DDF_JSON_NONE)
        return 0;

    token = &json.ctx.tokens[ref];

    /* true or false, nothing else */
    if (token->type != CJ_TOKEN_PRIMITIVE)
        return 0;

    if (DcStr_Equal(DcStr_Make((const char *)json.ctx.buf + token->pos, token->len), DC_STR("true")))
        *kinds = REST_KIND_FRAMES;
    else if (DcStr_Equal(DcStr_Make((const char *)json.ctx.buf + token->pos, token->len), DC_STR("false")))
        *kinds = 0;
    else
        return 0;

    return 1;
}
