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
#include "device.h"
#include "device_inner.h"
#include "device_parse.h"
#include "device_tag.h"

DC_STATIC_ASSERT(deviceSlotFitsTag, MODEL_DEVICE_MAX <= DEVICE_TAG_DEVICE_MAX);

void Device_Init(Devices *devices, Model *model, const DeviceSink *sink)
{
    Dc_memset(devices, 0, sizeof(*devices));
    devices->model = model;
    devices->sink = *sink;
    (void)Arena_Init(&devices->scratch, devices->scratchStorage, sizeof(devices->scratchStorage));
    (void)DcAtoms_Add(model->atoms, DC_STR("state/presence"), &devices->names.presence);
    (void)DcAtoms_Add(model->atoms, DC_STR("state/vibration"), &devices->names.vibration);
    (void)DcAtoms_Add(model->atoms, DC_STR("config/duration"), &devices->names.duration);
    (void)DcAtoms_Add(model->atoms, DC_STR("config/offset"), &devices->names.offset);
    (void)DcAtoms_Add(model->atoms, DC_STR("state/temperature"), &devices->names.temperature);
    (void)DcAtoms_Add(model->atoms, DC_STR("state/humidity"), &devices->names.humidity);
}

DeviceState *Device_StateOf(Devices *devices, const ModelDevice *device)
{
    return &devices->states[Model_IndexOf(devices->model, device)];
}

const DeviceState *Device_StateOfConst(const Devices *devices, const ModelDevice *device)
{
    return &devices->states[Model_IndexOf(devices->model, device)];
}

DeviceItem *Device_ItemOf(Devices *devices, const ModelItem *item)
{
    return &devices->items[item - devices->model->items];
}

const DeviceItem *Device_ItemOfConst(const Devices *devices, const ModelItem *item)
{
    return &devices->items[item - devices->model->items];
}

const DdfItem *Device_DdfItem(const Devices *devices, const ModelItem *item)
{
    return devices->items[item - devices->model->items].ddf;
}

const DdfSubDevice *Device_SubDeviceOf(const Devices *devices, const ModelResource *resource)
{
    return devices->subDevices[resource - devices->model->resources];
}

int Device_IsItemWritten(const Devices *devices, const ModelItem *item)
{
    const DdfItem *ddf = Device_DdfItem(devices, item);

    return ddf && ddf->write.fn != DDF_FN_ABSENT && ddf->write.fn != DDF_FN_NONE;
}

int Device_IsItemFromDevice(const Devices *devices, const ModelItem *item)
{
    const DdfItem *ddf = Device_DdfItem(devices, item);

    if (item->isReference)
        return 1;

    return ddf && ((ddf->parse.fn != DDF_FN_ABSENT && ddf->parse.fn != DDF_FN_NONE) ||
                   (ddf->read.fn != DDF_FN_ABSENT && ddf->read.fn != DDF_FN_NONE));
}

ModelItemResult Device_SetItem(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                               const ModelValue *value)
{
    Model *model = devices->model;
    ModelItemResult result;
    ModelEvent event;
    int64_t previous = item->number;

    if (item->isReference)
        return MODEL_ITEM_REFUSED;

    result = ModelItem_Set(item, value);

    if (result == MODEL_ITEM_REFUSED)
        return result;

    /* kept as legacy's setValue marks it, at the wall clock's time of its last change */
    item->isStoreDue = 1;

    if (result == MODEL_ITEM_CHANGED || item->changedAtS == 0)
        item->changedAtS = (int64_t)(model->wallMs / 1000u);

    item->setAtS = (int64_t)(model->wallMs / 1000u);

    if (result == MODEL_ITEM_CHANGED)
        item->isChangedSinceKept = 1;

    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_EVENT_ITEM_SET;
    event.device = device;
    event.ieee = device->ieee;
    event.resource = resource;
    event.item = item;
    event.previous = previous;

    if (result == MODEL_ITEM_CHANGED)
        event.type = MODEL_EVENT_ITEM_CHANGED;

    if (model->sink.event)
        model->sink.event(model->sink.context, &event);

    DeviceSensor_ClientSet(devices, device, resource, item, previous);
    return result;
}

ModelItemResult Device_SetHeard(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                const ModelValue *value, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelItemResult result;
    ModelEvent event;
    int64_t previous = item->number;

    if (item->isReference)
        return MODEL_ITEM_REFUSED;

    result = ModelItem_Set(item, value);

    if (result == MODEL_ITEM_REFUSED)
        return result;

    item->isHeard = 1;
    item->isRestored = 0;
    item->heardAtMs = nowMs;
    item->heardCount++;

    /* to be kept, as deCONZ v2's setValue marks every item set, at the wall clock's time of its last change */
    item->isStoreDue = 1;

    if (result == MODEL_ITEM_CHANGED || item->changedAtS == 0)
        item->changedAtS = (int64_t)(model->wallMs / 1000u);

    item->setAtS = (int64_t)(model->wallMs / 1000u);

    if (result == MODEL_ITEM_CHANGED)
        item->isChangedSinceKept = 1;

    DeviceSensor_Set(devices, item);
    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_EVENT_ITEM_SET;
    event.device = device;
    event.ieee = device->ieee;
    event.resource = resource;
    event.item = item;
    event.previous = previous;

    if (result == MODEL_ITEM_CHANGED)
        event.type = MODEL_EVENT_ITEM_CHANGED;

    if (model->sink.event)
        model->sink.event(model->sink.context, &event);

    return result;
}

/* An item's definition as its DDF item, merged with its item file, says it. */
static void deviceDefOf(const Devices *devices, const DdfItem *ddf, ModelItemDef *def)
{
    const char *datatype = 0;
    const char *zone = 0;
    uint32_t interval = 0;
    uint32_t i;

    if (ddf->datatype != 0)
        datatype = DcAtoms_Text(devices->model->atoms, ddf->datatype).text;

    ModelItem_Define(def, ddf->name, datatype);
    def->access = ddf->access;
    def->isPublic = !(ddf->hasPublic && !ddf->isPublic);
    def->hasRange = ddf->hasRange;
    def->rangeMin = ddf->rangeMin;
    def->rangeMax = ddf->rangeMax;

    /* a time its file gives no format, or one of local time, is not served */
    if (def->type == MODEL_ITEM_TIME && ddf->format != 0)
    {
        if (ddf->zone != 0)
            zone = DcAtoms_Text(devices->model->atoms, ddf->zone).text;

        (void)ModelItem_DefineTime(def, DcAtoms_Text(devices->model->atoms, ddf->format).text, zone);
    }

    def->isNotKept = ddf->isNotKept;
    def->keepExceptCount = ddf->keepExceptCount;

    for (i = 0; i < ddf->keepExceptCount && i < sizeof(def->keepExcept) / sizeof(def->keepExcept[0]); i++)
        def->keepExcept[i] = ddf->keepExcept[i];

    /* a stamp of a time not served is none */
    if (ddf->stamp != 0)
    {
        if (ddf->stampInterval > 0)
            interval = (uint32_t)ddf->stampInterval;

        (void)ModelItem_DefineStamp(def, DcAtoms_Text(devices->model->atoms, ddf->stamp).text, interval);
    }
}

/* An item a resource is made with: its definition, its item file's, else one its DDF item
   makes for a name no file has, and what its DDF says of it. 0 when the definitions'
   table is full. */
/* A DDF's value as the model takes it. */
static void deviceValueOf(const DdfValue *value, ModelValue *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->number = (double)value->number;

    if (value->kind == DDF_VALUE_BOOL)
        out->kind = MODEL_VALUE_BOOL;
    else if (value->kind == DDF_VALUE_NUMBER)
        out->kind = MODEL_VALUE_NUMBER;
    else if (value->kind == DDF_VALUE_STRING && value->text)
    {
        out->kind = MODEL_VALUE_STRING;
        out->text = DcStr_Bounded(value->text, MODEL_ITEM_TEXT_MAX);
    }
}

static int deviceSpecOf(Devices *devices, const DdfItem *ddf, ModelItemSpec *spec)
{
    ModelItemDef def;

    Dc_memset(spec, 0, sizeof(*spec));
    spec->def = Model_ItemDef(devices->model, ddf->name);

    if (!spec->def)
    {
        deviceDefOf(devices, ddf, &def);
        spec->def = Model_DefineItem(devices->model, &def);
    }

    if (!spec->def)
        return 0;

    spec->isPublic = !(ddf->hasPublic && !ddf->isPublic);
    spec->isStatic = ddf->isStatic;
    spec->hasSource = ddf->isStatic || ddf->parse.fn != 0 || ddf->read.fn != 0 || ddf->write.fn != 0;
    spec->refreshS = ddf->refreshInterval;
    spec->hasRange = ddf->hasRange;
    spec->rangeMin = ddf->rangeMin;
    spec->rangeMax = ddf->rangeMax;
    deviceValueOf(&ddf->defaultValue, &spec->defaultValue);
    return 1;
}

/* The specs of a DDF's resources, one a sub-device, in devices' scratch: their count, 0
   when the items do not fit or one has no definition. */
static uint32_t deviceSpecs(Devices *devices, const DdfDevice *ddf)
{
    const DdfSubDevice *sub;
    ModelResourceSpec *spec;
    uint32_t items = 0;
    uint32_t i;
    uint32_t j;

    if (ddf->subDeviceCount > MODEL_RESOURCE_MAX)
        return 0;

    for (i = 0; i < ddf->subDeviceCount; i++)
    {
        sub = &ddf->subDevices[i];
        spec = &devices->specs[i];

        if (items + sub->itemCount > MODEL_ITEM_MAX)
            return 0;

        spec->type = sub->type;
        spec->isLight = sub->isLight;
        spec->endpoint = sub->endpoint;
        spec->hasCluster = sub->hasCluster;
        spec->cluster = sub->cluster;
        spec->itemCount = sub->itemCount;
        spec->items = &devices->specItems[items];

        for (j = 0; j < sub->itemCount; j++)
        {
            if (!deviceSpecOf(devices, &sub->items[j], &devices->specItems[items + j]))
                return 0;
        }

        items += sub->itemCount;
    }

    return ddf->subDeviceCount;
}

void Device_SyncAll(Devices *devices)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (devices->model->devices[i].isUsed)
            Model_SyncDevice(devices->model, &devices->model->devices[i]);
    }
}

void Device_Tell(Devices *devices, DeviceEventType type, const ModelDevice *device, uint64_t ieee)
{
    DeviceEvent event;

    if (!devices->sink.event)
        return;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.device = device;
    event.ieee = ieee;
    devices->sink.event(devices->sink.context, &event);
}

ModelDevice *Device_Add(Devices *devices, uint64_t ieee)
{
    ModelDevice *device = Model_Add(devices->model, ieee);
    DeviceState *state;

    if (!device)
        return 0;

    state = Device_StateOf(devices, device);
    Dc_memset(state, 0, sizeof(*state));
    Interview_Init(&state->interview);
    return device;
}

void Device_MakeResources(Devices *devices, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    int isRxOn = (device->capability & MODEL_CAPABILITY_RX_ON) != 0;
    const DdfDevice *ddf;
    ModelGroupList first;
    const ModelResource *resource;
    uint32_t count;
    uint32_t i;
    uint32_t j;

    if (!state->ddf.hasChoice || device->resourceCount > 0)
        return;

    ddf = DdfLoad_Compiled(devices->ddfLoad, state->ddf.chosen);

    if (!ddf)
        return;

    count = deviceSpecs(devices, ddf);

    if (count == 0 || !Model_MakeResources(model, device, devices->specs, count, kept, nowMs, &first))
        return;

    state->ddfDevice = ddf;

    for (i = 0; i < count; i++)
    {
        resource = &model->resources[device->firstResource + i];
        devices->subDevices[device->firstResource + i] = &ddf->subDevices[i];

        for (j = 0; j < resource->itemCount; j++)
        {
            Dc_memset(&devices->items[resource->firstItem + j], 0, sizeof(DeviceItem));
            devices->items[resource->firstItem + j].ddf = &ddf->subDevices[i].items[j];
        }
    }

    BindRound_Init(&state->bind, ddf, device->ieee, isRxOn);
    ItemRead_Init(&state->read, isRxOn);
    model->stats.bindingsNotMade += state->bind.dropped;

    if (first.isNamed)
        BindRound_SetGroups(&state->bind, first.groups, first.count);

    DeviceSensor_Restored(devices, device);
    Model_Tell(model, MODEL_EVENT_RESOURCES, device, device->ieee);
}

int Device_Keep(const Devices *devices, const ModelDevice *device, ModelKeptDevice *out)
{
    if (!device->isUsed || Device_StateOfConst(devices, device)->interview.state != INTERVIEW_DONE)
        return 0;

    return Model_Keep(devices->model, device, out);
}

int Device_IsDue(uint32_t deadlineMs, uint32_t nowMs)
{
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

uint8_t Device_NextSequence(Devices *devices)
{
    devices->zclSequence++;
    return devices->zclSequence;
}

DcStatus Device_SendAnswer(Devices *devices, const ModelDevice *device, NetDataRequest *request)
{
    request->tag = DeviceTag_Answer(Model_IndexOf(devices->model, device));
    return Device_Send(devices, request);
}

/* The request to the network, counted while its confirm is out, as legacy counts its
   unconfirmed APS requests. */
DcStatus Device_Send(Devices *devices, const NetDataRequest *request)
{
    Model *model = devices->model;

    if (!devices->sink.request || devices->sink.request(model->sink.context, request) != DC_OK)
        return DC_ERR_NO_SPACE;

    devices->requestsOut++;
    return DC_OK;
}

static int deviceIsRunning(const Devices *devices, const ModelDevice *device)
{
    const DeviceState *state = Device_StateOfConst(devices, device);
    uint32_t atMs;

    return Interview_Deadline(&state->interview, &atMs);
}

static int deviceIsLearned(const Devices *devices, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < devices->learnedCount; i++)
    {
        if (devices->learned[i] == ieee)
            return 1;
    }

    return 0;
}

/* A node known though the table holds no device of it; one that finds no room ends the removal of bindings to unknown nodes. */
void Device_Learn(Devices *devices, uint64_t ieee)
{
    if (ieee == 0 || deviceIsLearned(devices, ieee))
        return;

    if (devices->learnedCount >= DEVICE_LEARNED_MAX)
    {
        devices->isNodeMissed = 1;
        return;
    }

    devices->learned[devices->learnedCount] = ieee;
    devices->learnedCount++;
}

/* The table's records to a device the network does not know, while every node is known. */
uint8_t Device_UnknownMask(Devices *devices, const ZdpCodecBindTable *table)
{
    Model *model = devices->model;
    const ZdpCodecBindRecord *record;
    uint8_t mask = 0;
    uint32_t i;

    if (!devices->isNodesListed || devices->isNodeMissed)
        return 0;

    for (i = 0; i < table->recordCount && i < 8; i++)
    {
        record = &table->records[i];

        if (record->dstMode == ZDP_ADDR_MODE_IEEE && record->dstIeee != model->coordinator &&
            !Model_ByIeee(model, record->dstIeee) && !deviceIsLearned(devices, record->dstIeee))
            mask = (uint8_t)(mask | (1u << i));
    }

    return mask;
}

/* A device's resources and items out of the pools, the later ones moved down. */
void Device_ReleaseResources(Devices *devices, ModelDevice *device)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    uint32_t first = device->firstResource;
    uint32_t count = device->resourceCount;
    uint32_t firstItem;
    uint32_t items = 0;
    uint32_t i;

    if (count == 0)
        return;

    DeviceRequest_EndAll(devices, device, STATE_CHANGE_GONE, 0);
    firstItem = model->resources[first].firstItem;

    for (i = 0; i < count; i++)
        items += model->resources[first + i].itemCount;

    for (i = first + count; i < model->resourceCount; i++)
    {
        model->resources[i - count] = model->resources[i];
        model->resources[i - count].firstItem -= items;
        devices->subDevices[i - count] = devices->subDevices[i];
    }

    for (i = firstItem + items; i < model->itemCount; i++)
    {
        model->items[i - items] = model->items[i];
        devices->items[i - items] = devices->items[i];
    }

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].resourceCount > 0 && model->devices[i].firstResource > first)
        {
            model->devices[i].firstResource -= count;
            ItemRead_Moved(&devices->states[i].read, firstItem, items);
        }
    }

    model->resourceCount -= count;
    model->itemCount -= items;
    device->resourceCount = 0;
    state->ddfDevice = 0;
    ItemRead_Init(&state->read, (device->capability & MODEL_CAPABILITY_RX_ON) != 0);

    if (devices->visiting == Model_IndexOf(model, device) + 1)
        devices->visiting = 0;
}

uint8_t Device_CommandControl(const DdfFunction *fn)
{
    uint8_t control = ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_DISABLE_DEFAULT_RESPONSE;

    if (fn->hasFc)
        return fn->fc;

    if (fn->hasMf && fn->mf != 0)
        control |= ZCL_FC_MANUFACTURER_SPECIFIC;

    return control;
}

const DdfFunction *Device_FrameFunction(const Devices *devices, const DdfFunction *fn, int isWrite)
{
    const DdfFunctionFile *file = 0;
    const DdfFunction *frame;

    if (fn->fn != DDF_FN_SCRIPTED)
        return fn;

    if (devices->generic)
        file = DdfGeneric_Function(devices->generic, fn->name);

    if (!file)
        return 0;

    frame = &file->read;

    if (isWrite)
        frame = &file->write;

    if (frame->fn == DDF_FN_ABSENT || !frame->hasCluster)
        return 0;

    return frame;
}

/* The virtual sensors' types as the model's specs: each item its generic item's, its default
   the type's where it names one, hidden ones not public; one that does not fit counted. */
static void deviceDefineVirtuals(Devices *devices, const DdfGeneric *generic)
{
    const DdfVirtualType *type;
    const DdfVirtualItem *item;
    const DdfItem *ddf;
    ModelVirtualSpec spec;
    uint32_t t;
    uint32_t i;

    for (t = 0; generic && t < generic->virtualTypeCount; t++)
    {
        type = &generic->virtualTypes[t];
        Dc_memset(&spec, 0, sizeof(spec));
        spec.type = type->type;
        spec.modelId = type->modelId;
        spec.manufacturer = type->manufacturer;
        spec.swVersion = type->swVersion;

        for (i = 0; i < type->itemCount && spec.itemCount < MODEL_VIRTUAL_ITEM_MAX; i++)
        {
            item = &type->items[i];
            ddf = DdfGeneric_Item(generic, item->name);

            if (!ddf || !deviceSpecOf(devices, ddf, &spec.items[spec.itemCount]))
            {
                devices->model->stats.definitionsRefused++;
                continue;
            }

            if (item->hasDefault)
                deviceValueOf(&item->defaultValue, &spec.items[spec.itemCount].defaultValue);

            if (item->isHidden)
                spec.items[spec.itemCount].isPublic = 0;

            spec.items[spec.itemCount].hasSource = 0;
            spec.isOptional[spec.itemCount] = item->isOptional;
            spec.itemCount++;
        }

        if (!ModelVirtuals_Define(&devices->model->virtuals, &spec))
            devices->model->stats.definitionsRefused++;
    }
}

void Device_SetCommands(Devices *devices, const DdfGeneric *generic)
{
    ModelItemSpec specs[MODEL_DEVICE_ITEM_MAX];
    uint8_t sources[MODEL_DEVICE_ITEM_MAX];
    const DdfItem *item;
    ModelItemDef def;
    uint32_t count = 0;
    uint32_t i;
    int source;

    devices->generic = generic;

    for (i = 0; generic && i < generic->count; i++)
    {
        deviceDefOf(devices, &generic->items[i], &def);
        (void)Model_DefineItem(devices->model, &def);
    }

    /* the device's own resource: an item of a source the model does not know is none of it, counted */
    for (i = 0; generic && i < generic->deviceItemCount && count < MODEL_DEVICE_ITEM_MAX; i++)
    {
        item = DdfGeneric_Item(generic, generic->deviceItems[i].name);
        source = MODEL_SOURCE_NONE;

        if (generic->deviceItems[i].source != 0)
            source = Model_SourceOf(DcAtoms_Text(devices->model->atoms, generic->deviceItems[i].source));

        if (!item || source < 0 || !deviceSpecOf(devices, item, &specs[count]))
        {
            devices->model->stats.definitionsRefused++;
            continue;
        }

        sources[count] = (uint8_t)source;
        count++;
    }

    (void)Model_DefineDevice(devices->model, specs, sources, count);
    deviceDefineVirtuals(devices, generic);
}

void Device_SetDdf(Devices *devices, DdfLoad *load, uint32_t statusMask)
{
    devices->ddfIndex = load->index;
    devices->ddfLoad = load;
    devices->ddfStatusMask = statusMask;
}

static void deviceOnState(Devices *devices, const NetInfo *info, uint32_t nowMs)
{
    Model *model = devices->model;
    uint32_t i;

    devices->network = *info;

    /* the device tick runs while the network is up, its first visit a while after. Down,
       the count of requests out starts again: a stop or a failed start has confirmed
       what the network held, and a lost network still holds it, its confirms coming
       once the radio is back or the network's deadline is past */
    if (info->state != NET_STATE_UP)
    {
        devices->hasReadTick = 0;
        devices->requestsOut = 0;
        DeviceNeighbors_Stop(devices);

        for (i = 0; i < MODEL_DEVICE_MAX; i++)
        {
            ModelDevice *device = &model->devices[i];
            DeviceRequest *request;

            if (!device->isUsed || Device_StateOf(devices, device)->changeSending == 0)
                continue;

            request = &devices->requests[Device_StateOf(devices, device)->changeSending - 1];
            Device_StateOf(devices, device)->changeSending = 0;
            DeviceRequest_Event(devices, request, STATE_CHANGE_EV_NOT_SENT, nowMs);
        }
    }
    else if (!devices->hasReadTick)
    {
        devices->hasReadTick = 1;
        devices->nextVisitMs = nowMs + DEVICE_READ_BOOT_MS;
        DeviceNeighbors_Start(devices, nowMs);
    }

    if (info->state != NET_STATE_UP || info->ieee == 0 || model->coordinator == info->ieee)
        return;

    model->coordinator = info->ieee;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && devices->states[i].bind.state == BIND_ROUND_OFF)
            DeviceBind_Start(devices, &model->devices[i], nowMs);
    }

    /* a kept device not interviewed whole, as legacy's init state asks one its core can reach */
    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        ModelDevice *device = &model->devices[i];

        if (device->isUsed && device->isKept && Device_StateOf(devices, device)->interview.state == INTERVIEW_IDLE &&
            (device->capability & MODEL_CAPABILITY_RX_ON) != 0)
            DeviceInterview_Start(devices, device, nowMs);
    }
}

void Device_OnState(Devices *devices, const NetInfo *info, uint32_t nowMs)
{
    deviceOnState(devices, info, nowMs);
    Device_SyncAll(devices);
}

static void deviceOnJoined(Devices *devices, const NetJoined *joined, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device = Model_ByIeee(model, joined->ieee);
    ModelDevice *other = Model_ByAddress(model, joined->networkAddress);

    /* an address another device held is now this one's */
    if (other && other != device)
        other->networkAddress = 0xffff;

    if (!device)
    {
        device = Device_Add(devices, joined->ieee);

        if (!device)
        {
            model->stats.tableRefused++;
            devices->isNodeMissed = 1;
            Model_Tell(model, MODEL_EVENT_TABLE_FULL, 0, joined->ieee);
            return;
        }

        device->networkAddress = joined->networkAddress;
        device->capability = joined->capability;
        device->isAnnounced = 1;
        device->isHeard = 1;
        Model_Tell(model, MODEL_EVENT_ADDED, device, device->ieee);
        DeviceInterview_Start(devices, device, nowMs);
        return;
    }

    device->networkAddress = joined->networkAddress;
    device->capability = joined->capability;
    device->isAnnounced = 1;
    device->isHeard = 1;
    DeviceStamp_Device(devices, device, MODEL_STAMP_ANNOUNCED, nowMs);
    Device_Tell(devices, DEVICE_EVENT_ANNOUNCED, device, device->ieee);
    DeviceInterview_Start(devices, device, nowMs);

    /* as legacy's device starts over at an announcement: its bindings checked afresh, every report read back */
    if (device->resourceCount > 0)
        DeviceBind_Start(devices, device, nowMs);
}

void Device_OnJoined(Devices *devices, const NetJoined *joined, uint32_t nowMs)
{
    deviceOnJoined(devices, joined, nowMs);
    Device_SyncAll(devices);
}

/* A frame or a poll from an address no device of the table holds, whose sender the network knows by its
   IEEE address, ieee: a device it holds at another address, or one it does not hold yet, which enters
   it, as a node legacy's core adds becomes a device. 0 for one the
   network does not know either, ieee 0. */
static ModelDevice *deviceHeard(Devices *devices, uint16_t address, uint64_t ieee)
{
    Model *model = devices->model;
    ModelDevice *device;

    if (ieee == 0 || ieee == model->coordinator)
        return 0;

    device = Model_ByIeee(model, ieee);

    if (device)
    {
        device->networkAddress = address;
        Model_Tell(model, MODEL_EVENT_ADDRESS, device, ieee);
        return device;
    }

    device = Device_Add(devices, ieee);

    if (!device)
    {
        model->stats.tableRefused++;
        devices->isNodeMissed = 1;
        return 0;
    }

    device->networkAddress = address;
    model->stats.devicesHeard++;
    Device_Tell(devices, DEVICE_EVENT_HEARD, device, ieee);
    return device;
}

/* Heard, so awake: one not interviewed yet, or whose interview failed, is asked now, as legacy's init
   state asks on an awake event. */
static void deviceAwake(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    device->isHeard = 1;
    device->heardMs = nowMs;

    if (Device_StateOf(devices, device)->interview.state == INTERVIEW_IDLE || Device_StateOf(devices, device)->interview.state == INTERVIEW_FAILED)
        DeviceInterview_Start(devices, device, nowMs);
}

/* The frame and what became of it, for its Default Response; *deviceOut its sender, 0 when unknown. */
static ZclCodecTaken deviceOnIndication(Devices *devices, const NetDataIndication *indication, uint32_t nowMs,
                                        ModelDevice **deviceOut)
{
    Model *model = devices->model;
    ModelDevice *device = Model_ByAddress(model, indication->srcAddress);
    InterviewEvent event;
    ZclCodecTaken taken = ZCL_CODEC_NOT_TAKEN;
    int isAnswer = 0;
    int isTaken = 0;
    int isOta;
    int isAwake;
    uint32_t stateSet = 0;
    uint32_t r;
    DeviceState *state;

    if (!device && indication->srcAddrMode == NET_ADDR_MODE_IEEE)
        device = deviceHeard(devices, indication->srcAddress, indication->srcExtAddress);

    *deviceOut = device;

    /* a neighbour table's page, the coordinator's from its own address, which is no device */
    if (DeviceNeighbors_Answer(devices, indication, nowMs) && !device)
        return ZCL_CODEC_ANSWERED;

    if (!device)
    {
        model->stats.indicationsUnknown++;
        return ZCL_CODEC_NOT_TAKEN;
    }

    device->framesIn++;
    deviceAwake(devices, device, nowMs);
    DeviceRead_Heard(devices, device, 0, nowMs);

    /* legacy's rx() of a frame through the DDFs: a device profile frame is none */
    if (indication->profileId != ZDP_PROFILE)
        DeviceStamp_Device(devices, device, MODEL_STAMP_HEARD, nowMs);
    Dc_memset(&event, 0, sizeof(event));
    event.type = INTERVIEW_EV_ANSWER;
    event.nowMs = nowMs;
    state = Device_StateOf(devices, device);
    event.step = state->interview.step;

    /* a device profile answer is a response cluster; Basic's is no device profile frame */
    if (deviceIsRunning(devices, device) && indication->clusterId == state->awaitedCluster)
    {
        if (indication->profileId == ZDP_PROFILE && (state->awaitedCluster & ZDP_RESPONSE) != 0)
            isAnswer = DeviceInterview_ReadZdp(devices, device, indication, &event);
        else if (indication->profileId != ZDP_PROFILE && state->interview.state == INTERVIEW_READ)
            isAnswer = DeviceMatch_ReadItem(devices, device, indication, &event);
        else if (indication->profileId != ZDP_PROFILE && state->awaitedCluster == ZCL_CLUSTER_BASIC)
            isAnswer = DeviceInterview_ReadBasic(devices, device, indication, &event);
    }

    isOta = DeviceMatch_OtaFrame(devices, device, indication, nowMs);

    if (!isAnswer && device->resourceCount == 0)
    {
        if (!isOta)
            model->stats.answersUnmatched++;

        return taken;
    }

    if (isAnswer)
        DeviceInterview_Handle(devices, device, &event);

    if (!isAnswer && BindRound_IsRunning(&state->bind))
        (void)DeviceBind_Answer(devices, device, indication, nowMs);

    isAwake = DeviceParse_Indication(devices, device, indication, nowMs, &stateSet, &isTaken);

    if (isTaken)
        taken = ZCL_CODEC_TAKEN;

    DeviceSensor_Arm(devices, device);

    /* legacy's lastupdated, once a frame for each sub-device whose state/ items it set, changed or not */
    for (r = 0; stateSet != 0 && r < device->resourceCount && r < 32; r++)
    {
        if ((stateSet & (1u << r)) != 0)
            DeviceStamp_Resource(devices, &model->resources[device->firstResource + r], MODEL_STAMP_STATE, nowMs);
    }

    if (!isAnswer)
        DeviceRead_Answer(devices, device, indication, nowMs);

    /* a request's verdicts: the device's answer to its write, and the values it set */
    DeviceRequest_Answer(devices, device, indication, nowMs);
    DeviceRequest_Heard(devices, device, nowMs);

    /* a device heard is awake: a round due while its receiver slept starts now */
    DeviceBind_Tell(devices, device, BIND_ROUND_EV_AWAKE, nowMs);

    /* heard, it may be sent to: a sleeper's request goes now, before its reads */
    DeviceRequest_Turn(devices, device, nowMs);

    /* legacy's awake for reads: an item marked awake set, or Power Configuration's frame */
    if (isAwake || (indication->profileId == ZCL_PROFILE_HA && indication->clusterId == ZCL_CLUSTER_POWER_CONFIGURATION))
        DeviceRead_Heard(devices, device, 1, nowMs);

    return taken;
}

ZclCodecTaken Device_OnIndication(Devices *devices, const NetDataIndication *indication, uint32_t nowMs)
{
    ModelDevice *device = 0;
    ZclCodecTaken taken = deviceOnIndication(devices, indication, nowMs, &device);

    Device_SyncAll(devices);
    return taken;
}

static void deviceOnPolled(Devices *devices, const NetPolled *polled, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device = Model_ByAddress(model, polled->networkAddress);
    DeviceState *state;

    if (!device)
        device = deviceHeard(devices, polled->networkAddress, polled->ieee);

    if (!device)
    {
        model->stats.pollsUnknown++;
        return;
    }

    model->stats.polls++;

    /* legacy's rx() of a MAC Data Request, as handleMacDataRequest takes it */
    DeviceStamp_Device(devices, device, MODEL_STAMP_HEARD, nowMs);

    state = Device_StateOf(devices, device);
    if (!state->isPolled)
    {
        state->isPolled = 1;
        Device_Tell(devices, DEVICE_EVENT_POLLED, device, device->ieee);
    }

    deviceAwake(devices, device, nowMs);
    DeviceBind_Tell(devices, device, BIND_ROUND_EV_AWAKE, nowMs);
    DeviceRequest_Turn(devices, device, nowMs);
    DeviceRead_Heard(devices, device, 1, nowMs);
}

void Device_OnPolled(Devices *devices, const NetPolled *polled, uint32_t nowMs)
{
    deviceOnPolled(devices, polled, nowMs);
    Device_SyncAll(devices);
}

static void deviceOnConfirm(Devices *devices, const NetDataConfirm *confirm, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceTagParts tag;
    ModelDevice *device;
    InterviewEvent event;

    DeviceTag_Read(confirm->tag, &tag);

    /* every confirm is of a request the model sent */
    if (devices->requestsOut > 0)
        devices->requestsOut--;

    /* the neighbour round's, the coordinator's too, whose slot is past the devices' */
    if (!tag.isAnswer && tag.kind == DEVICE_TAG_NEIGHBORS)
    {
        DeviceNeighbors_Confirm(devices, confirm, tag.step, nowMs);
        return;
    }

    if (tag.slot == 0 || tag.slot > MODEL_DEVICE_MAX || !model->devices[tag.slot - 1].isUsed)
    {
        model->stats.confirmsUnmatched++;
        return;
    }

    device = &model->devices[tag.slot - 1];

    /* sent, well or not; one the network never sent is no frame of it */
    if (confirm->status == NET_CONFIRM_SUCCESS)
        device->framesOut++;
    else if (confirm->status == NET_CONFIRM_FAILED || confirm->status == NET_CONFIRM_TIMEOUT)
    {
        device->framesOut++;
        device->framesFailed++;
    }

    /* legacy's idle state: more than MaxIdleApsConfirmErrors failed in a row, and the
       device is not reachable; any confirm that went well starts the count again */
    if (confirm->status == NET_CONFIRM_SUCCESS)
        Device_StateOf(devices, device)->confirmsFailed = 0;
    else if (confirm->status == NET_CONFIRM_FAILED || confirm->status == NET_CONFIRM_TIMEOUT)
        Device_StateOf(devices, device)->confirmsFailed++;

    if (Device_StateOf(devices, device)->confirmsFailed > DEVICE_UNREACHABLE_AFTER && !device->isUnreachable)
    {
        device->isUnreachable = 1;
        Device_StateOf(devices, device)->confirmsFailed = 0;
        model->stats.devicesUnreachable++;
        Model_Tell(model, MODEL_EVENT_UNREACHABLE, device, device->ieee);
    }

    if (tag.isAnswer)
        return;

    if (tag.kind == DEVICE_TAG_BIND)
    {
        DeviceBind_Confirm(devices, device, confirm, nowMs);
        return;
    }

    if (tag.kind == DEVICE_TAG_READ)
    {
        DeviceRead_Confirm(devices, device, confirm, nowMs);
        return;
    }

    if (tag.kind == DEVICE_TAG_CHANGE)
    {
        DeviceRequest_Confirm(devices, device, confirm, nowMs);
        return;
    }

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = Device_StateOf(devices, device)->interview.step;

    /* a confirm of an older step is handed on as one, for the interview to count */
    if (!DeviceTag_IsStep(confirm->tag, Device_StateOf(devices, device)->interview.step))
        event.step = Device_StateOf(devices, device)->interview.step + 1;

    event.type = INTERVIEW_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = INTERVIEW_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE)
        event.type = INTERVIEW_EV_BUSY;

    DeviceInterview_Handle(devices, device, &event);
}

void Device_OnConfirm(Devices *devices, const NetDataConfirm *confirm, uint32_t nowMs)
{
    deviceOnConfirm(devices, confirm, nowMs);
    Device_SyncAll(devices);
}

static void deviceOnLeft(Devices *devices, const NetLeft *left, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device = Model_ByIeee(model, left->ieee);

    /* one that comes back keeps what is known of it; a parent's report is informative only */
    if (!device || left->rejoin || left->reported)
        return;

    if (deviceIsRunning(devices, device))
        devices->running--;

    /* still known for the rest of the run, as legacy's core keeps the node: a binding to a
       light that was reset is not removed before it rejoins */
    Device_Learn(devices, device->ieee);
    Device_ReleaseResources(devices, device);
    ModelNeighbors_Forget(&model->neighbors, (uint8_t)Model_IndexOf(model, device));
    Dc_memset(device, 0, sizeof(*device));
    DeviceInterview_StartWaiting(devices, nowMs);
}

void Device_OnLeft(Devices *devices, const NetLeft *left, uint32_t nowMs)
{
    deviceOnLeft(devices, left, nowMs);
    Device_SyncAll(devices);
}

DcStatus Device_Delete(Devices *devices, uint64_t ieee, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device = Model_ByIeee(model, ieee);
    NetDataRequest request;

    if (!device)
        return DC_ERR_NOT_FOUND;

    /* asked to leave, once: a sleeper's waits at its parent for its next poll */
    Dc_memset(&request, 0, sizeof(request));
    request.tag = DeviceTag_Answer(Model_IndexOf(model, device));
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.profileId = ZDP_PROFILE;
    request.clusterId = ZDP_MGMT_LEAVE_REQ;
    request.txOptions = NET_TX_OPTION_ACK;
    request.asduLength = (uint16_t)ZdpCodec_MgmtLeaveReq(Device_NextSequence(devices), ieee, request.asdu, NET_ASDU_MAX);

    if (Device_Send(devices, &request) != DC_OK)
        model->stats.requestsRefused++;

    if (deviceIsRunning(devices, device))
        devices->running--;

    /* told while its resources are there to read, then released as one that leaves, but not
       kept as known: it is to join anew */
    Model_Tell(model, MODEL_EVENT_DELETED, device, ieee);
    Device_ReleaseResources(devices, device);
    ModelNeighbors_Forget(&model->neighbors, (uint8_t)Model_IndexOf(model, device));
    Dc_memset(device, 0, sizeof(*device));
    DeviceInterview_StartWaiting(devices, nowMs);
    Device_SyncAll(devices);
    return DC_OK;
}

static void deviceOnAddress(Devices *devices, const NetAddressChange *address)
{
    Model *model = devices->model;
    ModelDevice *device = Model_ByIeee(model, address->ieee);

    /* a node the network learnt is known, whether or not the table holds it */
    if (!device && address->reason != NET_ADDRESS_CONFLICT)
        Device_Learn(devices, address->ieee);

    if (!device || address->reason == NET_ADDRESS_CONFLICT || device->networkAddress == address->networkAddress)
        return;

    device->networkAddress = address->networkAddress;
    Model_Tell(model, MODEL_EVENT_ADDRESS, device, device->ieee);
}

void Device_OnAddress(Devices *devices, const NetAddressChange *address)
{
    deviceOnAddress(devices, address);
    Device_SyncAll(devices);
}

static void deviceTurn(Devices *devices, uint32_t nowMs)
{
    Model *model = devices->model;
    ItemReadEvent readEvent;
    InterviewEvent event;
    ModelDevice *device;
    uint32_t atMs;
    uint32_t i;
    DeviceState *state;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        state = Device_StateOf(devices, device);
        if (device->isUsed && BindRound_Deadline(&state->bind, &atMs) && Device_IsDue(atMs, nowMs))
            DeviceBind_Tell(devices, device, BIND_ROUND_EV_DEADLINE, nowMs);

        if (device->isUsed && ItemRead_Deadline(&state->read, &atMs) && Device_IsDue(atMs, nowMs))
        {
            Dc_memset(&readEvent, 0, sizeof(readEvent));
            readEvent.type = ITEM_READ_EV_DEADLINE;
            readEvent.nowMs = nowMs;
            DeviceRead_Handle(devices, device, &readEvent);
        }

        if (!device->isUsed || !Interview_Deadline(&state->interview, &atMs) || !Device_IsDue(atMs, nowMs))
            continue;

        Dc_memset(&event, 0, sizeof(event));
        event.type = INTERVIEW_EV_DEADLINE;
        event.nowMs = nowMs;
        event.step = state->interview.step;
        DeviceInterview_Handle(devices, device, &event);
    }

    for (i = 0; i < DEVICE_REQUEST_MAX; i++)
    {
        DeviceRequest *request = &devices->requests[i];

        if (request->id != 0 && StateChange_Deadline(&request->change, &atMs) && Device_IsDue(atMs, nowMs))
            DeviceRequest_Event(devices, request, STATE_CHANGE_EV_DEADLINE, nowMs);
    }

    DeviceSensor_Turn(devices, nowMs);

    /* a user waits for a request, not for a read: requests are sent first */
    DeviceRequest_Tick(devices, nowMs);
    DeviceRead_Tick(devices, nowMs);
    DeviceNeighbors_Tick(devices, nowMs);
}

void Device_Turn(Devices *devices, uint32_t nowMs)
{
    deviceTurn(devices, nowMs);
    Device_SyncAll(devices);
}

int Device_NextDeadline(const Devices *devices, uint32_t nowMs, uint32_t *atMs)
{
    const Model *model = devices->model;
    uint32_t earliest = 0;
    uint32_t deadline;
    int hasOne = 0;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && BindRound_Deadline(&devices->states[i].bind, &deadline))
        {
            if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
                earliest = deadline;

            hasOne = 1;
        }

        if (model->devices[i].isUsed && ItemRead_Deadline(&devices->states[i].read, &deadline))
        {
            if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
                earliest = deadline;

            hasOne = 1;
        }

        if (!model->devices[i].isUsed || !Interview_Deadline(&devices->states[i].interview, &deadline))
            continue;

        if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
            earliest = deadline;

        hasOne = 1;
    }

    for (i = 0; i < DEVICE_REQUEST_MAX; i++)
    {
        if (devices->requests[i].id == 0 || !StateChange_Deadline(&devices->requests[i].change, &deadline))
            continue;

        if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
            earliest = deadline;

        hasOne = 1;
    }

    if (devices->hasReadTick && (!hasOne || (int32_t)(devices->nextVisitMs - nowMs) < (int32_t)(earliest - nowMs)))
    {
        earliest = devices->nextVisitMs;
        hasOne = 1;
    }

    if (DeviceNeighbors_Deadline(devices, &deadline) &&
        (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs)))
    {
        earliest = deadline;
        hasOne = 1;
    }

    if (DeviceSensor_Deadline(devices, nowMs, &deadline) &&
        (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs)))
    {
        earliest = deadline;
        hasOne = 1;
    }

    if (hasOne)
        *atMs = earliest;

    return hasOne;
}

int Device_IsLearned(const Devices *devices, uint64_t ieee)
{
    return deviceIsLearned(devices, ieee);
}

void Device_Unlearn(Devices *devices, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < devices->learnedCount; i++)
    {
        if (devices->learned[i] == ieee)
        {
            devices->learnedCount--;
            devices->learned[i] = devices->learned[devices->learnedCount];
            return;
        }
    }
}

void Device_RestoreNodes(Devices *devices, const uint64_t *ieees, uint32_t count)
{
    Model *model = devices->model;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (!Model_ByIeee(model, ieees[i]))
            Device_Learn(devices, ieees[i]);
    }
}

void Device_KnowAllNodes(Devices *devices)
{
    devices->isNodesListed = 1;
}
