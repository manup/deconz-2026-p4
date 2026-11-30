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

/* alert none or select, which a DDF that writes state/alert takes as deCONZ v2's state change does */
static int apiWriteWarningByItem(ApiWrite *write, int alert)
{
    const ModelItem *item = Model_ObjectItem(write->in->state.model, &write->object, "state/alert");
    DeviceTarget target;

    if (!Dc_streq(s_alerts[alert].name, "none") && !Dc_streq(s_alerts[alert].name, "select"))
        return 0;

    if (!item || !Device_IsItemWritten(write->in->state.devices, item))
        return 0;

    target.name = DC_STR("state/alert");
    target.value = Js_StaticString(s_alerts[alert].name, Dc_strnlen(s_alerts[alert].name, 8));
    return ApiWriteInner_SetObjectItems(write, &target, 1, 0) == API_WRITE_ITEM_SET;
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

        if (Dc_streq(key->name, "alert"))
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
            hasOntime = ApiWriteInner_Whole(key, 0, API_WRITE_WARNING_ONTIME_MAX, &ontime);

            if (!hasOntime)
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

    if (!apiWriteWarningByItem(write, alert))
    {
        ApiWriteInner_Command(write, "warning", "options", s_alerts[alert].options);
        ApiWriteInner_Param(write, "duration", Js_Number((double)apiWriteWarningSeconds(alert, hasOntime, ontime)));

        if (write->isFull || write->in->sink->requestLight(write->object.device->ieee, write->object.resource,
                                                             write->commands, write->commandCount) == 0)
        {
            ApiWriteInner_Busy(write, apiWriteWarningAddress(write, id, "alert", address, sizeof(address)));
            return;
        }
    }

    ApiWriteInner_SuccessText(write, apiWriteWarningAddress(write, id, "alert", address, sizeof(address)),
                              DcStr_Bounded(s_alerts[alert].name, 8));
}
