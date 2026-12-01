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
#include "json_parse.h"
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

void RestDevices_Route(const RestRoute *route, HttpMethod method, RestDevicesRoute *out)
{
    const DcStr *parts = route->path.parts;
    int isGet = Http_IsGet(method);

    Dc_memset(out, 0, sizeof(*out));

    if (route->path.partCount == 0)
    {
        out->kind = REST_DEVICES_LIST;
        out->isMethodKnown = isGet;
    }
    else if (route->path.partCount == 2 && DcStr_EqualText(parts[0], "requests"))
    {
        out->kind = REST_DEVICES_REQUEST;
        out->requestId = parts[1];
        out->isMethodKnown = isGet || method == HTTP_METHOD_DELETE;
    }
    else if (route->path.partCount == 1 && DcStr_EqualText(parts[0], "requests"))
    {
        out->kind = REST_DEVICES_REQUESTS;
        out->isMethodKnown = method == HTTP_METHOD_GET;
    }
    else if (route->path.partCount == 1)
    {
        out->kind = REST_DEVICES_DEVICE;
        out->device = parts[0];
        out->isMethodKnown = isGet || method == HTTP_METHOD_DELETE;
    }
    else if (route->path.partCount == 2 && DcStr_EqualText(parts[1], "neighbors"))
    {
        out->kind = REST_DEVICES_NEIGHBORS;
        out->device = parts[0];
        out->isMethodKnown = isGet;
    }
    else if (route->path.partCount == 2 && DcStr_EqualText(parts[1], "position"))
    {
        out->kind = REST_DEVICES_POSITION;
        out->device = parts[0];
        out->isMethodKnown = isGet || method == HTTP_METHOD_PUT;
    }
    else if (route->path.partCount == 2 && DcStr_EqualText(parts[1], "introspect"))
    {
        out->kind = REST_DEVICES_INTROSPECT;
        out->device = parts[0];
        out->isMethodKnown = method == HTTP_METHOD_GET;
    }
    else if (route->path.partCount >= 3 && DcStr_EqualText(parts[route->path.partCount - 1], "introspect"))
    {
        /* the item's name the parts between, the address's own text */
        out->kind = REST_DEVICES_ITEM_INTROSPECT;
        out->device = parts[0];
        out->item = DcStr_Make(parts[1].text, (uint32_t)(parts[route->path.partCount - 2].text +
                                                          parts[route->path.partCount - 2].length - parts[1].text));
        out->isMethodKnown = method == HTTP_METHOD_GET;
    }
    else if (route->path.partCount == 4 && DcStr_EqualText(parts[1], "subdevices") &&
             DcStr_EqualText(parts[3], "commands"))
    {
        out->kind = REST_DEVICES_COMMANDS;
        out->device = parts[0];
        out->subDevice = parts[2];
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;
    }
}

void RestDevices_List(const Model *model, JsonWrite *out)
{
    char mac[MODEL_UID_MAC_MAX];
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; model && i < MODEL_DEVICE_MAX; i++)
    {
        if (!model->devices[i].isUsed)
            continue;

        ModelUid_Mac(model->devices[i].ieee, mac);
        JsonWrite_String(out, DcStr_Bounded(mac, sizeof(mac)));
    }

    JsonWrite_ArrayEnd(out);
}

const ModelDevice *RestDevices_Find(const Model *model, DcStr uniqueId)
{
    uint64_t ieee;

    if (!model || ModelUid_DeviceOf(uniqueId, &ieee) != DC_OK)
        return 0;

    return Model_DeviceOf(model, ieee);
}

uint64_t RestDevices_Placeable(const Model *model, DcStr uniqueId)
{
    const ModelDevice *device = RestDevices_Find(model, uniqueId);
    uint64_t ieee;

    if (device)
        return device->ieee;

    if (!model || ModelUid_DeviceOf(uniqueId, &ieee) != DC_OK || ieee != model->coordinator)
        return 0;

    return ieee;
}

void RestDevices_Position(const Model *model, uint64_t ieee, JsonWrite *out)
{
    const ModelDevice *device = Model_DeviceOf(model, ieee);
    int isPinned = ieee != 0 && model->coordinatorPinned == ieee;
    int32_t x = model->coordinatorPinX;
    int32_t y = model->coordinatorPinY;

    if (device)
    {
        isPinned = device->isPinned;
        x = device->pinX;
        y = device->pinY;
    }

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("pinned"));
    JsonWrite_Bool(out, isPinned);

    if (isPinned)
    {
        JsonWrite_Key(out, DC_STR("x"));
        JsonWrite_Int(out, x);
        JsonWrite_Key(out, DC_STR("y"));
        JsonWrite_Int(out, y);
    }

    JsonWrite_ObjectEnd(out);
}

/* A whole number within MODEL_KEEP_PIN_MAX; 1 and *value, else 0. */
static int restCoordinate(JsonParse *json, JsonParseRef ref, int32_t *value)
{
    long number;

    if (!JsonParse_Long(json, ref, &number) || number < -MODEL_KEEP_PIN_MAX || number > MODEL_KEEP_PIN_MAX)
        return 0;

    *value = (int32_t)number;
    return 1;
}

int RestDevices_ParsePosition(DcStr body, RestDevicesPosition *out, const char **fault)
{
    JsonParseToken tokens[16];
    JsonParseRef pinned;
    JsonParseRef x;
    JsonParseRef y;
    JsonParse json;

    Dc_memset(out, 0, sizeof(*out));
    *fault = 0;

    if (JsonParse_Document(&json, body.text, body.length, tokens, sizeof(tokens) / sizeof(tokens[0])) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
        return 0;

    *fault = "";

    pinned = JsonParse_Member(&json, 0, "pinned");
    x = JsonParse_Member(&json, 0, "x");
    y = JsonParse_Member(&json, 0, "y");
    out->isPinned = 1;

    if (pinned != JSON_PARSE_NONE)
    {
        *fault = "pinned";

        if (!JsonParse_Bool(&json, pinned, &out->isPinned))
            return 0;

        *fault = "";

        if (!out->isPinned)
            return 1;
    }

    /* a place is both: one without the other is missing */
    if (x == JSON_PARSE_NONE || y == JSON_PARSE_NONE)
        return 0;

    *fault = "x";

    if (!restCoordinate(&json, x, &out->x))
        return 0;

    *fault = "y";

    if (!restCoordinate(&json, y, &out->y))
        return 0;

    *fault = "";
    return 1;
}

/* A neighbour record's fields in words; their codes are R23.1 Table 2-127's. */
static const char *const s_neighborTypes[] = { "coordinator", "router", "end device", "unknown" };
static const char *const s_relationships[] = { "parent", "child", "sibling", "none", "previous child" };

static void restNeighbor(const ModelNeighbor *entry, JsonWrite *out)
{
    char mac[MODEL_UID_MAC_MAX];
    char nwk[8];
    const char *word;
    U_SStream ss;

    /* the keys in legacy's order, as JsonWrite takes them */
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("lqi"));
    JsonWrite_Int(out, entry->lqi);
    JsonWrite_Key(out, DC_STR("nwk"));
    U_sstream_init(&ss, nwk, sizeof(nwk));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, entry->networkAddress, 4, 0);
    JsonWrite_String(out, DcStr_Make(nwk, U_sstream_pos(&ss)));
    JsonWrite_Key(out, DC_STR("relationship"));
    word = "none";

    if (entry->relationship < sizeof(s_relationships) / sizeof(s_relationships[0]))
        word = s_relationships[entry->relationship];

    JsonWrite_String(out, DcStr_Bounded(word, 16));
    JsonWrite_Key(out, DC_STR("rxonwhenidle"));

    if (entry->rxOnWhenIdle <= 1)
        JsonWrite_Bool(out, entry->rxOnWhenIdle == 1);
    else
        JsonWrite_Null(out);

    JsonWrite_Key(out, DC_STR("type"));
    word = s_neighborTypes[entry->deviceType & 0x03];
    JsonWrite_String(out, DcStr_Bounded(word, 16));
    JsonWrite_Key(out, DC_STR("uniqueid"));

    /* a neighbour whose IEEE address its owner never learnt */
    if (entry->ieee == 0 || entry->ieee == 0xffffffffffffffffu)
    {
        JsonWrite_Null(out);
    }
    else
    {
        ModelUid_Mac(entry->ieee, mac);
        JsonWrite_String(out, DcStr_Bounded(mac, sizeof(mac)));
    }

    JsonWrite_ObjectEnd(out);
}

int RestDevices_Neighbors(const Model *model, DcStr uniqueId, JsonWrite *out)
{
    const ModelDevice *device = RestDevices_Find(model, uniqueId);
    const ModelNeighbors *neighbors;
    char text[DC_TIME_TEXT_LENGTH + 2];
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
    else if (ModelUid_DeviceOf(uniqueId, &ieee) != DC_OK || model->coordinator == 0 || ieee != model->coordinator)
        return 0;

    for (i = 0; i < neighbors->count; i++)
    {
        if (neighbors->entries[i].owner == owner)
        {
            readAtMs = neighbors->entries[i].readAtMs;
            break;
        }
    }

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("lastread"));

    if (readAtMs == 0)
    {
        JsonWrite_Null(out);
    }
    else
    {
        DcTime_UtcText(readAtMs, text);
        text[DC_TIME_TEXT_LENGTH] = 'Z';
        JsonWrite_String(out, DcStr_Make(text, DC_TIME_TEXT_LENGTH + 1));
    }

    JsonWrite_Key(out, DC_STR("neighbors"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < neighbors->count; i++)
    {
        if (neighbors->entries[i].owner == owner)
            restNeighbor(&neighbors->entries[i], out);
    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_ObjectEnd(out);
    return 1;
}

/* An item's value as its QVariant is written: null while it was never set. */
static void restItemValue(const ModelItem *item, JsonWrite *out)
{
    char time[32];

    if (!item->isSet)
        JsonWrite_Null(out);
    else if (item->type == MODEL_ITEM_BOOL)
        JsonWrite_Bool(out, item->number != 0);
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        JsonWrite_Int(out, item->number);
    else if (item->type == MODEL_ITEM_REAL)
        JsonWrite_Double(out, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        JsonWrite_String(out, DC_TEXT_GET(item->text));
    else if (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)
        JsonWrite_String(out, DcStr_Make(time, ModelItem_Text(item, time, sizeof(time))));
    else
        JsonWrite_Null(out);
}

/* lastupdated: when it was last heard, as the wall clock had it, its row's time when it was
   read back from zll.db, "" when never */
static void restLastUpdated(const ModelItem *item, uint32_t nowMs, uint64_t wallMs, JsonWrite *out)
{
    char text[DC_TIME_TEXT_LENGTH + 2];
    uint32_t ago = nowMs - item->heardAtMs;
    uint64_t atMs = wallMs - ago;

    if (item->isRestored && item->storedAtS > 0)
        atMs = (uint64_t)item->storedAtS * 1000u;

    if (!item->isHeard || wallMs == 0 || (!item->isRestored && ago > wallMs))
    {
        JsonWrite_String(out, DC_STR(""));
        return;
    }

    DcTime_UtcText(atMs, text);
    text[DC_TIME_TEXT_LENGTH] = 'Z';
    JsonWrite_String(out, DcStr_Make(text, DC_TIME_TEXT_LENGTH + 1));
}

static void restSortEntries(RestEntry *entries, uint32_t count, int byName)
{
    RestEntry entry;
    DcStr a;
    DcStr b;
    uint32_t i;
    uint32_t j;

    for (i = 1; i < count; i++)
    {
        entry = entries[i];

        for (j = i; j > 0; j--)
        {
            a = entries[j - 1].key;
            b = entry.key;

            if (byName)
            {
                a = entries[j - 1].name;
                b = entry.name;
            }

            if (JsonWrite_KeyCompare(a, b) <= 0)
                break;

            entries[j] = entries[j - 1];
        }

        entries[j] = entry;
    }
}

/* One sub-device's map: its attr/ items by name, the model's uniqueid and type for
   theirs; every other prefix an object of its items. */
static void restSubDevice(const Model *model, const ModelDevice *device, const ModelResource *resource,
                          uint32_t nowMs, uint64_t wallMs, JsonWrite *out)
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

    restSortEntries(entries, count, 0);
    ModelUid_SubDevice(device->ieee, resource->endpoint, resource->hasCluster, resource->cluster, uniqueId);
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i = j)
    {
        JsonWrite_Key(out, entries[i].key);

        if (entries[i].isAttr)
        {
            if (DcStr_Equal(entries[i].name, DC_STR("uniqueid")))
                JsonWrite_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
            else if (DcStr_Equal(entries[i].name, DC_STR("type")))
                JsonWrite_String(out, DcAtoms_Text(model->atoms, resource->type));
            else
                restItemValue(entries[i].item, out);

            j = i + 1;
            continue;
        }

        /* the prefix's items, by name */
        for (j = i, groupCount = 0; j < count && !entries[j].isAttr && DcStr_Equal(entries[j].key, entries[i].key); j++)
        {
            group[groupCount] = entries[j];
            groupCount++;
        }

        restSortEntries(group, groupCount, 1);
        JsonWrite_ObjectBegin(out);

        for (slash = 0; slash < groupCount; slash++)
        {
            JsonWrite_Key(out, group[slash].name);
            JsonWrite_ObjectBegin(out);
            JsonWrite_Key(out, DC_STR("lastupdated"));
            restLastUpdated(group[slash].item, nowMs, wallMs, out);
            JsonWrite_Key(out, DC_STR("value"));
            restItemValue(group[slash].item, out);
            JsonWrite_ObjectEnd(out);
        }

        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ObjectEnd(out);
}

/* the top's attr/ item of name: the first sub-device's that has it public */
static const ModelItem *restTopItem(const Model *model, const ModelDevice *device, const char *name)
{
    const ModelItem *item = 0;
    uint32_t r;

    /* the first sub-device whose item is public, as legacy looks past one that is not */
    for (r = 0; r < device->resourceCount; r++)
    {
        item = Model_ItemOf(model, device, r, name);

        if (item && item->isPublic)
            return Model_Value(model, item);
    }

    return 0;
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

int RestDevices_Device(const Model *model, const ModelDevice *device, uint32_t nowMs, uint64_t wallMs, JsonWrite *out)
{
    const ModelItem *item;
    uint32_t i;
    uint32_t r;

    if (!device)
        return 0;

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < sizeof(s_deviceTop) / sizeof(s_deviceTop[0]); i++)
    {
        if (s_deviceTop[i].from == REST_TOP_SUBDEVICES)
        {
            JsonWrite_Key(out, DcStr_Bounded(s_deviceTop[i].key, 32));
            JsonWrite_ArrayBegin(out);

            for (r = 0; r < device->resourceCount; r++)
                restSubDevice(model, device, &model->resources[device->firstResource + r], nowMs, wallMs, out);

            JsonWrite_ArrayEnd(out);
            continue;
        }

        /* the device's own: one it has no text of is left out, as when none of legacy's sub-devices has it */
        if (s_deviceTop[i].from == REST_TOP_OWN)
        {
            item = Model_DeviceItemOf(model, device, s_deviceTop[i].item);

            if (item && item->isSet && item->type == MODEL_ITEM_STRING && DC_TEXT_GET(item->text).length > 0)
            {
                JsonWrite_Key(out, DcStr_Bounded(s_deviceTop[i].key, 32));
                JsonWrite_String(out, DC_TEXT_GET(item->text));
            }

            continue;
        }

        item = restTopItem(model, device, s_deviceTop[i].item);

        if (!item || !item->isPublic)
            continue;

        /* as legacy's toString of the item: "" when it has none */
        JsonWrite_Key(out, DcStr_Bounded(s_deviceTop[i].key, 32));

        if (item->isSet && (item->type == MODEL_ITEM_STRING ||
                            (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)))
            restItemValue(item, out);
        else
            JsonWrite_String(out, DC_STR(""));
    }

    JsonWrite_ObjectEnd(out);
    return 1;
}

/* Two uniqueids the same, their hex of either case, as legacy reads a device's */
static int restIsSameUid(DcStr a, DcStr b)
{
    uint32_t i;
    char x;
    char y;

    if (a.length != b.length)
        return 0;

    for (i = 0; i < a.length; i++)
    {
        x = a.text[i];
        y = b.text[i];

        if (x >= 'A' && x <= 'F')
            x = (char)(x - 'A' + 'a');

        if (y >= 'A' && y <= 'F')
            y = (char)(y - 'A' + 'a');

        if (x != y)
            return 0;
    }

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

        if (restIsSameUid(DcStr_Bounded(uniqueId, sizeof(uniqueId)), subDevice))
        {
            *index = r;
            return 1;
        }
    }

    return 0;
}

/* a DDF value as JSON */
static void restDdfValue(const DdfValue *value, JsonWrite *out)
{
    if (value->kind == DDF_VALUE_BOOL)
        JsonWrite_Bool(out, value->number != 0);
    else if (value->kind == DDF_VALUE_NUMBER)
        JsonWrite_Int(out, value->number);
    else if (value->kind == DDF_VALUE_STRING)
        JsonWrite_String(out, DcStr_Bounded(value->text, 0xffffu));
    else
        JsonWrite_Null(out);
}

static void restWriteCommand(const Devices *devices, const DdfSubDevice *sub, const DdfCommand *command, JsonWrite *out)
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

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("description"));

    if (command->description)
        JsonWrite_String(out, DcStr_Bounded(command->description, 0xffffu));
    else
        JsonWrite_String(out, DC_STR(""));

    JsonWrite_Key(out, DC_STR("from"));

    if (!entry)
        JsonWrite_String(out, DC_STR("generic"));
    else if (devices->generic && DdfGeneric_Command(devices->generic, command->name))
        JsonWrite_String(out, DC_STR("ddf"));
    else
        JsonWrite_String(out, DC_STR("own"));

    /* its parameters by name, in a QMap's order */
    for (i = 0; i < command->paramCount; i++)
    {
        for (j = i; j > 0 && JsonWrite_KeyCompare(DcAtoms_Text(model->atoms, command->params[order[j - 1]].name),
                                                  DcAtoms_Text(model->atoms, command->params[i].name)) > 0; j--)
            order[j] = order[j - 1];

        order[j] = i;
    }

    JsonWrite_Key(out, DC_STR("params"));
    JsonWrite_ObjectBegin(out);

    for (k = 0; k < command->paramCount; k++)
    {
        param = &command->params[order[k]];
        JsonWrite_Key(out, DcAtoms_Text(model->atoms, param->name));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("datatype"));
        JsonWrite_String(out, DcAtoms_Text(model->atoms, param->datatype));

        if (param->defaultValue.kind != DDF_VALUE_NONE)
        {
            JsonWrite_Key(out, DC_STR("default"));
            restDdfValue(&param->defaultValue, out);
        }

        if (param->hasRange)
        {
            JsonWrite_Key(out, DC_STR("range"));
            JsonWrite_ArrayBegin(out);
            JsonWrite_Int(out, param->rangeMin);
            JsonWrite_Int(out, param->rangeMax);
            JsonWrite_ArrayEnd(out);
        }

        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ObjectEnd(out);
    JsonWrite_Key(out, DC_STR("targets"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < command->targetCount; i++)
        JsonWrite_String(out, DcAtoms_Text(model->atoms, command->targets[i].item));

    JsonWrite_ArrayEnd(out);
    JsonWrite_ObjectEnd(out);
}

void RestDevices_Commands(const Devices *devices, const ModelDevice *device, uint32_t resource, JsonWrite *out)
{
    const Model *model = devices->model;
    DdfCommand command;
    DcAtom names[DDF_OFFERED_COMMAND_MAX];
    uint32_t order[DDF_OFFERED_COMMAND_MAX];
    const DdfSubDevice *sub = Device_SubDeviceOf(devices, &model->resources[device->firstResource + resource]);
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;

    /* every command offered, by name in a QMap's order: the generic ones and the DDF's own, so
       never more than the arrays hold */
    while (count < DDF_OFFERED_COMMAND_MAX && Device_CommandAt(devices, device, resource, count, &command))
    {
        names[count] = command.name;

        for (j = count; j > 0 && JsonWrite_KeyCompare(DcAtoms_Text(model->atoms, names[order[j - 1]]),
                                                      DcAtoms_Text(model->atoms, command.name)) > 0; j--)
            order[j] = order[j - 1];

        order[j] = count;
        count++;
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        if (!Device_CommandAt(devices, device, resource, order[i], &command))
            continue;

        JsonWrite_Key(out, DcAtoms_Text(model->atoms, command.name));
        restWriteCommand(devices, sub, &command, out);
    }

    JsonWrite_ObjectEnd(out);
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
static void restTargets(const Model *model, const DeviceRequest *request, JsonWrite *out)
{
    const StateChangeTarget *target;
    uint32_t t;

    JsonWrite_ArrayBegin(out);

    for (t = 0; t < request->count; t++)
    {
        target = &request->change.targets[t];
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("item"));
        JsonWrite_String(out, DcAtoms_Text(model->atoms, request->targets[t].def->name));
        JsonWrite_Key(out, DC_STR("value"));
        restItemValue(&request->targets[t], out);
        JsonWrite_Key(out, DC_STR("verified"));

        if (target->verified == STATE_CHANGE_SYNCED)
            JsonWrite_String(out, DC_STR("synced"));
        else if (target->verified == STATE_CHANGE_NOT_SYNCED)
            JsonWrite_String(out, DC_STR("not synced"));
        else
            JsonWrite_String(out, DC_STR("unknown"));

        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ArrayEnd(out);
}

void RestDevices_Request(const Model *model, const DeviceRequest *request, JsonWrite *out)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_UInt(out, request->id);
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_String(out, restState(&request->change));
    JsonWrite_Key(out, DC_STR("targets"));
    restTargets(model, request, out);
    JsonWrite_ObjectEnd(out);
}

/* a change's result by its StateChangeResult */
static const char *const s_results[] = {"open", "finished", "failed", "refused", "cancelled", "replaced", "gone"};

void RestDevices_Handled(const Model *model, const ModelDevice *device, const DeviceRequest *request, JsonWrite *out)
{
    const ModelResource *resource;
    char uniqueId[MODEL_UID_MAX];

    /* legacy's key order, as an event's: e, id, r, … t, …, uniqueid */
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("handled"));
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_UInt(out, request->id);
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DC_STR("requests"));
    JsonWrite_Key(out, DC_STR("result"));

    if ((uint32_t)request->change.result < sizeof(s_results) / sizeof(s_results[0]))
        JsonWrite_String(out, DcStr_Bounded(s_results[request->change.result], 16));
    else
        JsonWrite_String(out, DC_STR("unknown"));

    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_Key(out, DC_STR("targets"));
    restTargets(model, request, out);

    if (device && request->resource < device->resourceCount)
    {
        resource = &model->resources[device->firstResource + request->resource];
        ModelUid_SubDevice(device->ieee, resource->endpoint, resource->hasCluster, resource->cluster,
                           uniqueId);
        JsonWrite_Key(out, DC_STR("uniqueid"));
        JsonWrite_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
    }

    JsonWrite_ObjectEnd(out);
}

/* A JSON value as a parameter's: a string into the struct's text, a bool, a number. */
static int restJsonValue(JsonParse *json, JsonParseRef ref, RestDevicesCommands *out, JsValue *value)
{
    DcStr written = JsonParse_Raw(json, ref);
    char number[48];
    uint32_t used = 0;
    double parsed;
    int isTrue;

    if (JsonParse_IsString(json, ref))
    {
        if (!JsonParse_String(json, ref, out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed))
            return 0;

        *value = Js_StaticString(out->text + out->textUsed,
                                 Dc_strnlen(out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed));
        out->textUsed += value->length + 1;
        return 1;
    }

    if (JsonParse_Bool(json, ref, &isTrue))
    {
        *value = Js_Bool(isTrue);
        return 1;
    }

    /* null, an object or a list: a value of no parameter's type, for the command to refuse */
    if (!JsonParse_IsPrimitive(json, ref) || DcStr_EqualText(written, "null"))
    {
        *value = Js_Null();
        return 1;
    }

    if (written.length == 0 || written.length >= sizeof(number))
        return 0;

    Dc_memcpy(number, written.text, written.length);
    number[written.length] = '\0';

    if (Pl_ParseDecimal(number, written.length, &parsed, &used) != DC_OK || used != written.length)
        return 0;

    *value = Js_Number(parsed);
    return 1;
}

/* 1 when a JSON string's text, as written, escapes a NUL: a name it holds would end there, so
   that "on\u0000x" named on */
static int restHasNul(DcStr written)
{
    uint32_t i;

    for (i = 0; i + 1 < written.length; i++)
    {
        if (written.text[i] != '\\')
            continue;

        if (i + 5 < written.length && written.text[i + 1] == 'u' && written.text[i + 2] == '0' &&
            written.text[i + 3] == '0' && written.text[i + 4] == '0' && written.text[i + 5] == '0')
            return 1;

        /* the escape's second character is no escape of its own */
        i++;
    }

    return 0;
}

DcStatus RestDevices_ParseCommands(DcStr body, RestDevicesCommands *out, uint32_t *bad)
{
    DeviceCommandIn *command;
    JsonParseRef element;
    JsonParseRef field;
    JsonParseRef name;
    JsonParseRef value;
    JsonParse json;
    uint32_t count;
    uint32_t i;

    Dc_memset(out->commands, 0, sizeof(out->commands));
    out->count = 0;
    out->paramCount = 0;
    out->textUsed = 0;
    *bad = 0xffffffffu;

    if (JsonParse_Document(&json, body.text, body.length, out->tokens, REST_COMMANDS_TOKENS_MAX) != DC_OK ||
        !JsonParse_IsArray(&json, 0))
        return DC_ERR_INVALID;

    count = JsonParse_Count(&json, 0);

    if (count > DEVICE_REQUEST_COMMAND_MAX)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < count; i++)
    {
        *bad = i;
        element = JsonParse_Element(&json, 0, i);
        command = &out->commands[i];
        field = JSON_PARSE_NONE;

        if (JsonParse_IsObject(&json, element))
            field = JsonParse_Member(&json, element, "command");

        if (field == JSON_PARSE_NONE || restHasNul(JsonParse_Raw(&json, field)) ||
            !JsonParse_String(&json, field, out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed))
            return DC_ERR_INVALID;

        command->name = DcStr_Make(out->text + out->textUsed,
                                   Dc_strnlen(out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed));
        out->textUsed += command->name.length + 1;
        command->params = &out->params[out->paramCount];
        field = JsonParse_Member(&json, element, "params");

        if (field != JSON_PARSE_NONE && !JsonParse_IsObject(&json, field))
            return DC_ERR_INVALID;

        /* each parameter a member of params: its name, then its value */
        name = JSON_PARSE_NONE;

        if (field != JSON_PARSE_NONE)
            name = JsonParse_NextMember(&json, field, JSON_PARSE_NONE, &value);

        while (name != JSON_PARSE_NONE)
        {
            if (restHasNul(JsonParse_Raw(&json, name)))
                return DC_ERR_INVALID;

            if (out->paramCount == DEVICE_REQUEST_COMMAND_MAX * DDF_COMMAND_PARAM_MAX ||
                !JsonParse_String(&json, name, out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed))
                return DC_ERR_NO_SPACE;

            out->params[out->paramCount].name =
                DcStr_Make(out->text + out->textUsed,
                           Dc_strnlen(out->text + out->textUsed, REST_COMMANDS_TEXT_MAX - out->textUsed));
            out->textUsed += out->params[out->paramCount].name.length + 1;

            if (!restJsonValue(&json, value, out, &out->params[out->paramCount].value))
                return DC_ERR_INVALID;

            out->paramCount++;
            command->paramCount++;
            name = JsonParse_NextMember(&json, field, name, &value);
        }
    }

    out->count = count;
    *bad = 0xffffffffu;
    return DC_OK;
}

/* deCONZ v2's ranges in introspect: its built-in descriptors' alone, as the item files' are
   numbers its reader takes for none */
static const struct
{
    const char *name;
    int32_t min;
    int32_t max;
} s_ranges[] = {
    { "state/battery", 0, 100 },
    { "state/floortemperature", -27315, 32767 },
    { "state/humidity", 0, 10000 },
    { "state/humidity_bis", 0, 10000 },
    { "state/lightlevel", 0, 0xfffe },
    { "state/pressure", 0, 32767 },
    { "state/pressure_bis", 0, 32767 },
    { "state/speed", 0, 255 },
    { "state/temperature", -27315, 32767 },
    { "state/temperature_bis", -27315, 32767 },
    { "config/armed_away_entry_delay", 0, 255 },
    { "config/armed_away_exit_delay", 0, 255 },
    { "config/armed_away_trigger_duration", 0, 255 },
    { "config/armed_night_entry_delay", 0, 255 },
    { "config/armed_night_exit_delay", 0, 255 },
    { "config/armed_night_trigger_duration", 0, 255 },
    { "config/armed_stay_entry_delay", 0, 255 },
    { "config/armed_stay_exit_delay", 0, 255 },
    { "config/armed_stay_trigger_duration", 0, 255 },
    { "config/battery", 0, 100 },
    { "config/battery_bis", 0, 100 },
    { "config/color/gradient/pixel_count", 5, 50 },
    { "config/coolsetpoint", 700, 3500 },
    { "config/disarmed_entry_delay", 0, 255 },
    { "config/disarmed_exit_delay", 0, 255 },
    { "config/heatsetpoint", 500, 3200 },
    { "config/unoccupiedheatsetpoint", 500, 3200 },
    { "config/offset", -32768, 32767 },
    { "config/sunriseoffset", -120, 120 },
    { "config/sunsetoffset", -120, 120 },
    { "config/temperature", -27315, 32767 },
    { "config/tholddark", 0, 0xfffe },
    { "config/tholdoffset", 1, 0xfffe },
};

/* deCONZ v2's actions of a button event, by its last three digits */
static const char *const s_buttonActions[] = { "INITIAL_PRESS", "HOLD",           "SHORT_RELEASE", "LONG_RELEASE",
                                               "DOUBLE_PRESS",  "TREBLE_PRESS",   "QUADRUPLE_PRESS", "SHAKE",
                                               "DROP",          "TILT",           "MANY_PRESS" };

static DcStr restDecimal(uint32_t value, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_ulonglong(&ss, value);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

/* 1 when a's decimal text orders before b's, as a QMap orders its keys */
static int restIsBefore(uint32_t a, uint32_t b)
{
    char textA[12];
    char textB[12];

    return DcStr_Compare(restDecimal(a, textA, sizeof(textA)), restDecimal(b, textB, sizeof(textB))) < 0;
}

/* values into order by their text, count of them */
static void restSortByText(uint32_t *values, uint32_t count)
{
    uint32_t value;
    uint32_t i;
    uint32_t j;

    for (i = 1; i < count; i++)
    {
        value = values[i];

        for (j = i; j > 0 && restIsBefore(value, values[j - 1]); j--)
            values[j] = values[j - 1];

        values[j] = value;
    }
}

/* the first sub-device of the device's DDF with buttonevents; 0: none */
static const DdfSubDevice *restButtonSubDevice(const Devices *devices, const ModelDevice *device)
{
    const DeviceState *state = Device_StateOfConst(devices, device);
    uint32_t i;

    for (i = 0; state && state->ddfDevice && i < state->ddfDevice->subDeviceCount; i++)
    {
        if (state->ddfDevice->subDevices[i].buttonEventCount > 0)
            return &state->ddfDevice->subDevices[i];
    }

    return 0;
}

static void restButtons(const DdfSubDevice *sub, JsonWrite *out)
{
    char name[24];
    char key[12];
    uint32_t buttons[DDF_BUTTON_EVENT_MAX];
    uint32_t count = 0;
    uint32_t button;
    uint32_t i;
    uint32_t j;
    int isKnown;
    U_SStream ss;

    for (i = 0; i < sub->buttonEventCount; i++)
    {
        button = sub->buttonEvents[i] / 1000;
        isKnown = 0;

        for (j = 0; j < count; j++)
            isKnown |= buttons[j] == button;

        if (!isKnown)
        {
            buttons[count] = button;
            count++;
        }
    }

    restSortByText(buttons, count);
    JsonWrite_Key(out, DC_STR("buttons"));
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, restDecimal(buttons[i], key, sizeof(key)));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("name"));
        U_sstream_init(&ss, name, sizeof(name));
        U_sstream_put_str(&ss, "Button ");
        U_sstream_put_ulonglong(&ss, buttons[i]);
        JsonWrite_String(out, DcStr_Make(name, U_sstream_pos(&ss)));
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ObjectEnd(out);
}

static void restButtonValues(const DdfSubDevice *sub, JsonWrite *out)
{
    char key[12];
    uint32_t events[DDF_BUTTON_EVENT_MAX];
    uint32_t action;
    uint32_t i;

    Dc_memcpy(events, sub->buttonEvents, sub->buttonEventCount * (uint32_t)sizeof(events[0]));
    restSortByText(events, sub->buttonEventCount);
    JsonWrite_Key(out, DC_STR("values"));
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < sub->buttonEventCount; i++)
    {
        action = events[i] % 1000;
        JsonWrite_Key(out, restDecimal(events[i], key, sizeof(key)));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("action"));

        if (action < sizeof(s_buttonActions) / sizeof(s_buttonActions[0]))
            JsonWrite_String(out, DcStr_Bounded(s_buttonActions[action], 16));
        else
            JsonWrite_String(out, DC_STR("UNKNOWN"));

        JsonWrite_Key(out, DC_STR("button"));
        JsonWrite_UInt(out, events[i] / 1000);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ObjectEnd(out);
}

int RestDevices_Introspect(const Model *model, const Devices *devices, DcStr uniqueId, DcStr item, JsonWrite *out)
{
    const ModelDevice *device = RestDevices_Find(model, uniqueId);
    const ModelResource *found;
    const DdfSubDevice *buttons = 0;
    const ModelItemDef *def = 0;
    uint32_t resource;
    uint32_t i;
    DcAtom name;

    if (!device || !RestDevices_SubDevice(model, device, uniqueId, &resource) ||
        DcAtoms_Find(model->atoms, item, &name) != DC_OK)
        return 0;

    /* deCONZ v2 finds a sensor that is not deleted alone, its lookup of a light's result lost */
    found = &model->resources[device->firstResource + resource];

    if (found->isLight || found->isRestHidden)
        return 0;

    def = Model_ItemDef(model, name);

    if (!def)
        return 0;

    if (DcStr_EqualText(item, "state/buttonevent"))
        buttons = restButtonSubDevice(devices, device);

    JsonWrite_ObjectBegin(out);

    if (buttons)
        restButtons(buttons, out);

    for (i = 0; i < sizeof(s_ranges) / sizeof(s_ranges[0]); i++)
    {
        if (!DcStr_EqualText(item, s_ranges[i].name))
            continue;

        JsonWrite_Key(out, DC_STR("maxval"));
        JsonWrite_Int(out, s_ranges[i].max);
        JsonWrite_Key(out, DC_STR("minval"));
        JsonWrite_Int(out, s_ranges[i].min);
    }

    JsonWrite_Key(out, DC_STR("type"));
    JsonWrite_String(out, DcStr_Bounded(ModelItem_ApiType(def), 16));

    if (buttons)
        restButtonValues(buttons, out);

    JsonWrite_ObjectEnd(out);
    return 1;
}
