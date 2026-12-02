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
#include "device_inner.h"
#include "device_tag.h"

DC_STATIC_ASSERT(device_neighbors_outwait_held, NET_HELD_TIMEOUT_MS + NET_HELD_MARGIN_MS <= DEVICE_NEIGHBORS_ANSWER_MS);

#define DEVICE_NEIGHBORS_BUSY_MS 1000u      /* again so soon when as many requests are out as are allowed */
#define DEVICE_NODE_DESC_ROUTER 1u          /* the node descriptor's logical type (Figure 2-34) */
#define DEVICE_NODE_DESC_TYPE_MASK 0x07u

/* the coordinator's tag slot, the one past the devices', below the answer's; a device's
   index an owner below the coordinator's */
typedef char deviceNeighborsFit[1 - 2 * (MODEL_DEVICE_MAX >= DEVICE_TAG_DEVICE_MAX ||
                                         MODEL_DEVICE_MAX >= MODEL_NEIGHBOR_COORDINATOR)];

/* A router the round reads: one interviewed as a router, and reachable. */
static int deviceIsRouter(const ModelDevice *device)
{
    return device->isUsed && device->hasNodeDesc && !device->isUnreachable &&
           (device->nodeDesc[0] & DEVICE_NODE_DESC_TYPE_MASK) == DEVICE_NODE_DESC_ROUTER;
}

static void deviceFinishRound(Devices *devices, int isRead, uint32_t nowMs)
{
    DeviceNeighborRound *round = &devices->neighbors;

    if (isRead)
    {
        ModelNeighbors_Replace(&devices->model->neighbors, round->owner, round->records, round->count,
                               devices->model->wallMs);
        round->tablesRead++;
    }
    else
    {
        round->tablesFailed++;
    }

    round->isReading = 0;
    round->nextAtMs = nowMs + DEVICE_NEIGHBORS_EVERY_MS;
}

/* The page from startIndex asked of the owner, its tag the round's step. */
static void deviceAsk(Devices *devices, uint32_t nowMs)
{
    DeviceNeighborRound *round = &devices->neighbors;
    NetDataRequest request;
    uint32_t index = round->owner;

    /* the coordinator's slot the one past the devices', below the answer's */
    if (round->owner == MODEL_NEIGHBOR_COORDINATOR)
        index = MODEL_DEVICE_MAX;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = DeviceTag_Make(index, DEVICE_TAG_NEIGHBORS, round->step);
    request.isResent = 1;            /* asked again at a later round */
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = round->address;
    request.profileId = ZDP_PROFILE;
    request.clusterId = ZDP_MGMT_LQI_REQ;
    request.txOptions = NET_TX_OPTION_ACK;
    request.asduLength = (uint16_t)ZdpCodec_MgmtLqiReq(round->step, round->startIndex, request.asdu, NET_ASDU_MAX);
    round->deadlineMs = nowMs + DEVICE_NEIGHBORS_ANSWER_MS;

    if (Device_Send(devices, &request) != DC_OK)
        deviceFinishRound(devices, 0, nowMs);
}

/* The next to read after the cursor: the coordinator, then each router in turn. 0 when
   there is none. */
static int deviceNext(Devices *devices)
{
    DeviceNeighborRound *round = &devices->neighbors;
    const ModelDevice *device;
    uint32_t tried;
    uint32_t at;

    for (tried = 0; tried <= MODEL_DEVICE_MAX; tried++)
    {
        at = round->cursor;
        round->cursor = (round->cursor + 1) % (MODEL_DEVICE_MAX + 1);

        if (at == 0)
        {
            round->owner = MODEL_NEIGHBOR_COORDINATOR;
            round->address = 0x0000;
            return 1;
        }

        device = &devices->model->devices[at - 1];

        if (deviceIsRouter(device))
        {
            round->owner = (uint8_t)(at - 1);
            round->address = device->networkAddress;
            return 1;
        }
    }

    return 0;
}

void DeviceNeighbors_Start(Devices *devices, uint32_t nowMs)
{
    DeviceNeighborRound *round = &devices->neighbors;

    round->isScheduled = 1;
    round->isReading = 0;
    round->nextAtMs = nowMs + DEVICE_NEIGHBORS_FIRST_MS;
}

void DeviceNeighbors_Stop(Devices *devices)
{
    devices->neighbors.isScheduled = 0;
    devices->neighbors.isReading = 0;
}

int DeviceNeighbors_Deadline(const Devices *devices, uint32_t *atMs)
{
    const DeviceNeighborRound *round = &devices->neighbors;

    if (!round->isScheduled)
        return 0;

    *atMs = round->nextAtMs;

    if (round->isReading)
        *atMs = round->deadlineMs;

    return 1;
}

void DeviceNeighbors_Tick(Devices *devices, uint32_t nowMs)
{
    DeviceNeighborRound *round = &devices->neighbors;

    if (!round->isScheduled)
        return;

    if (round->isReading)
    {
        if (Device_IsDue(round->deadlineMs, nowMs))
            deviceFinishRound(devices, 0, nowMs);

        return;
    }

    if (!Device_IsDue(round->nextAtMs, nowMs))
        return;

    if (devices->requestsOut >= DEVICE_REQUESTS_OUT_MAX)
    {
        round->nextAtMs = nowMs + DEVICE_NEIGHBORS_BUSY_MS;
        return;
    }

    if (!deviceNext(devices))
    {
        round->nextAtMs = nowMs + DEVICE_NEIGHBORS_EVERY_MS;
        return;
    }

    round->isReading = 1;
    round->startIndex = 0;
    round->pages = 0;
    round->count = 0;
    round->step = (uint8_t)((round->step + 1u) & DEVICE_TAG_STEP_MASK);
    deviceAsk(devices, nowMs);
}

int DeviceNeighbors_Answer(Devices *devices, const NetDataIndication *indication, uint32_t nowMs)
{
    DeviceNeighborRound *round = &devices->neighbors;
    ZdpCodecLqiTable table;
    uint32_t i;

    if (indication->profileId != ZDP_PROFILE || indication->clusterId != ZDP_MGMT_LQI_RSP)
        return 0;

    /* none but the round asks for one: a stale or a stray one is dropped */
    if (!round->isReading || indication->srcAddress != round->address ||
        ZdpCodec_ParseLqiTable(indication->asdu, indication->asduLength, &table) != DC_OK ||
        table.sequence != round->step)
        return 1;

    if (table.isMalformed)
        devices->model->stats.answersMalformed++;

    if (table.status != ZDP_STATUS_SUCCESS || (table.isMalformed && table.recordCount == 0))
    {
        deviceFinishRound(devices, 0, nowMs);
        return 1;
    }

    for (i = 0; i < table.recordCount && round->count < DEVICE_NEIGHBORS_RECORD_MAX; i++)
    {
        round->records[round->count] = table.records[i];
        round->count++;
    }

    round->startIndex = (uint8_t)(round->startIndex + table.recordCount);
    round->pages++;

    if (table.recordCount == 0 || round->startIndex >= table.entries || round->count >= DEVICE_NEIGHBORS_RECORD_MAX ||
        round->pages >= DEVICE_NEIGHBORS_PAGES_MAX)
    {
        deviceFinishRound(devices, 1, nowMs);
        return 1;
    }

    round->step = (uint8_t)((round->step + 1u) & DEVICE_TAG_STEP_MASK);
    deviceAsk(devices, nowMs);
    return 1;
}

void DeviceNeighbors_Confirm(Devices *devices, const NetDataConfirm *confirm, uint32_t step, uint32_t nowMs)
{
    DeviceNeighborRound *round = &devices->neighbors;

    /* a page not sent ends the read; one sent waits for its answer */
    if (round->isReading && step == round->step && confirm->status != NET_CONFIRM_SUCCESS)
        deviceFinishRound(devices, 0, nowMs);
}
