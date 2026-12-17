/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "zdp_mgmt_lqi.h"
#include "dc_deadline.h"
#include "dc_mem.h"

/* a device's index an owner below the coordinator's */
typedef char zdpMgmtLqiFit[1 - 2 * (MODEL_DEVICE_MAX >= MODEL_NEIGHBOR_COORDINATOR)];

/* A router the round reads: one interviewed as a router, and reachable. */
static int zdpMgmtLqiIsRouter(const ModelDevice *device)
{
    return device->isUsed && device->hasNodeDesc && !device->isUnreachable &&
           ZdpCodec_LogicalType(device->nodeDesc) == ZDP_LOGICAL_TYPE_ROUTER;
}

static void zdpMgmtLqiFinish(ZdpMgmtLqi *lqi, int isRead, uint32_t nowMs)
{
    if (isRead)
    {
        ModelNeighbors_Replace(&lqi->model->neighbors, lqi->owner, lqi->records, lqi->count, lqi->model->wallMs);
        lqi->tablesRead++;
    }
    else
    {
        lqi->tablesFailed++;
    }

    lqi->isReading = 0;
    lqi->nextAtMs = nowMs + ZDP_MGMT_LQI_EVERY_MS;
}

/* The page from startIndex asked of the owner. */
static void zdpMgmtLqiAsk(ZdpMgmtLqi *lqi, uint32_t nowMs)
{
    ZigbeeApsDataRequest request;

    lqi->sequence = Apsde_NextZdpSequence(lqi->apsde);
    Apsde_ZdpUnicast(&request, lqi->address, ZDP_MGMT_LQI_REQ, 0);
    request.asduLength = (uint16_t)ZdpCodec_MgmtLqiReq(lqi->sequence, lqi->startIndex, request.asdu, ZIGBEE_ASDU_MAX);
    lqi->deadlineMs = nowMs + ZDP_MGMT_LQI_ANSWER_MS;

    if (Apsde_DataRequest(lqi->apsde, APSDE_OWNER_MGMT_LQI, lqi->sequence, &request) != DC_OK)
        zdpMgmtLqiFinish(lqi, 0, nowMs);
}

/* The next to read after the cursor: the coordinator, then each router in turn. 0 when
   there is none. */
static int zdpMgmtLqiNext(ZdpMgmtLqi *lqi)
{
    const ModelDevice *device;
    uint32_t tried;
    uint32_t at;

    for (tried = 0; tried <= MODEL_DEVICE_MAX; tried++)
    {
        at = lqi->cursor;
        lqi->cursor = (lqi->cursor + 1) % (MODEL_DEVICE_MAX + 1);

        if (at == 0)
        {
            lqi->owner = MODEL_NEIGHBOR_COORDINATOR;
            lqi->address = ZIGBEE_COORDINATOR_ADDRESS;
            return 1;
        }

        device = &lqi->model->devices[at - 1];

        if (zdpMgmtLqiIsRouter(device))
        {
            lqi->owner = (uint16_t)(at - 1);
            lqi->address = device->networkAddress;
            return 1;
        }
    }

    return 0;
}

void ZdpMgmtLqi_Init(ZdpMgmtLqi *lqi, Model *model, Apsde *apsde)
{
    Dc_memset(lqi, 0, sizeof(*lqi));
    lqi->model = model;
    lqi->apsde = apsde;
}

void ZdpMgmtLqi_Start(ZdpMgmtLqi *lqi, uint32_t nowMs)
{
    if (lqi->isScheduled)
        return;

    lqi->isScheduled = 1;
    lqi->isReading = 0;
    lqi->nextAtMs = nowMs + ZDP_MGMT_LQI_FIRST_MS;
}

void ZdpMgmtLqi_Stop(ZdpMgmtLqi *lqi)
{
    lqi->isScheduled = 0;
    lqi->isReading = 0;
}

int ZdpMgmtLqi_NextDeadline(const ZdpMgmtLqi *lqi, uint32_t *atMs)
{
    if (!lqi->isScheduled)
        return 0;

    *atMs = lqi->nextAtMs;

    if (lqi->isReading)
        *atMs = lqi->deadlineMs;

    return 1;
}

void ZdpMgmtLqi_Turn(ZdpMgmtLqi *lqi, uint32_t nowMs)
{
    if (!lqi->isScheduled)
        return;

    if (lqi->isReading)
    {
        if (DcDeadline_IsReached(lqi->deadlineMs, nowMs))
            zdpMgmtLqiFinish(lqi, 0, nowMs);

        return;
    }

    if (!DcDeadline_IsReached(lqi->nextAtMs, nowMs))
        return;

    if (Apsde_IsBusy(lqi->apsde))
    {
        lqi->nextAtMs = nowMs + ZDP_MGMT_LQI_BUSY_MS;
        return;
    }

    if (!zdpMgmtLqiNext(lqi))
    {
        lqi->nextAtMs = nowMs + ZDP_MGMT_LQI_EVERY_MS;
        return;
    }

    lqi->isReading = 1;
    lqi->startIndex = 0;
    lqi->pages = 0;
    lqi->count = 0;
    zdpMgmtLqiAsk(lqi, nowMs);
}

void ZdpMgmtLqi_OnIndication(ZdpMgmtLqi *lqi, const ApsdeIndication *indication, uint32_t nowMs)
{
    ZdpCodecMgmtLqiRsp table;
    uint32_t i;

    if (indication->aps->profileId != ZDP_PROFILE || indication->aps->clusterId != ZDP_MGMT_LQI_RSP)
        return;

    /* none but the round asks for one: a stale or a stray one is dropped */
    if (!lqi->isReading || indication->aps->srcAddress != lqi->address ||
        ZdpCodec_ParseMgmtLqiRsp(indication->aps->asdu, indication->aps->asduLength, &table) != DC_OK ||
        table.sequence != lqi->sequence)
        return;

    if (table.isMalformed)
        lqi->model->stats.answersMalformed++;

    if (table.status != ZDP_STATUS_SUCCESS || (table.isMalformed && table.recordCount == 0))
    {
        zdpMgmtLqiFinish(lqi, 0, nowMs);
        return;
    }

    for (i = 0; i < table.recordCount && lqi->count < ZDP_MGMT_LQI_RECORD_MAX; i++)
    {
        lqi->records[lqi->count] = table.records[i];
        lqi->count++;
    }

    lqi->startIndex = (uint8_t)(lqi->startIndex + table.recordCount);
    lqi->pages++;

    if (table.recordCount == 0 || lqi->startIndex >= table.entries || lqi->count >= ZDP_MGMT_LQI_RECORD_MAX ||
        lqi->pages >= ZDP_MGMT_LQI_PAGES_MAX)
    {
        zdpMgmtLqiFinish(lqi, 1, nowMs);
        return;
    }

    zdpMgmtLqiAsk(lqi, nowMs);
}

void ZdpMgmtLqi_OnConfirm(ZdpMgmtLqi *lqi, uint32_t ownerTag, const ZigbeeApsDataConfirm *confirm, uint32_t nowMs)
{
    /* a page not sent ends the read; one sent waits for its answer */
    if (lqi->isReading && ownerTag == lqi->sequence && confirm->status != ZIGBEE_CONFIRM_SUCCESS)
        zdpMgmtLqiFinish(lqi, 0, nowMs);
}
