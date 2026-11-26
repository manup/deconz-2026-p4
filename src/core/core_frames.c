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
#include "core_frames.h"

void CoreFrames_Init(CoreFrames *frames)
{
    Dc_memset(frames, 0, sizeof(*frames));
}

static void coreFramesRemove(CoreFrames *frames, uint32_t at)
{
    uint32_t i;

    for (i = at + 1; i < frames->count; i++)
    {
        frames->tags[i - 1] = frames->tags[i];
        frames->pending[i - 1] = frames->pending[i];
    }

    frames->count--;
}

void CoreFrames_Sent(CoreFrames *frames, const NetDataRequest *request, uint32_t nowMs)
{
    CoreFrame *frame;

    if (frames->count == CORE_FRAMES_PENDING_MAX)
    {
        coreFramesRemove(frames, 0);
        frames->dropped++;
    }

    frame = &frames->pending[frames->count];
    Dc_memset(frame, 0, sizeof(*frame));
    frame->atMs = nowMs;
    frame->dst = request->dstAddress;
    frame->clusterId = request->clusterId;
    frame->profileId = request->profileId;
    frame->isTx = 1;
    frame->isGroup = request->dstAddrMode == NET_ADDR_MODE_GROUP;
    frames->tags[frames->count] = request->tag;
    frames->count++;
}

int CoreFrames_Confirmed(CoreFrames *frames, const NetDataConfirm *confirm, CoreFrame *out)
{
    uint32_t i;

    /* the oldest of its tag and destination: a tag may come again, for another step */
    for (i = 0; i < frames->count; i++)
    {
        if (frames->tags[i] == confirm->tag && frames->pending[i].dst == confirm->dstAddress)
        {
            *out = frames->pending[i];
            out->isOk = confirm->status == NET_CONFIRM_SUCCESS;
            coreFramesRemove(frames, i);
            return 1;
        }
    }

    return 0;
}

void CoreFrames_Received(const NetDataIndication *indication, uint32_t nowMs, CoreFrame *out)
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
