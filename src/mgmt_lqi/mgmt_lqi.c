/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "mgmt_lqi.h"
#include "dc_deadline.h"
#include "dc_mem.h"

/* a device's index an owner below the coordinator's */
typedef char mgmtLqiFit[1 - 2 * (MODEL_DEVICE_MAX >= MODEL_NEIGHBOR_COORDINATOR)];

/* A router the round reads: one interviewed as a router, and reachable. */
static int mgmtLqiIsRouter(const ModelDevice *device)
{
    return device->isUsed && device->hasNodeDesc && !device->isUnreachable &&
           ZdpCodec_LogicalType(device->nodeDesc) == ZDP_LOGICAL_TYPE_ROUTER;
}

static void mgmtLqiFinish(MgmtLqi *lqi, int isRead, uint32_t nowMs)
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
    lqi->nextAtMs = nowMs + MGMT_LQI_EVERY_MS;
}

/* The page from startIndex asked of the owner. */
static void mgmtLqiAsk(MgmtLqi *lqi, uint32_t nowMs)
{
    ZigbeeApsDataRequest request;

    lqi->sequence = Apsde_NextZdpSequence(lqi->apsde);
    Apsde_ZdpUnicast(&request, lqi->address, ZDP_MGMT_LQI_REQ);
    request.asduLength = (uint16_t)ZdpCodec_MgmtLqiReq(lqi->sequence, lqi->startIndex, request.asdu, ZIGBEE_ASDU_MAX);
    lqi->deadlineMs = nowMs + MGMT_LQI_ANSWER_MS;

    if (Apsde_DataRequest(lqi->apsde, APSDE_OWNER_MGMT_LQI, lqi->sequence, &request) != DC_OK)
        mgmtLqiFinish(lqi, 0, nowMs);
}

/* The next to read after the cursor: the coordinator, then each router in turn. 0 when
   there is none. */
static int mgmtLqiNext(MgmtLqi *lqi)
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
            lqi->address = 0x0000;
            return 1;
        }

        device = &lqi->model->devices[at - 1];

        if (mgmtLqiIsRouter(device))
        {
            lqi->owner = (uint16_t)(at - 1);
            lqi->address = device->networkAddress;
            return 1;
        }
    }

    return 0;
}

void MgmtLqi_Init(MgmtLqi *lqi, Model *model, Apsde *apsde)
{
    Dc_memset(lqi, 0, sizeof(*lqi));
    lqi->model = model;
    lqi->apsde = apsde;
}

void MgmtLqi_Start(MgmtLqi *lqi, uint32_t nowMs)
{
    if (lqi->isScheduled)
        return;

    lqi->isScheduled = 1;
    lqi->isReading = 0;
    lqi->nextAtMs = nowMs + MGMT_LQI_FIRST_MS;
}

void MgmtLqi_Stop(MgmtLqi *lqi)
{
    lqi->isScheduled = 0;
    lqi->isReading = 0;
}

int MgmtLqi_NextDeadline(const MgmtLqi *lqi, uint32_t *atMs)
{
    if (!lqi->isScheduled)
        return 0;

    *atMs = lqi->nextAtMs;

    if (lqi->isReading)
        *atMs = lqi->deadlineMs;

    return 1;
}

void MgmtLqi_Turn(MgmtLqi *lqi, uint32_t nowMs)
{
    if (!lqi->isScheduled)
        return;

    if (lqi->isReading)
    {
        if (DcDeadline_IsReached(lqi->deadlineMs, nowMs))
            mgmtLqiFinish(lqi, 0, nowMs);

        return;
    }

    if (!DcDeadline_IsReached(lqi->nextAtMs, nowMs))
        return;

    if (Apsde_IsBusy(lqi->apsde))
    {
        lqi->nextAtMs = nowMs + MGMT_LQI_BUSY_MS;
        return;
    }

    if (!mgmtLqiNext(lqi))
    {
        lqi->nextAtMs = nowMs + MGMT_LQI_EVERY_MS;
        return;
    }

    lqi->isReading = 1;
    lqi->startIndex = 0;
    lqi->pages = 0;
    lqi->count = 0;
    mgmtLqiAsk(lqi, nowMs);
}

int MgmtLqi_OnIndication(MgmtLqi *lqi, const ZigbeeApsDataIndication *indication, uint32_t nowMs)
{
    ZdpCodecMgmtLqiRsp table;
    uint32_t i;

    if (indication->profileId != ZDP_PROFILE || indication->clusterId != ZDP_MGMT_LQI_RSP)
        return 0;

    /* none but the round asks for one: a stale or a stray one is dropped */
    if (!lqi->isReading || indication->srcAddress != lqi->address ||
        ZdpCodec_ParseMgmtLqiRsp(indication->asdu, indication->asduLength, &table) != DC_OK ||
        table.sequence != lqi->sequence)
        return 1;

    if (table.isMalformed)
        lqi->model->stats.answersMalformed++;

    if (table.status != ZDP_STATUS_SUCCESS || (table.isMalformed && table.recordCount == 0))
    {
        mgmtLqiFinish(lqi, 0, nowMs);
        return 1;
    }

    for (i = 0; i < table.recordCount && lqi->count < MGMT_LQI_RECORD_MAX; i++)
    {
        lqi->records[lqi->count] = table.records[i];
        lqi->count++;
    }

    lqi->startIndex = (uint8_t)(lqi->startIndex + table.recordCount);
    lqi->pages++;

    if (table.recordCount == 0 || lqi->startIndex >= table.entries || lqi->count >= MGMT_LQI_RECORD_MAX ||
        lqi->pages >= MGMT_LQI_PAGES_MAX)
    {
        mgmtLqiFinish(lqi, 1, nowMs);
        return 1;
    }

    mgmtLqiAsk(lqi, nowMs);
    return 1;
}

void MgmtLqi_OnConfirm(MgmtLqi *lqi, uint32_t ownerTag, const ZigbeeApsDataConfirm *confirm, uint32_t nowMs)
{
    /* a page not sent ends the read; one sent waits for its answer */
    if (lqi->isReading && ownerTag == lqi->sequence && confirm->status != ZIGBEE_CONFIRM_SUCCESS)
        mgmtLqiFinish(lqi, 0, nowMs);
}
