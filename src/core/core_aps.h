/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_APS_H
#define CORE_APS_H

/* The APS indications the model receives and the requests it sends, as the web app's
   network map shows them (docs/internal/network-map-plan.md): an indication at once, a
   request once its confirm says whether it was delivered. Pure; the caller's struct. */

#include <stdint.h>
#include "net_types.h"

#define CORE_APS_PENDING_MAX 16         /* sent, their confirm awaited: the requests out are a handful */

typedef struct CoreAps
{
    uint32_t atMs;                      /* received, or sent */
    uint16_t src;
    uint16_t dst;                       /* a group's id when isGroup */
    uint16_t clusterId;
    uint16_t profileId;
    uint8_t isRequest;                  /* 0: an indication */
    uint8_t isGroup;
    uint8_t isOk;                       /* a request's: delivered */
    uint8_t lqi;                        /* an indication's */
} CoreAps;

typedef struct CoreApsRequests
{
    uint32_t count;
    uint16_t tags[CORE_APS_PENDING_MAX];
    CoreAps pending[CORE_APS_PENDING_MAX];
    uint32_t dropped;                   /* the oldest sent, let go for a newer when full */
} CoreApsRequests;

void CoreAps_Init(CoreApsRequests *requests);

/* request sent at nowMs, its confirm awaited. */
void CoreAps_Request(CoreApsRequests *requests, const NetDataRequest *request, uint32_t nowMs);

/* 1 and the request that confirm is of, as delivered or not; 0 for none awaited. */
int CoreAps_Confirm(CoreApsRequests *requests, const NetDataConfirm *confirm, CoreAps *out);

/* indication, received at nowMs. */
void CoreAps_Indication(const NetDataIndication *indication, uint32_t nowMs, CoreAps *out);

#endif /* CORE_APS_H */
