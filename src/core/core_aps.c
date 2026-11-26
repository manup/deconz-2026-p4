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
#include "core_aps.h"

void CoreAps_Init(CoreApsRequests *requests)
{
    Dc_memset(requests, 0, sizeof(*requests));
}

static void coreApsRemove(CoreApsRequests *requests, uint32_t at)
{
    uint32_t i;

    for (i = at + 1; i < requests->count; i++)
    {
        requests->tags[i - 1] = requests->tags[i];
        requests->pending[i - 1] = requests->pending[i];
    }

    requests->count--;
}

void CoreAps_Request(CoreApsRequests *requests, const NetDataRequest *request, uint32_t nowMs)
{
    CoreAps *aps;

    if (requests->count == CORE_APS_PENDING_MAX)
    {
        coreApsRemove(requests, 0);
        requests->dropped++;
    }

    aps = &requests->pending[requests->count];
    Dc_memset(aps, 0, sizeof(*aps));
    aps->atMs = nowMs;
    aps->dst = request->dstAddress;
    aps->clusterId = request->clusterId;
    aps->profileId = request->profileId;
    aps->isRequest = 1;
    aps->isGroup = request->dstAddrMode == NET_ADDR_MODE_GROUP;
    requests->tags[requests->count] = request->tag;
    requests->count++;
}

int CoreAps_Confirm(CoreApsRequests *requests, const NetDataConfirm *confirm, CoreAps *out)
{
    uint32_t i;

    /* the oldest of its tag and destination: a tag may come again, for another step */
    for (i = 0; i < requests->count; i++)
    {
        if (requests->tags[i] == confirm->tag && requests->pending[i].dst == confirm->dstAddress)
        {
            *out = requests->pending[i];
            out->isOk = confirm->status == NET_CONFIRM_SUCCESS;
            coreApsRemove(requests, i);
            return 1;
        }
    }

    return 0;
}

void CoreAps_Indication(const NetDataIndication *indication, uint32_t nowMs, CoreAps *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->atMs = nowMs;
    out->src = indication->srcAddress;
    out->dst = indication->dstAddress;
    out->clusterId = indication->clusterId;
    out->profileId = indication->profileId;
    out->isGroup = indication->dstAddrMode == NET_ADDR_MODE_GROUP;
    out->isOk = 1;
    out->lqi = indication->linkQuality;
}
