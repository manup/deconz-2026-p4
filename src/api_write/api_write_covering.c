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

#define API_WRITE_COVERING_PERCENT_MAX 100
#define API_WRITE_COVERING_LEVEL_MAX 254    /* a bri or sat taken as a percent of it */

/* a covering's keys, read and checked */
typedef struct ApiWriteCoveringKeys
{
    int hasStop;
    int hasLift;
    int64_t lift;
    int hasOpen;
    int isOpen;
    int hasTilt;
    int64_t tilt;
    const ApiWriteAlert *alert;
} ApiWriteCoveringKeys;

/* each key deCONZ v2's setWindowCoveringState takes, and the item the covering must have for it */
static const struct
{
    const char *key;
    const char *item;
} s_keys[] = {
    { "alert", "state/alert" }, { "bri", "state/bri" },   { "bri_inc", "state/bri" }, { "lift", "state/lift" },
    { "lift_inc", "state/lift" }, { "on", "state/on" },   { "open", "state/open" },   { "sat", "state/sat" },
    { "stop", "state/open" },   { "tilt", "state/tilt" }
};

static const char *apiWriteCoveringItem(const char *key)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_keys) / sizeof(s_keys[0]); i++)
    {
        if (Dc_streq(s_keys[i].key, key))
            return s_keys[i].item;
    }

    return 0;
}

static int apiWriteCoveringIsStop(const JsonKey *key)
{
    return key->value == JSON_KEY_STRING && Dc_streq(key->text, "stop");
}

/* key's value as deCONZ v2 takes it into *out: a percent, a level as a percent of 254, "stop" or a
   step of 0 a stop; 0 when it takes no such value. lift_inc's other steps are Aqara's own. */
static int apiWriteCoveringValue(const JsonKey *key, ApiWriteCoveringKeys *out)
{
    const char *name = key->name;
    int64_t value = 0;

    if (Dc_streq(name, "open") || Dc_streq(name, "on") || Dc_streq(name, "stop"))
    {
        if (key->value != JSON_KEY_BOOL)
            return 0;

        if (Dc_streq(name, "stop"))
        {
            out->hasStop = 1;
        }
        else
        {
            out->hasOpen = 1;
            out->isOpen = (key->number != 0) == Dc_streq(name, "open");
        }

        return 1;
    }

    if ((Dc_streq(name, "lift") || Dc_streq(name, "bri")) && apiWriteCoveringIsStop(key))
    {
        out->hasStop = 1;
        return 1;
    }

    if (Dc_streq(name, "alert"))
    {
        out->alert = ApiWriteInner_Alert(key);
        return out->alert && (Dc_streq(out->alert->name, "none") || Dc_streq(out->alert->name, "select"));
    }

    if (Dc_streq(name, "lift_inc") || Dc_streq(name, "bri_inc"))
    {
        if (!ApiWriteInner_Whole(key, 0, 0, &value))
            return 0;

        out->hasStop = 1;
        return 1;
    }

    if (Dc_streq(name, "lift") || Dc_streq(name, "tilt"))
    {
        if (!ApiWriteInner_Whole(key, 0, API_WRITE_COVERING_PERCENT_MAX, &value))
            return 0;
    }
    else if (!ApiWriteInner_Whole(key, 0, API_WRITE_BRI_MAX, &value))
    {
        return 0;
    }
    else
    {
        value = value * API_WRITE_COVERING_PERCENT_MAX / API_WRITE_COVERING_LEVEL_MAX;
    }

    if (Dc_streq(name, "lift") || Dc_streq(name, "bri"))
    {
        out->hasLift = 1;
        out->lift = value;
    }
    else
    {
        out->hasTilt = 1;
        out->tilt = value;
    }

    return 1;
}

/* every key checked, each fault listed at the state's address, as deCONZ v2's: 1 when none is */
static int apiWriteCoveringKeys(ApiWrite *write, DcStr state, ApiWriteCoveringKeys *out)
{
    const ModelItem *item;
    const JsonKey *key;
    const char *name;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];
        name = apiWriteCoveringItem(key->name);
        item = 0;

        if (name)
            item = Model_ObjectItem(write->in->state.model, &write->object, name);

        if (!item)
            ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, state, "parameter, ", key->name,
                                  ", not available", "");
        else if (!apiWriteCoveringValue(key, out))
            ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE, state, "invalid value, ", key->text,
                                  ", for parameter, ", key->name);
    }

    if (write->answerCount == 0)
        return 1;

    write->status = 400;
    return 0;
}

/* The commands in deCONZ v2's order, one of stop, lift and open, then tilt and alert, and their
   successes at the keys they come to. */
static void apiWriteCoveringCommands(ApiWrite *write, uint16_t id, const ApiWriteCoveringKeys *keys)
{
    char address[API_WRITE_ADDRESS_MAX];

    if (keys->hasStop)
    {
        ApiWriteInner_Command(write, "lift/stop", 0, 0);
        ApiWriteInner_SuccessBool(write, ApiWriteInner_ObjectAddress(write, "/lights/", id, "/state", "stop", address,
                                                                     sizeof(address)), 1);
    }
    else if (keys->hasLift)
    {
        ApiWriteInner_Command(write, "lift", "lift", keys->lift);
        ApiWriteInner_SuccessInt(write, ApiWriteInner_ObjectAddress(write, "/lights/", id, "/state", "lift", address,
                                                                    sizeof(address)), keys->lift);
    }
    else if (keys->hasOpen)
    {
        if (keys->isOpen)
            ApiWriteInner_Command(write, "open", 0, 0);
        else
            ApiWriteInner_Command(write, "close", 0, 0);

        ApiWriteInner_SuccessBool(write, ApiWriteInner_ObjectAddress(write, "/lights/", id, "/state", "open", address,
                                                                     sizeof(address)), keys->isOpen);
    }

    if (keys->hasTilt)
    {
        ApiWriteInner_Command(write, "tilt", "tilt", keys->tilt);
        ApiWriteInner_SuccessInt(write, ApiWriteInner_ObjectAddress(write, "/lights/", id, "/state", "tilt", address,
                                                                    sizeof(address)), keys->tilt);
    }

    if (keys->alert)
    {
        ApiWriteInner_Command(write, "identify", "time", keys->alert->value);
        ApiWriteInner_SuccessText(write, ApiWriteInner_ObjectAddress(write, "/lights/", id, "/state", "alert", address,
                                                                     sizeof(address)),
                                  DcStr_Bounded(keys->alert->name, 16));
    }
}

void ApiWriteCovering_State(ApiWrite *write, uint16_t id, DcStr state)
{
    ApiWriteCoveringKeys keys;
    DeviceRefusal refusal;
    uint32_t i;

    if (!apiWriteCoveringKeys(write, state, &keys))
        return;

    apiWriteCoveringCommands(write, id, &keys);

    if (write->commandCount == 0)
        return;

    if (!write->isFull &&
        write->in->sink->requestCommands(write->object.device->ieee, write->object.resource, write->commands,
                                         write->commandCount, &refusal) != 0)
        return;

    for (i = 0; i < write->answerCount; i++)
        ApiWriteInner_BusyAt(write, i);
}
