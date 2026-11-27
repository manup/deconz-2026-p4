/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "device.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "dc_time.h"
#include "ddf_json.h"
#include "pl.h"
#include "model_uid.h"
#include "rest_devices.h"

#define REST_DEVICES_ENTRY_MAX 128      /* a sub-device's items: the corpus's most is 57 */

/* A sub-device's member: an attr/ item by its name, or a prefix's group of items. */
typedef struct RestEntry
{
    DcStr key;
    DcStr name;                     /* the item's name after its prefix */
    const ModelItem *item;
    int isAttr;
} RestEntry;

/* the attr/ items legacy lifts to the device's top, from its first sub-device that has them */
static const char *const s_top[] = { "lastannounced", "lastseen", "manufacturername", "modelid", "name", "swversion" };

static int restIsTop(DcStr name)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_top) / sizeof(s_top[0]); i++)
    {
        if (DcStr_Equal(name, DcStr_Bounded(s_top[i], 32)))
            return 1;
    }

    return 0;
}

static int restIs(DcStr part, const char *name)
{
    return DcStr_Equal(part, DcStr_Bounded(name, 32));
}

void RestDevices_Route(const RestRoute *route, HttpMethod method, RestDevicesRoute *out)
{
    const DcStr *parts = route->parts;
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    Dc_memset(out, 0, sizeof(*out));

    if (route->partCount == 3)
    {
        out->kind = REST_DEVICES_LIST;
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 5 && restIs(parts[3], "requests"))
    {
        out->kind = REST_DEVICES_REQUEST;
        out->requestId = parts[4];
        out->isMethodKnown = isGet || method == HTTP_METHOD_DELETE;
    }
    else if (route->partCount == 4 && restIs(parts[3], "requests"))
    {
        out->kind = REST_DEVICES_REQUESTS;
        out->isMethodKnown = method == HTTP_METHOD_GET;
    }
    else if (route->partCount == 4)
    {
        out->kind = REST_DEVICES_DEVICE;
        out->device = parts[3];
        out->isMethodKnown = isGet || method == HTTP_METHOD_DELETE;
    }
    else if (route->partCount == 5 && restIs(parts[4], "neighbors"))
    {
        out->kind = REST_DEVICES_NEIGHBORS;
        out->device = parts[3];
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 5 && restIs(parts[4], "position"))
    {
        out->kind = REST_DEVICES_POSITION;
        out->device = parts[3];
        out->isMethodKnown = isGet || method == HTTP_METHOD_PUT;
    }
    else if (route->partCount == 7 && restIs(parts[4], "subdevices") && restIs(parts[6], "commands"))
    {
        out->kind = REST_DEVICES_COMMANDS;
        out->device = parts[3];
        out->subDevice = parts[5];
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;
    }
}

void RestDevices_List(const Model *model, JsonOut *out)
{
    char mac[MODEL_UID_MAC_MAX];
    uint32_t i;

    JsonOut_ArrayBegin(out);

    for (i = 0; model && i < MODEL_DEVICE_MAX; i++)
    {
        if (!model->devices[i].isUsed)
            continue;

        ModelUid_Mac(model->devices[i].ieee, mac);
        JsonOut_String(out, DcStr_Bounded(mac, sizeof(mac)));
    }

    JsonOut_ArrayEnd(out);
}

const ModelDevice *RestDevices_Find(const Model *model, DcStr uniqueId)
{
    char text[MODEL_UID_MAC_MAX];
    uint64_t ieee;

    if (!model || uniqueId.length >= sizeof(text))
        return 0;

    Dc_memcpy(text, uniqueId.text, uniqueId.length);
    text[uniqueId.length] = '\0';

    if (ModelUid_ParseMac(text, &ieee) != DC_OK)
        return 0;

    return Model_DeviceOf(model, ieee);
}

void RestDevices_Position(const ModelDevice *device, JsonOut *out)
{
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("pinned"));
    JsonOut_Bool(out, device->isPinned);

    if (device->isPinned)
    {
        JsonOut_Key(out, DC_STR("x"));
        JsonOut_Int(out, device->pinX);
        JsonOut_Key(out, DC_STR("y"));
        JsonOut_Int(out, device->pinY);
    }

    JsonOut_ObjectEnd(out);
}

/* A whole number within MODEL_KEEP_PIN_MAX; 1 and *value, else 0. */
static int restCoordinate(DdfJson *json, cj_token_ref ref, int32_t *value)
{
    long number;

    if (cj_ref_to_long(&json->ctx, &number, ref) != 1 || number < -MODEL_KEEP_PIN_MAX || number > MODEL_KEEP_PIN_MAX)
        return 0;

    *value = (int32_t)number;
    return 1;
}

int RestDevices_ParsePosition(const char *body, uint32_t length, RestPosition *out, const char **fault)
{
    cj_token tokens[16];
    cj_token_ref pinned;
    cj_token_ref x;
    cj_token_ref y;
    const cj_token *token;
    DcStr word;
    DdfJson json;

    Dc_memset(out, 0, sizeof(*out));
    *fault = 0;

    if (DdfJson_Parse(&json, body, length, tokens, sizeof(tokens) / sizeof(tokens[0])) != DC_OK ||
        !DdfJson_IsObject(&json, 0))
        return 0;

    *fault = "";

    pinned = DdfJson_Member(&json, 0, "pinned");
    x = DdfJson_Member(&json, 0, "x");
    y = DdfJson_Member(&json, 0, "y");
    out->isPinned = 1;

    if (pinned != DDF_JSON_NONE)
    {
        token = &json.ctx.tokens[pinned];
        word = DcStr_Make((const char *)json.ctx.buf + token->pos, token->len);
        *fault = "pinned";

        if (token->type != CJ_TOKEN_PRIMITIVE || (!DcStr_Equal(word, DC_STR("true")) && !DcStr_Equal(word, DC_STR("false"))))
            return 0;

        out->isPinned = DcStr_Equal(word, DC_STR("true"));
        *fault = "";

        if (!out->isPinned)
            return 1;
    }

    if (x == DDF_JSON_NONE && y == DDF_JSON_NONE)
        return 0;

    *fault = "x";

    if (x == DDF_JSON_NONE || !restCoordinate(&json, x, &out->x))
        return 0;

    *fault = "y";

    if (y == DDF_JSON_NONE || !restCoordinate(&json, y, &out->y))
        return 0;

    *fault = "";
    return 1;
}

/* A neighbour record's fields in words; their codes are R23.1 Table 2-127's. */
static const char *const s_neighborTypes[] = { "coordinator", "router", "end device", "unknown" };
static const char *const s_relationships[] = { "parent", "child", "sibling", "none", "previous child" };

static void restNeighbor(const ModelNeighbor *entry, JsonOut *out)
{
    char mac[MODEL_UID_MAC_MAX];
    char nwk[8];
    const char *word;
    U_SStream ss;

    /* the keys in legacy's order, as JsonOut takes them */
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("lqi"));
    JsonOut_Int(out, entry->lqi);
    JsonOut_Key(out, DC_STR("nwk"));
    U_sstream_init(&ss, nwk, sizeof(nwk));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, entry->networkAddress, 4, 0);
    JsonOut_String(out, DcStr_Make(nwk, U_sstream_pos(&ss)));
    JsonOut_Key(out, DC_STR("relationship"));
    word = "none";

    if (entry->relationship < sizeof(s_relationships) / sizeof(s_relationships[0]))
        word = s_relationships[entry->relationship];

    JsonOut_String(out, DcStr_Bounded(word, 16));
    JsonOut_Key(out, DC_STR("rxonwhenidle"));

    if (entry->rxOnWhenIdle <= 1)
        JsonOut_Bool(out, entry->rxOnWhenIdle == 1);
    else
        JsonOut_Null(out);

    JsonOut_Key(out, DC_STR("type"));
    word = s_neighborTypes[entry->deviceType & 0x03];
    JsonOut_String(out, DcStr_Bounded(word, 16));
    JsonOut_Key(out, DC_STR("uniqueid"));

    /* a neighbour whose IEEE address its owner never learnt */
    if (entry->ieee == 0 || entry->ieee == 0xffffffffffffffffu)
        JsonOut_Null(out);
    else
    {
        ModelUid_Mac(entry->ieee, mac);
        JsonOut_String(out, DcStr_Bounded(mac, sizeof(mac)));
    }

    JsonOut_ObjectEnd(out);
}

int RestDevices_Neighbors(const Model *model, DcStr uniqueId, JsonOut *out)
{
    const ModelDevice *device = RestDevices_Find(model, uniqueId);
    const ModelNeighbors *neighbors;
    char text[DC_TIME_TEXT_LENGTH + 2];
    char mac[MODEL_UID_MAC_MAX];
    uint64_t readAtMs = 0;
    uint64_t ieee = 0;
    uint32_t owner;
    uint32_t i;

    if (!model)
        return 0;

    neighbors = &model->neighbors;
    owner = MODEL_NEIGHBOR_COORDINATOR;

    if (device)
        owner = Model_IndexOf(model, device);
    else if (uniqueId.length >= sizeof(mac) || uniqueId.length == 0)
        return 0;
    else
    {
        Dc_memcpy(mac, uniqueId.text, uniqueId.length);
        mac[uniqueId.length] = '\0';

        if (ModelUid_ParseMac(mac, &ieee) != DC_OK || model->coordinator == 0 || ieee != model->coordinator)
            return 0;
    }

    for (i = 0; i < neighbors->count; i++)
    {
        if (neighbors->entries[i].owner == owner)
        {
            readAtMs = neighbors->entries[i].readAtMs;
            break;
        }
    }

    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("lastread"));

    if (readAtMs == 0)
        JsonOut_Null(out);
    else
    {
        DcTime_UtcText(readAtMs, text);
        text[DC_TIME_TEXT_LENGTH] = 'Z';
        JsonOut_String(out, DcStr_Make(text, DC_TIME_TEXT_LENGTH + 1));
    }

    JsonOut_Key(out, DC_STR("neighbors"));
    JsonOut_ArrayBegin(out);

    for (i = 0; i < neighbors->count; i++)
    {
        if (neighbors->entries[i].owner == owner)
            restNeighbor(&neighbors->entries[i], out);
    }

    JsonOut_ArrayEnd(out);
    JsonOut_ObjectEnd(out);
    return 1;
}

/* An item's value as its QVariant is written: null while it was never set. */
static void restValue(const ModelItem *item, JsonOut *out)
{
    char time[32];

    if (!item->isSet)
        JsonOut_Null(out);
    else if (item->type == MODEL_ITEM_BOOL)
        JsonOut_Bool(out, item->number != 0);
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        JsonOut_Int(out, item->number);
    else if (item->type == MODEL_ITEM_REAL)
        JsonOut_Double(out, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        JsonOut_String(out, DC_TEXT_GET(item->text));
    else if (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)
        JsonOut_String(out, DcStr_Make(time, ModelItem_Text(item, time, sizeof(time))));
    else
        JsonOut_Null(out);
}

/* lastupdated: when it was last heard, as the wall clock had it, its row's time when it was
   read back from zll.db, "" when never */
static void restLastUpdated(const ModelItem *item, uint32_t nowMs, uint64_t wallMs, JsonOut *out)
{
    char text[DC_TIME_TEXT_LENGTH + 2];
    uint32_t ago = nowMs - item->heardAtMs;
    uint64_t atMs = wallMs - ago;

    if (item->isRestored && item->storedAtS > 0)
        atMs = (uint64_t)item->storedAtS * 1000u;

    if (!item->isHeard || wallMs == 0 || (!item->isRestored && ago > wallMs))
    {
        JsonOut_String(out, DC_STR(""));
        return;
    }

    DcTime_UtcText(atMs, text);
    text[DC_TIME_TEXT_LENGTH] = 'Z';
    JsonOut_String(out, DcStr_Make(text, DC_TIME_TEXT_LENGTH + 1));
}

static void restSort(RestEntry *entries, uint32_t count, int byName)
{
    RestEntry entry;
    uint32_t i;
    uint32_t j;

    for (i = 1; i < count; i++)
    {
        entry = entries[i];

        for (j = i; j > 0; j--)
        {
            DcStr a = entries[j - 1].key;
            DcStr b = entry.key;

            if (byName)
            {
                a = entries[j - 1].name;
                b = entry.name;
            }

            if (JsonOut_KeyCompare(a, b) <= 0)
                break;

            entries[j] = entries[j - 1];
        }

        entries[j] = entry;
    }
}

/* One sub-device's map: its attr/ items by name, the model's uniqueid and type for
   theirs; every other prefix an object of its items. */
static void restSubDevice(const Model *model, const ModelDevice *device, const ModelResource *resource,
                          uint32_t nowMs, uint64_t wallMs, JsonOut *out)
{
    RestEntry entries[REST_DEVICES_ENTRY_MAX];
    RestEntry group[REST_DEVICES_ENTRY_MAX];
    char uniqueId[MODEL_UID_MAX];
    const ModelItem *item;
    DcStr name;
    uint32_t count = 0;
    uint32_t groupCount;
    uint32_t slash;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < resource->itemCount && count < REST_DEVICES_ENTRY_MAX; i++)
    {
        item = &model->items[resource->firstItem + i];
        name = DcAtoms_Text(model->atoms, item->def->name);

        if (!item->isPublic)
            continue;

        for (slash = 0, j = 0; j < name.length; j++)
        {
            if (name.text[j] == '/' && slash == 0)
                slash = j;
            else if (name.text[j] == '/')
                slash = name.length;
        }

        /* two parts alone, as legacy splits the suffix */
        if (slash == 0 || slash >= name.length - 1)
            continue;

        entries[count].key = DcStr_Make(name.text, slash);
        entries[count].name = DcStr_Make(name.text + slash + 1, name.length - slash - 1);
        entries[count].item = Model_Value(model, item);
        entries[count].isAttr = DcStr_Equal(entries[count].key, DC_STR("attr"));

        if (entries[count].isAttr)
            entries[count].key = entries[count].name;

        if (DcStr_Equal(name, DC_STR("attr/id")) || DcStr_Equal(name, DC_STR("state/lastupdated")) ||
            (entries[count].isAttr && restIsTop(entries[count].name)))
            continue;

        count++;
    }

    restSort(entries, count, 0);
    ModelUid_SubDevice(device->ieee, resource->endpoint, resource->hasCluster, resource->cluster, uniqueId);
    JsonOut_ObjectBegin(out);

    for (i = 0; i < count; i = j)
    {
        JsonOut_Key(out, entries[i].key);

        if (entries[i].isAttr)
        {
            if (DcStr_Equal(entries[i].name, DC_STR("uniqueid")))
                JsonOut_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
            else if (DcStr_Equal(entries[i].name, DC_STR("type")))
                JsonOut_String(out, DcAtoms_Text(model->atoms, resource->type));
            else
                restValue(entries[i].item, out);

            j = i + 1;
            continue;
        }

        /* the prefix's items, by name */
        for (j = i, groupCount = 0; j < count && !entries[j].isAttr && DcStr_Equal(entries[j].key, entries[i].key); j++)
            group[groupCount++] = entries[j];

        restSort(group, groupCount, 1);
        JsonOut_ObjectBegin(out);

        for (slash = 0; slash < groupCount; slash++)
        {
            JsonOut_Key(out, group[slash].name);
            JsonOut_ObjectBegin(out);
            JsonOut_Key(out, DC_STR("lastupdated"));
            restLastUpdated(group[slash].item, nowMs, wallMs, out);
            JsonOut_Key(out, DC_STR("value"));
            restValue(group[slash].item, out);
            JsonOut_ObjectEnd(out);
        }

        JsonOut_ObjectEnd(out);
    }

    JsonOut_ObjectEnd(out);
}

/* the top's attr/ item of name: the first sub-device's that has it */
static const ModelItem *restTopItem(const Model *model, const ModelDevice *device, const char *name)
{
    const ModelItem *item = 0;
    uint32_t r;

    for (r = 0; !item && r < device->resourceCount; r++)
        item = Model_ItemOf(model, device, r, name);

    return Model_Value(model, item);
}

/* The top's keys, in a QMap's order as legacy's: of the device's own resource, of its first
   sub-device that has the item (as legacy's toString of it), or its sub-devices. */
typedef enum RestTopFrom
{
    REST_TOP_OWN = 0,
    REST_TOP_SUB = 1,
    REST_TOP_SUBDEVICES = 2
} RestTopFrom;

typedef struct RestTop
{
    const char *key;
    const char *item;
    uint8_t from;                   /* RestTopFrom */
} RestTop;

static const RestTop s_deviceTop[] = {
    { "ddf_policy", "attr/ddf_policy", REST_TOP_OWN },
    { "lastannounced", "attr/lastannounced", REST_TOP_SUB },
    { "lastseen", "attr/lastseen", REST_TOP_SUB },
    { "manufacturername", "attr/manufacturername", REST_TOP_OWN },
    { "modelid", "attr/modelid", REST_TOP_OWN },
    { "name", "attr/name", REST_TOP_SUB },
    { "subdevices", 0, REST_TOP_SUBDEVICES },
    { "swversion", "attr/swversion", REST_TOP_SUB },
    { "uniqueid", "attr/uniqueid", REST_TOP_OWN },
};

int RestDevices_Device(const Model *model, const ModelDevice *device, uint32_t nowMs, uint64_t wallMs, JsonOut *out)
{
    const ModelItem *item;
    uint32_t i;
    uint32_t r;

    if (!device)
        return 0;

    JsonOut_ObjectBegin(out);

    for (i = 0; i < sizeof(s_deviceTop) / sizeof(s_deviceTop[0]); i++)
    {
        if (s_deviceTop[i].from == REST_TOP_SUBDEVICES)
        {
            JsonOut_Key(out, DcStr_Bounded(s_deviceTop[i].key, 32));
            JsonOut_ArrayBegin(out);

            for (r = 0; r < device->resourceCount; r++)
                restSubDevice(model, device, &model->resources[device->firstResource + r], nowMs, wallMs, out);

            JsonOut_ArrayEnd(out);
            continue;
        }

        /* the device's own: one it has no text of is left out, as when none of legacy's sub-devices has it */
        if (s_deviceTop[i].from == REST_TOP_OWN)
        {
            item = Model_DeviceItemOf(model, device, s_deviceTop[i].item);

            if (item && item->isSet && item->type == MODEL_ITEM_STRING && DC_TEXT_GET(item->text).length > 0)
            {
                JsonOut_Key(out, DcStr_Bounded(s_deviceTop[i].key, 32));
                JsonOut_String(out, DC_TEXT_GET(item->text));
            }

            continue;
        }

        item = restTopItem(model, device, s_deviceTop[i].item);

        if (!item || !item->isPublic)
            continue;

        /* as legacy's toString of the item: "" when it has none */
        JsonOut_Key(out, DcStr_Bounded(s_deviceTop[i].key, 32));

        if (item->isSet && (item->type == MODEL_ITEM_STRING ||
                            (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)))
            restValue(item, out);
        else
            JsonOut_String(out, DC_STR(""));
    }

    JsonOut_ObjectEnd(out);
    return 1;
}

int RestDevices_SubDevice(const Model *model, const ModelDevice *device, DcStr subDevice, uint32_t *index)
{
    const ModelResource *resource;
    char uniqueId[MODEL_UID_MAX];
    uint32_t r;

    for (r = 0; device && r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];
        ModelUid_SubDevice(device->ieee, resource->endpoint, resource->hasCluster, resource->cluster,
                           uniqueId);

        if (DcStr_Equal(DcStr_Bounded(uniqueId, sizeof(uniqueId)), subDevice))
        {
            *index = r;
            return 1;
        }
    }

    return 0;
}

/* a DDF value as JSON */
static void restDdfValue(const DdfValue *value, JsonOut *out)
{
    if (value->kind == DDF_VALUE_BOOL)
        JsonOut_Bool(out, value->number != 0);
    else if (value->kind == DDF_VALUE_NUMBER)
        JsonOut_Int(out, value->number);
    else if (value->kind == DDF_VALUE_STRING)
        JsonOut_String(out, DcStr_Bounded(value->text, 0xffffu));
    else
        JsonOut_Null(out);
}

static void restCommand(const Devices *devices, const DdfSubDevice *sub, const DdfCommand *command, JsonOut *out)
{
    const Model *model = devices->model;
    const DdfCommand *entry = 0;
    const DdfParam *param;
    uint32_t order[DDF_COMMAND_PARAM_MAX];
    uint32_t i;
    uint32_t j;
    uint32_t k;

    for (i = 0; i < sub->commandCount && !entry; i++)
    {
        if (sub->commands[i].name == command->name)
            entry = &sub->commands[i];
    }

    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("description"));

    if (command->description)
        JsonOut_String(out, DcStr_Bounded(command->description, 0xffffu));
    else
        JsonOut_String(out, DC_STR(""));

    JsonOut_Key(out, DC_STR("from"));

    if (!entry)
        JsonOut_String(out, DC_STR("generic"));
    else if (devices->generic && DdfGeneric_Command(devices->generic, command->name))
        JsonOut_String(out, DC_STR("ddf"));
    else
        JsonOut_String(out, DC_STR("own"));

    /* its parameters by name, in a QMap's order */
    for (i = 0; i < command->paramCount; i++)
    {
        for (j = i; j > 0 && JsonOut_KeyCompare(DcAtoms_Text(model->atoms, command->params[order[j - 1]].name),
                                                DcAtoms_Text(model->atoms, command->params[i].name)) > 0; j--)
            order[j] = order[j - 1];

        order[j] = i;
    }

    JsonOut_Key(out, DC_STR("params"));
    JsonOut_ObjectBegin(out);

    for (k = 0; k < command->paramCount; k++)
    {
        param = &command->params[order[k]];
        JsonOut_Key(out, DcAtoms_Text(model->atoms, param->name));
        JsonOut_ObjectBegin(out);
        JsonOut_Key(out, DC_STR("datatype"));
        JsonOut_String(out, DcAtoms_Text(model->atoms, param->datatype));

        if (param->defaultValue.kind != DDF_VALUE_NONE)
        {
            JsonOut_Key(out, DC_STR("default"));
            restDdfValue(&param->defaultValue, out);
        }

        if (param->hasRange)
        {
            JsonOut_Key(out, DC_STR("range"));
            JsonOut_ArrayBegin(out);
            JsonOut_Int(out, param->rangeMin);
            JsonOut_Int(out, param->rangeMax);
            JsonOut_ArrayEnd(out);
        }

        JsonOut_ObjectEnd(out);
    }

    JsonOut_ObjectEnd(out);
    JsonOut_Key(out, DC_STR("targets"));
    JsonOut_ArrayBegin(out);

    for (i = 0; i < command->targetCount; i++)
        JsonOut_String(out, DcAtoms_Text(model->atoms, command->targets[i].item));

    JsonOut_ArrayEnd(out);
    JsonOut_ObjectEnd(out);
}

void RestDevices_Commands(const Devices *devices, const ModelDevice *device, uint32_t resource, JsonOut *out)
{
    const Model *model = devices->model;
    DdfCommand command;
    DcAtom names[DDF_GENERIC_COMMAND_MAX];
    uint32_t order[DDF_GENERIC_COMMAND_MAX];
    const DdfSubDevice *sub = Device_SubDeviceOf(devices, &model->resources[device->firstResource + resource]);
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;

    /* every command offered, by name in a QMap's order */
    while (count < DDF_GENERIC_COMMAND_MAX && Device_CommandAt(devices, device, resource, count, &command))
    {
        names[count] = command.name;

        for (j = count; j > 0 && JsonOut_KeyCompare(DcAtoms_Text(model->atoms, names[order[j - 1]]),
                                                    DcAtoms_Text(model->atoms, command.name)) > 0; j--)
            order[j] = order[j - 1];

        order[j] = count;
        count++;
    }

    JsonOut_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        if (!Device_CommandAt(devices, device, resource, order[i], &command))
            continue;

        JsonOut_Key(out, DcAtoms_Text(model->atoms, command.name));
        restCommand(devices, sub, &command, out);
    }

    JsonOut_ObjectEnd(out);
}

static DcStr restState(const StateChange *change)
{
    if (change->state == STATE_CHANGE_WRITING || change->state == STATE_CHANGE_SENDING)
        return DC_STR("sending");

    if (change->state == STATE_CHANGE_READING)
        return DC_STR("reading");

    if (change->state == STATE_CHANGE_SYNC)
        return DC_STR("verifying");

    return DC_STR("queued");
}

/* Each target's item, the value it is to have and whether the device was heard at it. */
static void restTargets(const Model *model, const DeviceRequest *request, JsonOut *out)
{
    const StateChangeTarget *target;
    uint32_t t;

    JsonOut_ArrayBegin(out);

    for (t = 0; t < request->count; t++)
    {
        target = &request->change.targets[t];
        JsonOut_ObjectBegin(out);
        JsonOut_Key(out, DC_STR("item"));
        JsonOut_String(out, DcAtoms_Text(model->atoms, request->targets[t].def->name));
        JsonOut_Key(out, DC_STR("value"));
        restValue(&request->targets[t], out);
        JsonOut_Key(out, DC_STR("verified"));

        if (target->verified == STATE_CHANGE_SYNCED)
            JsonOut_String(out, DC_STR("synced"));
        else if (target->verified == STATE_CHANGE_NOT_SYNCED)
            JsonOut_String(out, DC_STR("not synced"));
        else
            JsonOut_String(out, DC_STR("unknown"));

        JsonOut_ObjectEnd(out);
    }

    JsonOut_ArrayEnd(out);
}

void RestDevices_Request(const Model *model, const DeviceRequest *request, JsonOut *out)
{
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("id"));
    JsonOut_UInt(out, request->id);
    JsonOut_Key(out, DC_STR("state"));
    JsonOut_String(out, restState(&request->change));
    JsonOut_Key(out, DC_STR("targets"));
    restTargets(model, request, out);
    JsonOut_ObjectEnd(out);
}

/* a change's result by its StateChangeResult */
static const char *const s_results[] = {"open", "finished", "failed", "refused", "cancelled", "replaced", "gone"};

void RestDevices_Handled(const Model *model, const ModelDevice *device, const DeviceRequest *request, JsonOut *out)
{
    const ModelResource *resource;
    char uniqueId[MODEL_UID_MAX];

    /* legacy's key order, as an event's: e, id, r, … t, …, uniqueid */
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("e"));
    JsonOut_String(out, DC_STR("handled"));
    JsonOut_Key(out, DC_STR("id"));
    JsonOut_UInt(out, request->id);
    JsonOut_Key(out, DC_STR("r"));
    JsonOut_String(out, DC_STR("requests"));
    JsonOut_Key(out, DC_STR("result"));

    if ((uint32_t)request->change.result < sizeof(s_results) / sizeof(s_results[0]))
        JsonOut_String(out, DcStr_Bounded(s_results[request->change.result], 16));
    else
        JsonOut_String(out, DC_STR("unknown"));

    JsonOut_Key(out, DC_STR("t"));
    JsonOut_String(out, DC_STR("event"));
    JsonOut_Key(out, DC_STR("targets"));
    restTargets(model, request, out);

    if (device && request->resource < device->resourceCount)
    {
        resource = &model->resources[device->firstResource + request->resource];
        ModelUid_SubDevice(device->ieee, resource->endpoint, resource->hasCluster, resource->cluster,
                           uniqueId);
        JsonOut_Key(out, DC_STR("uniqueid"));
        JsonOut_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
    }

    JsonOut_ObjectEnd(out);
}

/* A JSON value as a parameter's: a string into the struct's text, a bool, a number. */
static int restJsonValue(DdfJson *json, cj_token_ref ref, RestCommands *out, JsValue *value)
{
    const cj_token *token = &json->ctx.tokens[ref];
    char number[48];
    uint32_t used = 0;
    double parsed;

    if (DdfJson_IsString(json, ref))
    {
        if (!DdfJson_String(json, ref, out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed))
            return 0;

        *value = Js_StaticString(out->text + out->textUsed,
                                 Dc_strnlen(out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed));
        out->textUsed += value->length + 1;
        return 1;
    }

    if (token->type != CJ_TOKEN_PRIMITIVE || token->len == 0 || token->len >= sizeof(number))
        return 0;

    if (json->ctx.buf[token->pos] == 't' || json->ctx.buf[token->pos] == 'f')
    {
        *value = Js_Bool(json->ctx.buf[token->pos] == 't');
        return 1;
    }

    Dc_memcpy(number, json->ctx.buf + token->pos, token->len);
    number[token->len] = '\0';

    if (Pl_ParseDecimal(number, token->len, &parsed, &used) != DC_OK || used != token->len)
        return 0;

    *value = Js_Number(parsed);
    return 1;
}

DcStatus RestDevices_ParseCommands(const char *body, uint32_t length, RestCommands *out, uint32_t *bad)
{
    DeviceCommandIn *command;
    cj_token_ref element;
    cj_token_ref field;
    cj_size at;
    cj_size name;
    DdfJson json;
    uint32_t count;
    uint32_t i;

    Dc_memset(out->commands, 0, sizeof(out->commands));
    out->count = 0;
    out->paramCount = 0;
    out->textUsed = 0;
    *bad = 0xffffffffu;

    if (DdfJson_Parse(&json, body, length, out->tokens, REST_COMMANDS_TOKENS_MAX) != DC_OK ||
        !DdfJson_IsArray(&json, 0))
        return DC_ERR_INVALID;

    count = DdfJson_Count(&json, 0);

    if (count > DEVICE_REQUEST_COMMAND_MAX)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < count; i++)
    {
        *bad = i;
        element = DdfJson_Element(&json, 0, i);
        command = &out->commands[i];
        field = DDF_JSON_NONE;

        if (DdfJson_IsObject(&json, element))
            field = DdfJson_Member(&json, element, "command");

        if (field == DDF_JSON_NONE ||
            !DdfJson_String(&json, field, out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed))
            return DC_ERR_INVALID;

        command->name = out->text + out->textUsed;
        out->textUsed += Dc_strnlen(command->name, REST_COMMANDS_TEXT_MAX) + 1;
        command->params = &out->params[out->paramCount];
        field = DdfJson_Member(&json, element, "params");

        if (field != DDF_JSON_NONE && !DdfJson_IsObject(&json, field))
            return DC_ERR_INVALID;

        /* each parameter a member of params: its name, then its value */
        for (at = field + 1; field != DDF_JSON_NONE && at + 2 < json.ctx.tokens_pos; at++)
        {
            if (json.ctx.tokens[at].parent != field || json.ctx.tokens[at + 1].type != CJ_TOKEN_NAME_SEP)
                continue;

            name = at;

            if (out->paramCount == DEVICE_REQUEST_COMMAND_MAX * DDF_COMMAND_PARAM_MAX ||
                !DdfJson_String(&json, name, out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed))
                return DC_ERR_NO_SPACE;

            out->params[out->paramCount].name = out->text + out->textUsed;
            out->textUsed += Dc_strnlen(out->params[out->paramCount].name, REST_COMMANDS_TEXT_MAX) + 1;

            if (!restJsonValue(&json, name + 2, out, &out->params[out->paramCount].value))
                return DC_ERR_INVALID;

            out->paramCount++;
            command->paramCount++;
            at = name + 2;
        }
    }

    out->count = count;
    *bad = 0xffffffffu;
    return DC_OK;
}
