/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_FRAMES_H
#define CORE_FRAMES_H

/* The APS frames the model receives and sends, as the web app's network map shows them
   (docs/internal/network-map-plan.md): a frame received at once, one sent once its
   confirm says whether it was delivered. Pure; the caller's struct. */

#include <stdint.h>
#include "net_types.h"

#define CORE_FRAMES_PENDING_MAX 16      /* sent, their confirm awaited: the requests out are a handful */

typedef struct CoreFrame
{
    uint32_t atMs;                      /* received, or sent */
    uint16_t src;
    uint16_t dst;                       /* a group's id when isGroup */
    uint16_t clusterId;
    uint16_t profileId;
    uint8_t isTx;
    uint8_t isGroup;
    uint8_t isOk;                       /* a sent one's: delivered */
    uint8_t lqi;                        /* a received one's */
} CoreFrame;

typedef struct CoreFrames
{
    uint32_t count;
    uint16_t tags[CORE_FRAMES_PENDING_MAX];
    CoreFrame pending[CORE_FRAMES_PENDING_MAX];
    uint32_t dropped;                   /* the oldest sent, let go for a newer when full */
} CoreFrames;

void CoreFrames_Init(CoreFrames *frames);

/* request sent at nowMs, its confirm awaited. */
void CoreFrames_Sent(CoreFrames *frames, const NetDataRequest *request, uint32_t nowMs);

/* 1 and the frame sent that confirm is of, as delivered or not; 0 for none awaited. */
int CoreFrames_Confirmed(CoreFrames *frames, const NetDataConfirm *confirm, CoreFrame *out);

/* indication as a frame received at nowMs. */
void CoreFrames_Received(const NetDataIndication *indication, uint32_t nowMs, CoreFrame *out);

#endif /* CORE_FRAMES_H */
