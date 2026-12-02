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
#include "api_write_inner.h"

#define API_WRITE_WARNING_ONTIME_MAX 0xfffe    /* deCONZ v2's ontime below 0xffff */
#define API_WRITE_WARNING_SECONDS 300          /* a warning's seconds when no ontime is given */

/* deCONZ v2's alerts of a warning device: Start Warning's options octet, its seconds, and whether
   ontime gives them instead */
static const struct
{
    const char *name;
    uint8_t options;
    uint16_t seconds;
    uint8_t isOntime;
} s_alerts[] = {
    { "none", 0x00, 0, 0 },
    { "select", 0x17, 1, 0 },
    { "lselect", 0x17, API_WRITE_WARNING_SECONDS, 1 },
    { "blink", 0x04, API_WRITE_WARNING_SECONDS, 1 },
    { "all", 0x17, 1, 1 }
};

static int apiWriteWarningAlert(const JsonKey *key)
{
    uint32_t i;

    for (i = 0; key->value == JSON_KEY_STRING && i < sizeof(s_alerts) / sizeof(s_alerts[0]); i++)
    {
        if (Dc_streq(s_alerts[i].name, key->text))
            return (int)i;
    }

    return -1;
}

static DcStr apiWriteWarningAddress(ApiWrite *write, uint16_t id, const char *key, char *out, uint32_t cap)
{
    return ApiWriteInner_ObjectAddress(write, "/lights/", id, "/state", key, out, cap);
}

static int64_t apiWriteWarningSeconds(int alert, int hasOntime, int64_t ontime)
{
    if (s_alerts[alert].isOntime && hasOntime)
        return ontime;

    return s_alerts[alert].seconds;
}

/* 1 when the siren's DDF writes state/alert, which deCONZ v2 sends none and select through */
static int apiWriteWarningIsWritten(const ApiWrite *write)
{
    const ModelItem *item = Model_ObjectItem(write->in->state.model, &write->object, "state/alert");

    return item && Device_IsItemWritten(write->in->state.devices, item);
}

/* none or select through the DDF's write of state/alert, its verdict's answer */
static void apiWriteWarningByItem(ApiWrite *write, uint16_t id, int alert)
{
    char address[API_WRITE_ADDRESS_MAX];
    DcStr at = apiWriteWarningAddress(write, id, "alert", address, sizeof(address));
    ApiWriteItemVerdict verdict;
    DeviceTarget target;

    target.name = DC_STR("state/alert");
    target.value = Js_StaticString(s_alerts[alert].name, Dc_strnlen(s_alerts[alert].name, 8));
    verdict = ApiWriteInner_SetObjectItems(write, &target, 1, 1);

    if (verdict == API_WRITE_ITEM_SET)
        ApiWriteInner_SuccessText(write, at, DcStr_Bounded(s_alerts[alert].name, 8));
    else
        ApiWriteInner_ItemError(write, verdict, at, "alert", s_alerts[alert].name, "alert");
}

/* a Start Warning of alert; refused, deCONZ v2's bridge busy in its success's place, 200 */
static void apiWriteWarningCommand(ApiWrite *write, uint16_t id, int alert, int64_t seconds)
{
    char address[API_WRITE_ADDRESS_MAX];
    DeviceRefusal refusal;

    ApiWriteInner_Command(write, "warning", "options", s_alerts[alert].options);
    ApiWriteInner_Param(write, "duration", Js_Number((double)seconds));
    ApiWriteInner_SuccessText(write, apiWriteWarningAddress(write, id, "alert", address, sizeof(address)),
                              DcStr_Bounded(s_alerts[alert].name, 8));

    if (write->isFull || write->in->sink->requestCommands(write->object.device->ieee, write->object.resource,
                                                            write->commands, write->commandCount,
                                                            &refusal) == 0)
        ApiWriteInner_BusyAt(write, 0);
}

void ApiWriteWarning_State(ApiWrite *write, uint16_t id, DcStr state)
{
    char address[API_WRITE_ADDRESS_MAX];
    const JsonKey *key;
    int64_t ontime = 0;
    int hasOntime = 0;
    int alert = -1;
    int hasAlert = 0;
    uint32_t i;

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (Dc_streq(key->name, "alert") &&
            !Model_ObjectItem(write->in->state.model, &write->object, "state/alert"))
        {
            ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, state, "parameter, alert, not available",
                                  "", "", "");
        }
        else if (Dc_streq(key->name, "alert"))
        {
            hasAlert = 1;
            alert = apiWriteWarningAlert(key);

            if (alert < 0)
                ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE,
                                      apiWriteWarningAddress(write, id, "alert", address, sizeof(address)),
                                      "invalid value, ", key->text, ", for parameter, ", "alert");
        }
        else if (Dc_streq(key->name, "ontime"))
        {
            /* an ontime of 0 none, as deCONZ v2 takes only one above it */
            if (ApiWriteInner_Whole(key, 0, API_WRITE_WARNING_ONTIME_MAX, &ontime))
                hasOntime = ontime > 0;
            else
                ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE,
                                      apiWriteWarningAddress(write, id, "ontime", address, sizeof(address)),
                                      "invalid value, ", key->text, ", for parameter, ", "ontime");
        }
        else
        {
            ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, state, "parameter, ", key->name,
                                  ", not available", "");
        }
    }

    if (hasOntime && !hasAlert)
        ApiWriteInner_Error(write, API_WRITE_ERR_MISSING_PARAMETER, state,
                              "missing parameter, alert, for parameter, ontime", "", "", "");

    if (!hasAlert && !hasOntime && write->answerCount == 0)
        ApiWriteInner_Error(write, API_WRITE_ERR_MISSING_PARAMETER, state, "missing parameter to set warning device state",
                              "", "", "");

    if (write->answerCount > 0)
    {
        write->status = 400;
        return;
    }

    if (apiWriteWarningIsWritten(write) &&
        (Dc_streq(s_alerts[alert].name, "none") || Dc_streq(s_alerts[alert].name, "select")))
        apiWriteWarningByItem(write, id, alert);
    else
        apiWriteWarningCommand(write, id, alert, apiWriteWarningSeconds(alert, hasOntime, ontime));
}
