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


typedef struct DeviceMatchRun
{
    Devices *devices;
    ModelDevice *device;
} DeviceMatchRun;

static DdfMatchVerdict deviceMatchTest(void *context, uint32_t entry)
{
    DeviceMatchRun *run = (DeviceMatchRun *)context;
    const DdfDevice *ddf = 0;

    if (DdfLoad_Device(run->devices->ddfLoad, entry, &ddf) != DC_OK)
        return DDF_MATCH_REFUSED;

    if (DeviceParse_MatchExpr(run->devices, run->device, ddf->matchExpr))
        return DDF_MATCH_TRUE;

    return DDF_MATCH_FALSE;
}

/* The DDFs asked for the device's manufacturer and model, when it named both, each
   matchexpr evaluated against the device as it is now, and the one chosen compiled: one
   that cannot be gives way to the next. */
void DeviceMatch_Match(Devices *devices, ModelDevice *device)
{
    DeviceState *state = Device_StateOf(devices, device);
    const DdfDevice *ddf = 0;
    DeviceMatchRun run;

    if (!devices->ddfIndex || device->manufacturer == 0 || device->model == 0)
        return;

    run.devices = devices;
    run.device = device;
    DdfIndex_MatchAtoms(devices->ddfIndex, device->manufacturer, device->model, devices->ddfStatusMask, deviceMatchTest, &run,
                        &state->ddf);

    while (state->ddf.hasChoice && DdfLoad_Device(devices->ddfLoad, state->ddf.chosen, &ddf) != DC_OK)
        DdfIndex_RefuseChosen(devices->ddfIndex, &state->ddf);

    state->isMatched = 1;
}

/* The first endpoint serving the cluster as a server, the hint's when it does, as legacy's
   DEV_ResolveDestinationEndpoint resolves endpoint 0 without a frame control; 0: none. */
static uint8_t deviceServerEndpoint(const ModelDevice *device, uint8_t hint, uint16_t cluster)
{
    uint8_t endpoint = 0;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < device->simpleCount; i++)
    {
        for (j = 0; j < device->simple[i].inputCount; j++)
        {
            if (device->simple[i].inputClusters[j] != cluster)
                continue;

            if (device->simple[i].endpoint == hint)
                return hint;

            if (endpoint == 0)
                endpoint = device->simple[i].endpoint;
        }
    }

    return endpoint;
}

/* One item a matchexpr reads, by its generic item's read function, once. */
static void deviceAddMatchRead(Devices *devices, ModelDevice *device, DcAtom name)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    const DdfItem *item = DdfGeneric_Item(devices->generic, name);
    const DdfFunction *fn;
    DeviceMatchRead *read;
    uint8_t hint = 0;
    uint32_t i;

    if (!item)
        return;

    fn = &item->read;

    if (fn->fn != DDF_FN_ZCL_ATTR || !fn->hasCluster || fn->atCount == 0)
        return;

    for (i = 0; i < state->matchReadCount; i++)
    {
        if (state->matchReads[i].name == name)
            return;
    }

    if (fn->hasEp && fn->ep != DDF_EP_AUTO && fn->ep != DDF_EP_ANY)
        hint = fn->ep;

    if (deviceServerEndpoint(device, hint, fn->cluster) == 0)
        return;

    if (state->matchReadCount >= DEVICE_MATCH_READ_MAX)
    {
        model->stats.matchReadsDropped++;
        return;
    }

    read = &state->matchReads[state->matchReadCount];
    state->matchReadCount++;
    read->name = name;
    read->endpoint = deviceServerEndpoint(device, hint, fn->cluster);
    read->cluster = fn->cluster;
    read->attribute = fn->at[0];
    read->mf = 0;

    if (fn->hasMf)
        read->mf = fn->mf;
}

/* What the interview reads before the match: the
   device's own zone type, when a matchexpr of a DDF of its manufacturer and model names
   it, where it serves IAS Zone; those DDFs are compiled to tell. Its OTA version is not
   read: it comes with its Query Next Image Request (DeviceMatch_OtaFrame). */
void DeviceMatch_Reads(Devices *devices, ModelDevice *device)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    const DdfDevice *ddf = 0;
    DdfMatch match;
    uint32_t i;
    uint32_t j;

    state->matchReadCount = 0;

    if (!devices->ddfIndex || !devices->generic || device->manufacturer == 0 || device->model == 0)
        return;

    DdfIndex_MatchAtoms(devices->ddfIndex, device->manufacturer, device->model, devices->ddfStatusMask, 0, 0, &match);

    for (i = 0; i < match.count; i++)
    {
        if (!DdfIndex_MatchExpr(devices->ddfIndex, match.candidates[i]) ||
            DdfLoad_Device(devices->ddfLoad, match.candidates[i], &ddf) != DC_OK)
            continue;

        for (j = 0; j < ddf->matchItemCount; j++)
        {
            if (ddf->matchItems[j] == model->names.zoneType)
                deviceAddMatchRead(devices, device, ddf->matchItems[j]);
        }
    }
}

/* A zone type read before the match, set on the device's own item and kept with its endpoint. */
static void deviceTakeMatchValue(Devices *devices, ModelDevice *device, const DeviceMatchRead *read, uint64_t value)
{
    Model *model = devices->model;

    model->stats.matchReadsValued++;
    device->zoneType = (uint16_t)value;
    device->hasZoneType = device->zoneType != 0;
    device->zoneTypeEndpoint = read->endpoint;
}

/* The answer to a read before the match: the attribute's value, or a refusal, which is
   an answer too and leaves the item as it was. */
int DeviceMatch_ReadItem(Devices *devices, ModelDevice *device, const NetDataIndication *indication,
                              InterviewEvent *event)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    const DeviceMatchRead *read = &state->matchReads[state->interview.readIndex];
    ZclCodecRecord records[ZCL_CODEC_RECORD_MAX];
    const uint8_t *payload;
    ZclCodecHeader header;
    uint32_t length;
    uint32_t count = 0;
    uint32_t i;

    if (indication->srcEndpoint != read->endpoint ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != (uint8_t)state->interview.step || (header.frameControl & ZCL_FC_CLUSTER_SPECIFIC) != 0)
        return 0;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;
    event->isSuccess = 1;

    if (header.command == ZCL_CMD_DEFAULT_RESPONSE && length >= 2 && payload[0] == ZCL_CMD_READ_ATTRIBUTES)
        return 1;

    if (header.command != ZCL_CMD_READ_ATTRIBUTES_RESPONSE)
        return 0;

    if (ZclCodec_ParseReadResponse(payload, length, records, ZCL_CODEC_RECORD_MAX, &count) != DC_OK)
    {
        model->stats.answersMalformed++;
        event->isSuccess = 0;
        return 1;
    }

    for (i = 0; i < count; i++)
    {
        if (records[i].attributeId == read->attribute && records[i].status == 0 && records[i].length <= 8)
            deviceTakeMatchValue(devices, device, read, ZclCodec_Unsigned(records[i].value, records[i].length));
    }

    return 1;
}

/* The values of the device's items heard, to be given to the same items of the same
   sub-devices of its new resources, as legacy's reload reads them back from zll.db. */
static void deviceCarryItems(Devices *devices, const ModelDevice *device, ModelKeptDevice *remade)
{
    Model *model = devices->model;
    const ModelResource *resource;
    const ModelItem *item;
    ModelKeptItem *kept;
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    uint32_t length;
    uint32_t r;
    uint32_t i;

    remade->items = devices->remadeItems;
    remade->itemCount = 0;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount && remade->itemCount < MODEL_KEEP_ITEMS_WRITE_MAX; i++)
        {
            item = &model->items[resource->firstItem + i];

            if (!item->isHeard || !Model_IsKeptType(model, item))
                continue;

            length = ModelItem_Text(item, value, sizeof(value));
            kept = &devices->remadeItems[remade->itemCount];
            Dc_memset(kept, 0, sizeof(*kept));
            kept->endpoint = resource->endpoint;
            kept->hasCluster = resource->hasCluster;
            kept->cluster = resource->cluster;
            kept->timestampS = item->changedAtS;
            (void)DC_TEXT_SET(kept->name, DcAtoms_Text(model->atoms, item->def->name));
            (void)DC_TEXT_SET(kept->value, DcStr_Make(value, length));
            remade->itemCount++;
        }
    }
}

/* The DDF asked again, as legacy's REventDDFReload asks it when the OTA version of a device
   with a DDF changed: another chosen, its resources are made again from it, its groups kept. */
static void deviceRematch(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    int hadChoice = state->ddf.hasChoice;
    uint32_t chosen = state->ddf.chosen;
    int isKept;

    if (device->resourceCount == 0)
        return;

    DeviceMatch_Match(devices, device);

    if (state->ddf.hasChoice == hadChoice && state->ddf.chosen == chosen)
        return;

    isKept = Device_Keep(devices, device, &devices->remade);

    if (isKept)
        deviceCarryItems(devices, device, &devices->remade);

    Device_ReleaseResources(devices, device);
    model->stats.ddfsRematched++;

    if (isKept)
        Device_MakeResources(devices, device, &devices->remade, nowMs);
    else
        Device_MakeResources(devices, device, 0, nowMs);

    DeviceBind_Start(devices, device, nowMs);
}

/* An OTA version from the device: told and kept once in a run, and when it changed the DDF
   asked again. */
static void deviceTakeOtaVersion(Devices *devices, ModelDevice *device, uint8_t endpoint, uint32_t version,
                                 uint32_t nowMs)
{
    Model *model = devices->model;
    int isChanged = device->otaVersion != version;

    if (!isChanged && device->otaVersionEndpoint != 0)
        return;

    device->otaVersion = version;
    device->otaVersionEndpoint = endpoint;
    Model_Tell(model, MODEL_EVENT_OTA_VERSION, device, device->ieee);

    if (isChanged)
        deviceRematch(devices, device, nowMs);
}

/* The device's OTA version from the frames that carry it, as legacy's de_otau takes it: a
   Query Next Image Request, which zcl_server answers, or a Read Attributes Response of its
   current file version; a version of 0 is none. 1 when the frame was one of them. */
int DeviceMatch_OtaFrame(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    ZclCodecRecord records[ZCL_CODEC_RECORD_MAX];
    ZclCodecHeader header;
    const uint8_t *payload;
    uint32_t length;
    uint32_t count = 0;
    uint32_t version = 0;
    uint32_t i;

    if (indication->profileId == ZDP_PROFILE || indication->clusterId != ZCL_CLUSTER_OTA_UPGRADE ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK)
        return 0;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    if ((header.frameControl & (ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT)) == ZCL_FC_CLUSTER_SPECIFIC &&
        header.command == ZCL_CMD_OTA_QUERY_NEXT_IMAGE_REQUEST)
    {
        /* field control, manufacturer, image type, file version, and a hardware version when the field says so */
        if (length >= 9 && ((payload[0] & 0x01) == 0 || length >= 11))
            version = (uint32_t)ZclCodec_Unsigned(payload + 5, 4);
    }
    else if ((header.frameControl & ZCL_FC_CLUSTER_SPECIFIC) == 0 && header.command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE &&
             ZclCodec_ParseReadResponse(payload, length, records, ZCL_CODEC_RECORD_MAX, &count) == DC_OK)
    {
        for (i = 0; i < count; i++)
        {
            if (records[i].attributeId == ZCL_ATTR_OTA_CURRENT_FILE_VERSION && records[i].status == 0 &&
                records[i].type == ZCL_TYPE_UINT32 && records[i].length == 4)
                version = (uint32_t)ZclCodec_Unsigned(records[i].value, 4);
        }
    }
    else
    {
        return 0;
    }

    if (version != 0)
        deviceTakeOtaVersion(devices, device, indication->srcEndpoint, version, nowMs);

    return 1;
}
