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
#include "json_parse.h"
#include "json_write.h"
#include "pl.h"
#include "u_sstream_ex.h"
#include "api_write_inner.h"
#include "zcl_spec.h"

#define API_WRITE_XY_SCALE 65535.0        /* x as the Color cluster's CurrentX, as deCONZ v2 scales it */
#define API_WRITE_SELECT_S 2              /* alert select's identify time: Hue lights take no 1 */
#define API_WRITE_LSELECT_S 15            /* lselect's, the Hue bridge's */

/* deCONZ v2's RStateAlertValuesTriggerEffect */
static const ApiWriteAlert s_alerts[] = {
    { "none", 0, 0 },        { "select", 0, API_WRITE_SELECT_S }, { "lselect", 0, API_WRITE_LSELECT_S },
    { "blink", 1, ZCL_IDENTIFY_EFFECT_BLINK },
    { "breathe", 1, ZCL_IDENTIFY_EFFECT_BREATHE },
    { "okay", 1, ZCL_IDENTIFY_EFFECT_OKAY },
    { "channelchange", 1, ZCL_IDENTIFY_EFFECT_CHANNEL_CHANGE },
    { "finish", 1, ZCL_IDENTIFY_EFFECT_FINISH },
    { "stop", 1, ZCL_IDENTIFY_EFFECT_STOP }
};

const ApiWriteAlert *ApiWriteInner_Alert(const JsonKey *key)
{
    uint32_t i;

    if (key->value != JSON_KEY_STRING)
        return 0;

    for (i = 0; i < sizeof(s_alerts) / sizeof(s_alerts[0]); i++)
    {
        if (Dc_streq(s_alerts[i].name, key->text))
            return &s_alerts[i];
    }

    return 0;
}

const char *ApiWriteInner_Effect(const JsonKey *key)
{
    if (key->value != JSON_KEY_STRING)
        return 0;

    if (Dc_streq(key->text, "none"))
        return "none";

    if (Dc_streq(key->text, "colorloop"))
        return "colorloop";

    return 0;
}

ApiWriteXy ApiWriteInner_Xy(const JsonKey *key, int isPair, double *x, double *y, char *text, uint32_t cap)
{
    JsonParseToken tokens[8];
    JsonParse json;
    U_SStream ss;
    DcStr raw[2];
    double value[2];
    uint32_t used;
    uint32_t i;

    if (JsonParse_Document(&json, key->raw.text, key->raw.length, tokens, 8) != DC_OK ||
        !JsonParse_IsArray(&json, 0) || JsonParse_Count(&json, 0) < 2 || (isPair && JsonParse_Count(&json, 0) != 2))
        return API_WRITE_XY_NONE;

    for (i = 0; i < 2; i++)
    {
        raw[i] = JsonParse_Raw(&json, JsonParse_Element(&json, 0, i));

        if (!JsonParse_IsPrimitive(&json, JsonParse_Element(&json, 0, i)) ||
            Pl_ParseDecimal(raw[i].text, raw[i].length, &value[i], &used) != DC_OK || used != raw[i].length)
            return API_WRITE_XY_NONE;
    }

    if (value[0] < 0.0 || value[0] > 1.0 || value[1] < 0.0 || value[1] > 1.0)
    {
        U_sstream_init(&ss, text, cap);
        U_sstream_put_char(&ss, '[');
        U_sstream_put_strn(&ss, raw[0].text, raw[0].length);
        U_sstream_put_char(&ss, ',');
        U_sstream_put_strn(&ss, raw[1].text, raw[1].length);
        U_sstream_put_char(&ss, ']');
        return API_WRITE_XY_OUT;
    }

    *x = value[0];
    *y = value[1];
    return API_WRITE_XY_GOOD;
}

int64_t ApiWriteInner_XyLevel(double value)
{
    return ApiWriteInner_Clamp((int64_t)(value * API_WRITE_XY_SCALE), 1, ZCL_COLOR_XY_MAX);
}

DcStr ApiWriteInner_XyText(double x, double y, char *out, uint32_t cap)
{
    U_SStream ss;
    uint32_t length;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_char(&ss, '[');
    length = JsonWrite_DoubleText(x, &out[U_sstream_pos(&ss)], cap - U_sstream_pos(&ss));
    ss.pos += length;
    U_sstream_put_char(&ss, ',');
    length = JsonWrite_DoubleText(y, &out[U_sstream_pos(&ss)], cap - U_sstream_pos(&ss));
    ss.pos += length;
    U_sstream_put_char(&ss, ']');
    return DcStr_Make(out, U_sstream_pos(&ss));
}
