/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include <stdint.h>
#include "dc_mem.h"
#include "dc_str.h"
#include "js_run.h"
#include "model_item.h"
#include "device_parse.h"
#include "model_uid.h"
#include "zcl_codec.h"
#include "u_sstream.h"

#define ZCL_FC_FRAME_TYPE_MASK 0x03  /* 00: profile-wide, 01: the cluster's own */

/* One run's host: the frame, the item it runs for and the attribute, when there is one. */
typedef struct DeviceRun DeviceRun;

static uint8_t deviceEndpointOf(const ModelResource *resource, const DdfFunction *fn);

struct DeviceRun
{
    Devices *devices;
    Model *model;
    ModelDevice *device;
    ModelResource *resource;
    ModelItem *item;
    const NetDataIndication *indication;
    const ZclCodecHeader *header;
    const uint8_t *payload;
    uint32_t payloadLength;
    const ZclCodecAttribute *attribute;
    uint32_t attributeIndex;
    const DdfFunction *scripted;     /* a scripted function's run, its Param the function's fields; 0 else */
    int hasScriptedAttr;            /* the function's script set Attr, which the item's eval then reads */
    int hasScriptedVal;             /* Attr.val assigned, undefined among the values */
    int hasScriptedValue;           /* a scripted write's Param.value: its item's eval's result */
    JsValue scriptedValue;
    int hasSequence;                /* a scripted read's or write's Param.sequence */
    uint8_t sequence;
    JsValue scriptedId;
    JsValue scriptedVal;
    uint32_t nowMs;
    int isAwake;                    /* an item marked awake was set */
    int isTaken;                    /* an item's parse ran on the frame */
    int isStateSet;                 /* a state/ item of the resource was set */
    DeviceCommandScope *scope;       /* a command's run; 0 else */
};

static int64_t deviceSigned(const uint8_t *value, uint32_t length)
{
    uint64_t n = ZclCodec_Unsigned(value, length);
    uint64_t sign = (uint64_t)1 << (8 * length - 1);

    if (length < 8 && (n & sign) != 0)
        n |= ~((sign << 1) - 1);

    return (int64_t)n;
}

static DcStatus deviceDecimal(Arena *arena, int64_t n, JsValue *out)
{
    char text[24];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_longlong(&ss, n);
    return Js_NewString(arena, text, U_sstream_pos(&ss), out);
}

DcStatus DeviceParse_AttrValue(uint8_t type, const uint8_t *value, uint32_t length, Arena *arena, JsValue *out)
{
    char text[ZCL_CODEC_OCTET_TEXT_MAX];
    uint32_t textLength;
    uint32_t bits;
    float single;

    *out = Js_Undefined();

    if (type == ZCL_TYPE_BOOLEAN && length == 1)
    {
        *out = Js_Bool(value[0] > 0);
        return DC_OK;
    }

    /* data, bitmaps and unsigned integers of every width, the enums and the IEEE address: a number */
    if ((type >= ZCL_TYPE_DATA8 && type <= ZCL_TYPE_DATA64) || (type >= ZCL_TYPE_BITMAP8 && type <= ZCL_TYPE_UINT64) ||
        type == ZCL_TYPE_ENUM8 || type == ZCL_TYPE_ENUM16 || type == ZCL_TYPE_IEEE_ADDRESS)
    {
        *out = Js_Number((double)ZclCodec_Unsigned(value, length));
        return DC_OK;
    }

    /* the signed of 8, 16, 24, 32 and 48 bits a number; 56 and 64 a decimal string; 40 is not listed */
    if (type == ZCL_TYPE_INT8 || type == ZCL_TYPE_INT16 || type == ZCL_TYPE_INT24 || type == ZCL_TYPE_INT32 ||
        type == ZCL_TYPE_INT48)
    {
        *out = Js_Number((double)deviceSigned(value, length));
        return DC_OK;
    }

    if (type == ZCL_TYPE_INT56 || type == ZCL_TYPE_INT64)
        return deviceDecimal(arena, deviceSigned(value, length), out);

    if (type == ZCL_TYPE_SINGLE_PRECISION && length == 4)
    {
        bits = (uint32_t)ZclCodec_Unsigned(value, 4);
        Dc_memcpy(&single, &bits, sizeof(single));
        *out = Js_Number((double)single);
        return DC_OK;
    }

    if (type == ZCL_TYPE_CHARACTER_STRING && length >= 1 &&
        ZclCodec_StringText(value + 1, length - 1, text, sizeof(text), &textLength) == DC_OK)
        return Js_NewString(arena, text, textLength, out);

    if (type == ZCL_TYPE_OCTET_STRING && length >= 1 &&
        ZclCodec_OctetText(value + 1, length - 1, text, sizeof(text), &textLength) == DC_OK)
        return Js_NewString(arena, text, textLength, out);

    return DC_OK;
}


/* The item R.item(name) is: the sub-device's of that name, or else the item itself (DJS_GetItemIndexHelper). */
static ModelItem *deviceRunItem(const DeviceRun *run, const char *name)
{
    ModelItem *item;
    DcAtom atom;
    uint32_t i;

    /* a script's name is found, never added: one no DDF has is no atom */
    if (!name || DcAtoms_Find(run->model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK)
        return run->item;

    for (i = 0; atom != 0 && i < run->resource->itemCount; i++)
    {
        item = &run->model->items[run->resource->firstItem + i];

        if (item->def->name == atom)
            return item;
    }

    return run->item;
}

int DeviceParse_ValueOf(const JsValue *value, ModelValue *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->number = value->number;

    if (value->type == JS_BOOL)
        out->kind = MODEL_VALUE_BOOL;
    else if (value->type == JS_NUMBER)
        out->kind = MODEL_VALUE_NUMBER;
    else if (value->type == JS_STRING)
    {
        out->kind = MODEL_VALUE_STRING;
        out->text = DcStr_Make(value->text, value->length);
    }

    return out->kind != MODEL_VALUE_NONE;
}

ModelItemResult DeviceParse_Set(ModelItem *item, const JsValue *value)
{
    ModelValue v;

    if (!DeviceParse_ValueOf(value, &v))
        return MODEL_ITEM_REFUSED;

    return ModelItem_Set(item, &v);
}

DcStatus DeviceParse_Get(const ModelItem *item, Arena *arena, JsValue *out)
{
    DcStr text;
    char decimal[24];
    char time[32];
    U_SStream ss;

    switch (item->type)
    {
    case MODEL_ITEM_BOOL:
        *out = Js_Bool(item->number != 0);
        return DC_OK;

    case MODEL_ITEM_INTEGER:
        *out = Js_Number((double)item->number);
        return DC_OK;

    case MODEL_ITEM_INTEGER64:
        U_sstream_init(&ss, decimal, sizeof(decimal));
        U_sstream_put_longlong(&ss, item->number);
        return Js_NewString(arena, decimal, U_sstream_pos(&ss), out);

    case MODEL_ITEM_STRING:
        text = DC_TEXT_GET(item->text);
        return Js_NewString(arena, text.text, text.length, out);

    /* a time as its text, as legacy's toString; "" when it has none, as legacy's when unset */
    case MODEL_ITEM_TIME:
        if (!item->isSet || item->def->timeFormat == MODEL_TIME_NONE)
            return Js_NewString(arena, "", 0, out);

        return Js_NewString(arena, time, ModelItem_Text(item, time, sizeof(time)), out);

    default:
        return DC_ERR_INVALID;
    }
}

static DcStatus deviceItemGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    const DeviceRun *run = (const DeviceRun *)context;

    /* a reference's value its device's (item-definitions.md §7) */
    return DeviceParse_Get(Model_Value(run->model, deviceRunItem(run, name)), arena, out);
}

static DcStatus deviceItemSet(void *context, const char *name, const JsValue *value)
{
    DeviceRun *run = (DeviceRun *)context;
    ModelItem *item = deviceRunItem(run, name);
    ModelItemResult result;
    ModelEvent event;

    /* a reference has no value of its own to set */
    if (item->isReference)
        return DC_ERR_INVALID;

    result = DeviceParse_Set(item, value);

    if (result == MODEL_ITEM_REFUSED)
        return DC_ERR_INVALID;

    item->isHeard = 1;
    item->isRestored = 0;
    item->heardAtMs = run->nowMs;
    item->heardCount++;

    /* to be kept, as legacy's setValue marks every item set, at the wall clock's time of its last change */
    item->isStoreDue = 1;

    if (result == MODEL_ITEM_CHANGED || item->changedAtS == 0)
        item->changedAtS = (int64_t)(run->model->wallMs / 1000u);

    if (result == MODEL_ITEM_CHANGED)
        item->isChangedSinceKept = 1;

    if (Device_DdfItem(run->devices, item)->isAwake)
        run->isAwake = 1;

    if (DcStr_StartsWith(DcAtoms_Text(run->model->atoms, item->def->name), DC_STR("state/")))
        run->isStateSet = 1;

    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_EVENT_ITEM_SET;
    event.device = run->device;
    event.ieee = run->device->ieee;
    event.resource = run->resource;
    event.item = item;

    if (result == MODEL_ITEM_CHANGED)
        event.type = MODEL_EVENT_ITEM_CHANGED;

    if (run->model->sink.event)
        run->model->sink.event(run->model->sink.context, &event);

    return DC_OK;
}

static DcStatus deviceAttrGet(void *context, Arena *arena, const char *member, JsValue *out)
{
    const DeviceRun *run = (const DeviceRun *)context;
    const ZclCodecAttribute *attribute = run->attribute;

    /* what a scripted function's script set: its id and val, nothing else */
    if (run->hasScriptedAttr || run->scripted)
    {
        if (Dc_streq(member, "val"))
            *out = run->scriptedVal;
        else if (Dc_streq(member, "id"))
            *out = run->scriptedId;
        else
            return DC_ERR_NOT_FOUND;

        return DC_OK;
    }

    if (Dc_streq(member, "val"))
        return DeviceParse_AttrValue(attribute->type, attribute->value, attribute->length, arena, out);

    if (Dc_streq(member, "id"))
        *out = Js_Number(attribute->attributeId);
    else if (Dc_streq(member, "index"))
        *out = Js_Number(run->attributeIndex);
    else if (Dc_streq(member, "dataType"))
        *out = Js_Number(attribute->type);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

static DcStatus deviceFrameAt(void *context, uint32_t index, uint8_t *out)
{
    const DeviceRun *run = (const DeviceRun *)context;

    if (index >= run->payloadLength)
        return DC_ERR_INVALID;

    *out = run->payload[index];
    return DC_OK;
}

static DcStatus deviceFrameGet(void *context, const char *member, JsValue *out)
{
    const DeviceRun *run = (const DeviceRun *)context;

    if (Dc_streq(member, "cmd"))
        *out = Js_Number(run->header->command);
    else if (Dc_streq(member, "mf") && run->scripted && (run->header->frameControl & ZCL_FC_MANUFACTURER_SPECIFIC))
        *out = Js_Number(run->header->manufacturerCode);
    else if (Dc_streq(member, "mf") && run->scripted)
        *out = Js_Number(0);
    else if (Dc_streq(member, "payloadSize"))
        *out = Js_Number(run->payloadLength);
    else if (Dc_streq(member, "isClCmd"))
        *out = Js_Bool((run->header->frameControl & ZCL_FC_FRAME_TYPE_MASK) == ZCL_FC_CLUSTER_SPECIFIC);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

/* A scripted function's script sets Attr's id and val, kept in the scratch for the item's eval. */
static DcStatus deviceAttrSet(void *context, Arena *arena, const char *member, const JsValue *value)
{
    DeviceRun *run = (DeviceRun *)context;

    (void)arena;

    if (Dc_streq(member, "val"))
    {
        run->scriptedVal = *value;
        run->hasScriptedVal = 1;
    }
    else if (Dc_streq(member, "id"))
        run->scriptedId = *value;

    return DC_OK;
}

static uint32_t deviceFrameLength(void *context, uint32_t offset, uint32_t type)
{
    const DeviceRun *run = (const DeviceRun *)context;

    if (offset >= run->payloadLength)
        return 0;

    return ZclCodec_StreamLength((uint8_t)type, run->payload + offset, run->payloadLength - offset);
}

static DcStatus deviceFrameValue(void *context, Arena *arena, uint32_t offset, uint32_t type, JsValue *out)
{
    const DeviceRun *run = (const DeviceRun *)context;
    uint32_t length = deviceFrameLength(context, offset, type);

    if (length == 0)
        return DC_ERR_INVALID;

    return DeviceParse_AttrValue((uint8_t)type, run->payload + offset, length, arena, out);
}

/* Param of a scripted function: its fields as its DDF writes them, ep the endpoint it resolves to. */
static DcStatus deviceScriptedParamGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    const DeviceRun *run = (const DeviceRun *)context;
    const DdfFunction *fn = run->scripted;
    const DdfField *field;
    uint32_t i;

    if (Dc_streq(name, "ep"))
    {
        if (!fn->hasEp)
            return DC_ERR_NOT_FOUND;

        *out = Js_Number(deviceEndpointOf(run->resource, fn));
        return DC_OK;
    }

    if (Dc_streq(name, "value") && run->hasScriptedValue)
    {
        *out = run->scriptedValue;
        return DC_OK;
    }

    if (Dc_streq(name, "sequence") && run->hasSequence)
    {
        *out = Js_Number(run->sequence);
        return DC_OK;
    }

    for (i = 0; i < fn->fieldCount; i++)
    {
        field = &fn->fields[i];

        if (!DcStr_Equal(DcAtoms_Text(run->model->atoms, field->name), DcStr_Bounded(name, DC_ATOM_LENGTH_MAX)))
            continue;

        if (field->isText)
            return Js_NewString(arena, field->text, Dc_strnlen(field->text, DC_ATOM_LENGTH_MAX * 8), out);

        if (field->isBool)
            *out = Js_Bool(field->number != 0);
        else
            *out = Js_Number(field->number);

        return DC_OK;
    }

    return DC_ERR_NOT_FOUND;
}

/* legacy's R.hasCluster(ep, cluster), the server side, which is all a DDF asks of it */
static int deviceHasCluster(void *context, uint32_t endpoint, uint32_t cluster)
{
    const DeviceRun *run = (const DeviceRun *)context;
    const ZdpSimpleDesc *simple;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < run->device->simpleCount; i++)
    {
        simple = &run->device->simple[i];

        for (j = 0; simple->endpoint == endpoint && j < simple->inputCount; j++)
        {
            if (simple->inputClusters[j] == cluster)
                return 1;
        }
    }

    return 0;
}

/* R.item(name).val of a matchexpr: an item of the device's own resource, as legacy's
   Device itself holds them; one whose source gives none (attr/zonetype of a device with no
   zone type) is none, a ReferenceError, as legacy's Device lacks it. */
static DcStatus deviceDeviceItemGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    const DeviceRun *run = (const DeviceRun *)context;
    const ModelItem *item;
    uint8_t source = MODEL_SOURCE_NONE;
    DcAtom atom;

    if (!name || DcAtoms_Find(run->model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK)
        return DC_ERR_NOT_FOUND;

    item = Model_DeviceItem(run->model, run->device, atom, &source);

    if (!item || (source != MODEL_SOURCE_NONE && !item->isSet))
        return DC_ERR_NOT_FOUND;

    return DeviceParse_Get(item, arena, out);
}

int DeviceParse_MatchExpr(Devices *devices, ModelDevice *device, const JsProgram *program)
{
    Model *model = devices->model;
    ArenaMark mark = Arena_Mark(&devices->scratch);
    DeviceRun run;
    JsHost host;
    JsValue result;
    JsError error;
    DcStatus status = DC_ERR_INVALID;
    int isTrue = 0;
    uint32_t i;

    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = model;
    run.device = device;
    Dc_memset(&host, 0, sizeof(host));
    host.context = &run;
    host.srcEp = 255;
    host.clusterId = 0xffff;

    for (i = 0; i < device->endpointCount && i < JS_ENDPOINTS_MAX; i++)
        host.endpoints[i] = device->endpoints[i];

    host.endpointCount = i;
    host.itemGet = deviceDeviceItemGet;
    Model_SyncDevice(model, device);
    host.hasCluster = deviceHasCluster;
    model->stats.matchExprRuns++;

    if (program)
        status = Js_Run(program, &host, &devices->scratch, &result, &error);

    /* the result true as JavaScript's own ToBoolean takes it: every DDF's matchexpr gives a bool */
    if (status == DC_OK)
        isTrue = Js_ToBoolean(&result);

    if (status != DC_OK)
        model->stats.matchExprErrors++;

    Arena_Rewind(&devices->scratch, mark);
    return isTrue;
}

static void deviceRunScript(DeviceRun *run, const DdfFunction *fn)
{
    Devices *devices = run->devices;
    Model *model = run->model;
    ArenaMark mark = Arena_Mark(&devices->scratch);
    JsHost host;
    JsValue result;
    JsError error;
    DeviceEvent event;
    DcStatus status;
    uint32_t i;

    run->isTaken = 1;
    Dc_memset(&host, 0, sizeof(host));
    host.context = run;
    host.hasItem = 1;
    host.hasAttr = run->attribute != 0 || run->hasScriptedAttr;
    host.hasFrame = 1;
    host.srcEp = run->indication->srcEndpoint;
    host.clusterId = run->indication->clusterId;

    for (i = 0; i < run->device->endpointCount && i < JS_ENDPOINTS_MAX; i++)
        host.endpoints[i] = run->device->endpoints[i];

    host.endpointCount = i;
    host.itemGet = deviceItemGet;
    host.itemSet = deviceItemSet;
    host.attrGet = deviceAttrGet;
    host.frameAt = deviceFrameAt;
    host.frameGet = deviceFrameGet;
    host.hasCluster = deviceHasCluster;

    model->stats.scriptRuns++;
    status = Js_Run(fn->program, &host, &devices->scratch, &result, &error);

    if (status == DC_ERR_NO_SPACE)
        model->stats.scriptsOutOfSpace++;
    else if (status != DC_OK)
        model->stats.scriptErrors++;

    /* the first failure of an item's script is told, while its message is still in the scratch */
    if (status != DC_OK && !Device_ItemOf(run->devices, run->item)->isScriptErrorTold)
    {
        Device_ItemOf(run->devices, run->item)->isScriptErrorTold = 1;
        Dc_memset(&event, 0, sizeof(event));
        event.type = DEVICE_EVENT_SCRIPT_ERROR;
        event.device = run->device;
        event.ieee = run->device->ieee;
        event.resource = run->resource;
        event.item = run->item;
        event.error = &error;

        if (devices->sink.event)
            devices->sink.event(devices->sink.context, &event);
    }

    Arena_Rewind(&devices->scratch, mark);
}

/* The function's endpoint: its own, or the sub-device's for 0 (legacy's resolveAutoEndpoint); 0 when none. */
static uint8_t deviceEndpointOf(const ModelResource *resource, const DdfFunction *fn)
{
    uint8_t endpoint = DDF_EP_AUTO;

    if (fn->hasEp)
        endpoint = fn->ep;

    if (endpoint != DDF_EP_AUTO)
        return endpoint;

    if (resource->endpoint == DDF_EP_ANY)
        return DDF_EP_AUTO;

    return resource->endpoint;
}

static int deviceIsAttribute(const DdfFunction *fn, uint16_t attributeId)
{
    uint32_t i;

    for (i = 0; i < fn->atCount; i++)
    {
        if (fn->at[i] == attributeId)
            return 1;
    }

    return 0;
}

/* The first frame's gate, before legacy's setParseFunction latches the item's function. */
static int devicePassesGate(const DeviceRun *run, const DdfFunction *fn, uint16_t manufacturer)
{
    uint8_t command = run->header->command;
    uint16_t mf = 0;

    if (fn->hasMf)
        mf = fn->mf;

    if (fn->hasCmd)
    {
        if (fn->cmd != DDF_CMD_ANY && fn->cmd != command)
            return 0;
    }
    else if (fn->atCount > 0 && command != ZCL_CMD_READ_ATTRIBUTES_RESPONSE && command != ZCL_CMD_REPORT_ATTRIBUTES)
    {
        return 0;
    }

    return mf == manufacturer && deviceEndpointOf(run->resource, fn) != DDF_EP_AUTO;
}

static void deviceParseItem(DeviceRun *run, const DdfFunction *fn, uint16_t manufacturer)
{
    const ZclCodecHeader *header = run->header;
    ZclCodecAttribute attribute;
    uint8_t endpoint;
    uint16_t mf = 0;
    uint32_t offset = 0;
    int isProfileWide = (header->frameControl & ZCL_FC_FRAME_TYPE_MASK) == 0;
    DcStatus status;

    if (fn->hasMf)
        mf = fn->mf;

    if (!Device_ItemOf(run->devices, run->item)->isParseReady)
    {
        if (!devicePassesGate(run, fn, manufacturer))
            return;

        Device_ItemOf(run->devices, run->item)->isParseReady = 1;
    }

    endpoint = deviceEndpointOf(run->resource, fn);

    if (run->indication->clusterId != fn->cluster || mf != manufacturer)
        return;

    if (!fn->hasCmd && isProfileWide && header->command != ZCL_CMD_READ_ATTRIBUTES_RESPONSE &&
        header->command != ZCL_CMD_REPORT_ATTRIBUTES)
        return;

    if (endpoint < DDF_EP_ANY && endpoint != run->indication->srcEndpoint)
        return;

    if (fn->atCount == 0)
    {
        if (fn->hasCmd && fn->cmd != DDF_CMD_ANY && fn->cmd != header->command)
            return;

        deviceRunScript(run, fn);
        return;
    }

    /* a Read Attributes Response's records have a status, a report's none; one that is no SUCCESS still counts */
    for (run->attributeIndex = 0;; run->attributeIndex++)
    {
        status = ZclCodec_NextAttribute(run->payload, run->payloadLength,
                                        header->command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE, &offset, &attribute);

        if (status == DC_ERR_NOT_FOUND)
            return;

        if (status != DC_OK)
        {
            run->model->stats.attributesMalformed++;
            return;
        }

        if (attribute.status != ZCL_STATUS_SUCCESS || !deviceIsAttribute(fn, attribute.attributeId))
            continue;

        run->attribute = &attribute;
        deviceRunScript(run, fn);
        run->attribute = 0;
    }
}

/* The zone status bits a mask names, its words comma separated: alarm1, alarm2, tamper,
   battery, test. */
static uint16_t deviceZoneMask(const char *mask)
{
    static const char *const words[] = { "alarm1", "alarm2", "tamper", "battery", "test" };
    static const uint16_t bits[] = { ZCL_IAS_ZONE_STATUS_ALARM1, ZCL_IAS_ZONE_STATUS_ALARM2, ZCL_IAS_ZONE_STATUS_TAMPER,
                                     ZCL_IAS_ZONE_STATUS_BATTERY, ZCL_IAS_ZONE_STATUS_TEST };
    DcStr text = DcStr_Bounded(mask, 64);
    uint16_t out = 0;
    uint32_t start = 0;
    uint32_t i;
    uint32_t w;

    for (i = 0; mask && i <= text.length; i++)
    {
        if (i < text.length && text.text[i] != ',')
            continue;

        for (w = 0; w < sizeof(words) / sizeof(words[0]); w++)
        {
            if (DcStr_Equal(DcStr_Make(text.text + start, i - start), DcStr_Bounded(words[w], 16)))
                out |= bits[w];
        }

        start = i + 1;
    }

    return out;
}

/* legacy's parseIasZoneNotificationAndStatus: IAS Zone's status from the function's
   endpoint, a Zone Status Change Notification's or ZoneStatus (0x0002) read or reported;
   the item true when a bit its mask names is set. */
static void deviceParseZoneStatus(DeviceRun *run, const DdfFunction *fn)
{
    const ZclCodecHeader *header = run->header;
    ZclCodecAttribute attribute;
    uint32_t offset = 0;
    uint32_t status = 0x10000;              /* none found */
    JsValue value;

    if (run->indication->clusterId != ZCL_CLUSTER_IAS_ZONE ||
        deviceEndpointOf(run->resource, fn) != run->indication->srcEndpoint)
        return;

    if ((header->frameControl & ZCL_FC_FRAME_TYPE_MASK) == ZCL_FC_CLUSTER_SPECIFIC)
    {
        /* zone status, extended status, zone id, delay */
        if (header->command != ZCL_CMD_IAS_ZONE_ZONE_STATUS_CHANGE_NOTIFICATION || run->payloadLength < 2)
            return;

        status = (uint32_t)ZclCodec_Unsigned(run->payload, 2);
    }
    else if (header->command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE || header->command == ZCL_CMD_REPORT_ATTRIBUTES)
    {
        while (status > 0xffff &&
               ZclCodec_NextAttribute(run->payload, run->payloadLength,
                                      header->command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE, &offset,
                                      &attribute) == DC_OK)
        {
            if (attribute.attributeId == ZCL_ATTR_IAS_ZONE_ZONE_STATUS && attribute.status == ZCL_STATUS_SUCCESS &&
                attribute.length == 2)
                status = (uint32_t)ZclCodec_Unsigned(attribute.value, 2);
        }
    }

    if (status > 0xffff)
        return;

    run->isTaken = 1;
    value = Js_Bool((status & deviceZoneMask(fn->mask)) != 0);
    (void)deviceItemSet(run, 0, &value);     /* no name: the run's own item */
}

/* A scripted function (docs/internal/ddf-function-scripts.md): its file's parse script finds the item's value
   in the frame, Param the function's fields, and sets Attr; the item's own eval then runs on that Attr, as
   legacy's evalZclAttribute. */
static void deviceParseScripted(DeviceRun *run, const DdfFunction *fn)
{
    Devices *devices = run->devices;
    const DdfFunctionFile *file = 0;
    ArenaMark mark = Arena_Mark(&devices->scratch);
    JsHost host;
    JsValue result;
    JsError error;
    DcStatus status;

    if (devices->generic)
        file = DdfGeneric_Function(devices->generic, fn->name);

    if (!file || !file->parse.program)
    {
        run->model->stats.scriptsMissing++;
        return;
    }

    run->scripted = fn;
    run->scriptedId = Js_Undefined();
    run->scriptedVal = Js_Undefined();
    run->hasScriptedVal = 0;
    Dc_memset(&host, 0, sizeof(host));
    host.context = run;
    host.hasAttr = 1;
    host.hasFrame = 1;
    host.hasParam = 1;
    host.srcEp = run->indication->srcEndpoint;
    host.clusterId = run->indication->clusterId;
    host.attrGet = deviceAttrGet;
    host.attrSet = deviceAttrSet;
    host.frameAt = deviceFrameAt;
    host.frameGet = deviceFrameGet;
    host.frameLength = deviceFrameLength;
    host.frameValue = deviceFrameValue;
    host.paramGet = deviceScriptedParamGet;
    run->model->stats.functionScriptRuns++;
    status = Js_Run(file->parse.program, &host, &devices->scratch, &result, &error);
    run->scripted = 0;

    if (status == DC_ERR_NO_SPACE)
        run->model->stats.scriptsOutOfSpace++;
    else if (status != DC_OK)
        run->model->stats.scriptErrors++;

    if (status == DC_OK && Js_ToBoolean(&result) && run->hasScriptedVal)
    {
        run->hasScriptedAttr = 1;
        run->attributeIndex = 0;
        deviceRunScript(run, fn);
        run->hasScriptedAttr = 0;
    }

    Arena_Rewind(&devices->scratch, mark);
}

int DeviceParse_Indication(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs,
                           uint32_t *stateSet, int *isTaken)
{
    Model *model = devices->model;
    const DdfFunction *fn;
    ZclCodecHeader header;
    DeviceRun run;
    uint16_t manufacturer = 0;
    uint32_t r;
    uint32_t i;

    *stateSet = 0;
    *isTaken = 0;

    if (indication->profileId == ZDP_CODEC_PROFILE || device->resourceCount == 0)
        return 0;

    if (ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK)
    {
        model->stats.framesMalformed++;
        return 0;
    }

    if (header.frameControl & ZCL_FC_MANUFACTURER_SPECIFIC)
        manufacturer = header.manufacturerCode;

    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = model;
    run.device = device;
    run.indication = indication;
    run.nowMs = nowMs;
    run.header = &header;
    run.payload = indication->asdu + header.payloadOffset;
    run.payloadLength = indication->asduLength - header.payloadOffset;

    for (r = 0; r < device->resourceCount; r++)
    {
        run.resource = &model->resources[device->firstResource + r];
        run.isStateSet = 0;

        for (i = 0; i < run.resource->itemCount; i++)
        {
            run.item = &model->items[run.resource->firstItem + i];
            fn = &devices->items[run.resource->firstItem + i].ddf->parse;

            if (fn->fn == DDF_FN_IAS_ZONESTATUS)
            {
                deviceParseZoneStatus(&run, fn);
                continue;
            }

            /* legacy's getZclParam: no cluster, or attributes read with none named, is no valid function;
               zcl:cmd is parsed as zcl:attr is, legacy's parseZclAttribute taking both */
            if (((fn->fn != DDF_FN_ZCL_ATTR && fn->fn != DDF_FN_ZCL_CMD) || !fn->hasCluster) &&
                fn->fn != DDF_FN_SCRIPTED)
                continue;

            if (!fn->program)
            {
                if (fn->eval || fn->script)
                    model->stats.scriptsMissing++;

                continue;
            }

            if (fn->fn == DDF_FN_SCRIPTED)
            {
                deviceParseScripted(&run, fn);
                continue;
            }

            /* legacy's guard, param["eval"].toString().contains("Attr"); a script's text is its eval there too */
            if (fn->atCount == 0 &&
                DcStr_Contains(DcStr_Make(fn->program->source, fn->program->sourceLength), DC_STR("Attr")))
                continue;

            deviceParseItem(&run, fn, manufacturer);
        }

        if (run.isStateSet && r < 32)
            *stateSet |= 1u << r;
    }

    *isTaken = run.isTaken;
    return run.isAwake;
}

/* A write's run may set Item.val, the copy of the target, and nothing of the device's. */
static DcStatus deviceWriteItemSet(void *context, const char *name, const JsValue *value)
{
    DeviceRun *run = (DeviceRun *)context;
    ModelItem *item = deviceRunItem(run, name);

    if (item != run->item || DeviceParse_Set(item, value) == MODEL_ITEM_REFUSED)
        return DC_ERR_INVALID;

    return DC_OK;
}

/* The script's result as a value of type dt, as legacy's ZclAttribute::setValue takes the
   QVariant: a number, or a bool as 0 or 1, for the integer types, a string for a
   character string. */
static DcStatus deviceWriteEncode(Devices *devices, uint8_t dt, const JsValue *result, uint8_t *out, uint32_t cap,
                                  uint32_t *length)
{
    JsValue text;
    double number;

    if (dt == ZCL_TYPE_CHARACTER_STRING)
    {
        if (Js_ToString(&devices->scratch, result, &text) != DC_OK)
            return DC_ERR_INVALID;

        *length = ZclCodec_EncodeString(text.text, text.length, out, cap);

        if (*length == 0)
            return DC_ERR_INVALID;

        return DC_OK;
    }

    number = Js_ToNumber(result);

    if (Js_IsNaN(number) || number < -9.2e18 || number > 9.2e18 || (double)(int64_t)number != number)
        return DC_ERR_INVALID;

    *length = ZclCodec_EncodeInteger(dt, (int64_t)number, out, cap);

    if (*length == 0)
        return DC_ERR_INVALID;

    return DC_OK;
}

DcStatus DeviceParse_WriteValue(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *target,
                               const DdfFunction *fn, uint8_t *out, uint32_t cap, uint32_t *length)
{
    Model *model = devices->model;
    ArenaMark mark = Arena_Mark(&devices->scratch);
    DeviceRun run;
    JsHost host;
    JsValue result;
    JsError error;
    DcStatus status;
    uint32_t i;

    if (!fn->program || !fn->hasDt)
        return DC_ERR_INVALID;

    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = model;
    run.device = device;
    run.resource = resource;
    run.item = target;
    Dc_memset(&host, 0, sizeof(host));
    host.context = &run;
    host.hasItem = 1;
    host.srcEp = 255;
    host.clusterId = 0xffff;

    for (i = 0; i < device->endpointCount && i < JS_ENDPOINTS_MAX; i++)
        host.endpoints[i] = device->endpoints[i];

    host.endpointCount = i;
    host.itemGet = deviceItemGet;
    host.itemSet = deviceWriteItemSet;
    host.hasCluster = deviceHasCluster;

    model->stats.scriptRuns++;
    status = Js_Run(fn->program, &host, &devices->scratch, &result, &error);

    if (status == DC_OK)
        status = deviceWriteEncode(devices, fn->dt, &result, out, cap, length);
    else if (status == DC_ERR_NO_SPACE)
        model->stats.scriptsOutOfSpace++;
    else
        model->stats.scriptErrors++;

    Arena_Rewind(&devices->scratch, mark);
    return status;
}

/* A command's run: an item as it is to be, known only when heard or the target of an open request. */
static DcStatus deviceCommandItemGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    DeviceRun *run = (DeviceRun *)context;
    DeviceCommandScope *scope = run->scope;
    const ModelItem *item = deviceRunItem(run, name);
    uint32_t index = (uint32_t)(item - &run->model->items[run->resource->firstItem]);

    if (index < scope->expectedCount && scope->expected[index])
        return DeviceParse_Get(scope->expected[index], arena, out);

    /* a static item, a capability, is never heard and always known */
    if (!item->isHeard && !item->isStatic)
    {
        scope->isUnknownRead = 1;
        return DC_ERR_NOT_FOUND;
    }

    return DeviceParse_Get(item, arena, out);
}

static DcStatus deviceCommandItemSet(void *context, const char *name, const JsValue *value)
{
    (void)context;
    (void)name;
    (void)value;

    /* a command's expression sets nothing */
    return DC_ERR_INVALID;
}

static DcStatus deviceCommandParamGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    const DeviceRun *run = (const DeviceRun *)context;
    const DdfCommand *command = run->scope->command;
    uint32_t i;

    (void)arena;

    for (i = 0; i < command->paramCount; i++)
    {
        if (Dc_streq(DcAtoms_Text(run->model->atoms, command->params[i].name).text, name))
        {
            *out = run->scope->params[i];
            return DC_OK;
        }
    }

    return DC_ERR_NOT_FOUND;
}

static DcStatus deviceCommandRun(DeviceRun *run, const JsProgram *program, JsValue *result)
{
    JsHost host;
    JsError error;
    DcStatus status;
    uint32_t i;

    Dc_memset(&host, 0, sizeof(host));
    host.context = run;
    host.hasItem = 1;
    host.hasParam = 1;
    host.srcEp = 255;
    host.clusterId = 0xffff;

    for (i = 0; i < run->device->endpointCount && i < JS_ENDPOINTS_MAX; i++)
        host.endpoints[i] = run->device->endpoints[i];

    host.endpointCount = i;
    host.itemGet = deviceCommandItemGet;
    host.itemSet = deviceCommandItemSet;
    host.paramGet = deviceCommandParamGet;
    host.hasCluster = deviceHasCluster;
    run->model->stats.scriptRuns++;
    status = Js_Run(program, &host, &run->devices->scratch, result, &error);

    if (run->scope->isUnknownRead)
        return DC_ERR_NOT_FOUND;

    if (status == DC_ERR_NO_SPACE)
        run->model->stats.scriptsOutOfSpace++;
    else if (status != DC_OK)
        run->model->stats.scriptErrors++;

    return status;
}

DcStatus DeviceParse_CommandTarget(Devices *devices, ModelDevice *device, ModelResource *resource, uint32_t itemIndex,
                                  const DdfTarget *target, DeviceCommandScope *scope, ModelItem *out)
{
    Model *model = devices->model;
    ArenaMark mark = Arena_Mark(&devices->scratch);
    DeviceRun run;
    JsValue result;
    DcStatus status;

    if (!target->program)
        return DC_ERR_INVALID;

    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = model;
    run.device = device;
    run.resource = resource;
    run.item = &model->items[resource->firstItem + itemIndex];
    run.scope = scope;
    status = deviceCommandRun(&run, target->program, &result);

    if (status == DC_OK && DeviceParse_Set(out, &result) == MODEL_ITEM_REFUSED)
        status = DC_ERR_INVALID;

    Arena_Rewind(&devices->scratch, mark);
    return status;
}

static int deviceHexDigit(char c, uint8_t *out)
{
    if (c >= '0' && c <= '9')
        *out = (uint8_t)(c - '0');
    else if (c >= 'a' && c <= 'f')
        *out = (uint8_t)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F')
        *out = (uint8_t)(c - 'A' + 10);
    else
        return 0;

    return 1;
}

/* QByteArray::fromHex: read from the end, two digits an octet, a lone first digit an
   octet of its own; other characters skipped. */
static DcStatus deviceFromHex(const char *text, uint32_t length, uint8_t *out, uint32_t cap, uint32_t *written)
{
    uint8_t octets[NET_ASDU_MAX];
    uint32_t count = 0;
    uint32_t digits = 0;
    uint8_t digit;
    uint8_t octet = 0;
    uint32_t i;

    for (i = length; i > 0; i--)
    {
        if (!deviceHexDigit(text[i - 1], &digit))
            continue;

        if (digits % 2 == 0)
            octet = digit;
        else
            octet = (uint8_t)(octet | (digit << 4));

        digits++;

        if (digits % 2 == 0)
        {
            if (count == sizeof(octets))
                return DC_ERR_NO_SPACE;

            octets[count++] = octet;
        }
    }

    if (digits % 2 == 1)
    {
        if (count == sizeof(octets))
            return DC_ERR_NO_SPACE;

        octets[count++] = octet;
    }

    if (count > cap)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < count; i++)
        out[i] = octets[count - 1 - i];

    *written = count;
    return DC_OK;
}

/* A scripted function's read or write script, Param the function's fields and what the run holds; its result
   read as hex into out. */
static DcStatus deviceScriptedText(DeviceRun *run, const JsProgram *program, uint8_t *out, uint32_t cap,
                                   uint32_t *length)
{
    JsHost host;
    JsValue result;
    JsValue text;
    JsError error;
    DcStatus status;

    Dc_memset(&host, 0, sizeof(host));
    host.context = run;
    host.hasParam = 1;
    host.srcEp = 255;
    host.clusterId = 0xffff;
    host.paramGet = deviceScriptedParamGet;
    run->model->stats.functionScriptRuns++;
    status = Js_Run(program, &host, &run->devices->scratch, &result, &error);

    if (status == DC_ERR_NO_SPACE)
        run->model->stats.scriptsOutOfSpace++;
    else if (status != DC_OK)
        run->model->stats.scriptErrors++;

    /* undefined, legacy's write not made, is no payload */
    if (status == DC_OK && (result.type == JS_UNDEFINED || result.type == JS_NULL))
        return DC_ERR_INVALID;

    if (status == DC_OK && Js_ToString(&run->devices->scratch, &result, &text) != DC_OK)
        status = DC_ERR_NO_SPACE;

    if (status == DC_OK)
        status = deviceFromHex(text.text, text.length, out, cap, length);

    if (status == DC_ERR_NO_SPACE)
        status = DC_ERR_INVALID;

    return status;
}

DcStatus DeviceParse_ScriptedWrite(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *target,
                                   const DdfFunction *fn, const DdfFunction *frame, uint8_t sequence, uint8_t *out,
                                   uint32_t cap, uint32_t *length)
{
    Model *model = devices->model;
    ArenaMark mark = Arena_Mark(&devices->scratch);
    DeviceRun run;
    JsHost host;
    JsError error;
    DcStatus status;
    uint32_t i;

    *length = 0;

    if (!fn->program || !frame->program)
        return DC_ERR_INVALID;

    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = model;
    run.device = device;
    run.resource = resource;
    run.item = target;
    Dc_memset(&host, 0, sizeof(host));
    host.context = &run;
    host.hasItem = 1;
    host.srcEp = 255;
    host.clusterId = 0xffff;

    for (i = 0; i < device->endpointCount && i < JS_ENDPOINTS_MAX; i++)
        host.endpoints[i] = device->endpoints[i];

    host.endpointCount = i;
    host.itemGet = deviceItemGet;
    host.itemSet = deviceWriteItemSet;
    host.hasCluster = deviceHasCluster;
    model->stats.scriptRuns++;
    status = Js_Run(fn->program, &host, &devices->scratch, &run.scriptedValue, &error);

    if (status == DC_ERR_NO_SPACE)
        model->stats.scriptsOutOfSpace++;
    else if (status != DC_OK)
        model->stats.scriptErrors++;

    if (status == DC_OK)
    {
        run.scripted = fn;
        run.hasScriptedValue = 1;
        run.hasSequence = 1;
        run.sequence = sequence;
        status = deviceScriptedText(&run, frame->program, out, cap, length);
    }

    Arena_Rewind(&devices->scratch, mark);
    return status;
}

DcStatus DeviceParse_ScriptedRead(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                  const DdfFunction *fn, const DdfFunction *frame, uint8_t sequence, uint8_t *out,
                                  uint32_t cap, uint32_t *length)
{
    ArenaMark mark;
    DeviceRun run;
    DcStatus status;

    *length = 0;

    if (!frame->program)
        return DC_OK;

    mark = Arena_Mark(&devices->scratch);
    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = devices->model;
    run.device = device;
    run.resource = resource;
    run.item = item;
    run.scripted = fn;
    run.hasSequence = 1;
    run.sequence = sequence;
    status = deviceScriptedText(&run, frame->program, out, cap, length);
    Arena_Rewind(&devices->scratch, mark);
    return status;
}

DcStatus DeviceParse_CommandText(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                 const DdfFunction *fn, uint8_t *out, uint32_t cap, uint32_t *length)
{
    Model *model = devices->model;
    ArenaMark mark;
    DeviceRun run;
    JsHost host;
    JsValue result;
    JsValue text;
    JsError error;
    DcStatus status;
    uint32_t i;

    *length = 0;

    if (!fn->eval && !fn->script)
        return DC_OK;

    if (!fn->program)
        return DC_ERR_INVALID;

    mark = Arena_Mark(&devices->scratch);
    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = model;
    run.device = device;
    run.resource = resource;
    run.item = item;
    Dc_memset(&host, 0, sizeof(host));
    host.context = &run;
    host.hasItem = 1;
    host.srcEp = 255;
    host.clusterId = 0xffff;

    for (i = 0; i < device->endpointCount && i < JS_ENDPOINTS_MAX; i++)
        host.endpoints[i] = device->endpoints[i];

    host.endpointCount = i;
    host.itemGet = deviceItemGet;
    host.itemSet = deviceWriteItemSet;
    host.hasCluster = deviceHasCluster;
    model->stats.scriptRuns++;
    status = Js_Run(fn->program, &host, &devices->scratch, &result, &error);

    if (status == DC_ERR_NO_SPACE)
        model->stats.scriptsOutOfSpace++;
    else if (status != DC_OK)
        model->stats.scriptErrors++;

    if (status == DC_OK && Js_ToString(&devices->scratch, &result, &text) != DC_OK)
        status = DC_ERR_NO_SPACE;

    if (status == DC_OK)
        status = deviceFromHex(text.text, text.length, out, cap, length);

    if (status == DC_ERR_NO_SPACE)
        status = DC_ERR_INVALID;

    Arena_Rewind(&devices->scratch, mark);
    return status;
}

DcStatus DeviceParse_CommandPayload(Devices *devices, ModelDevice *device, ModelResource *resource,
                                   DeviceCommandScope *scope, uint8_t *out, uint32_t cap, uint32_t *length)
{
    Model *model = devices->model;
    const DdfCommand *command = scope->command;
    ArenaMark mark;
    DeviceRun run;
    JsValue result;
    JsValue text;
    DcStatus status;

    *length = 0;

    if (!command->send.program && !command->send.eval && !command->send.script)
    {
        if (!command->payload)
            return DC_OK;

        return deviceFromHex(command->payload, Dc_strnlen(command->payload, 2 * NET_ASDU_MAX + 2), out, cap, length);
    }

    if (!command->send.program)
        return DC_ERR_INVALID;

    mark = Arena_Mark(&devices->scratch);
    Dc_memset(&run, 0, sizeof(run));
    run.devices = devices;
    run.model = model;
    run.device = device;
    run.resource = resource;
    /* its Item the first target, as legacy's write function sees the item at its target */
    run.item = &model->items[resource->firstItem + scope->sendItem];
    run.scope = scope;
    status = deviceCommandRun(&run, command->send.program, &result);

    if (status == DC_OK && Js_ToString(&devices->scratch, &result, &text) != DC_OK)
        status = DC_ERR_NO_SPACE;

    if (status == DC_OK)
        status = deviceFromHex(text.text, text.length, out, cap, length);

    Arena_Rewind(&devices->scratch, mark);
    return status;
}
