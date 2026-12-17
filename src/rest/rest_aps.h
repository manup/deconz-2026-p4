/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_APS_H
#define REST_APS_H

/* The APS events on deCONZ v2's event stream, p4's own: a socket asks for them with {"aps": true},
   and only it gets them, at most REST_APS_PER_S a second, the rest dropped and counted. Pure; the
   caller's struct. */

#include <stdint.h>
#include "dc_str.h"
#include "json_write.h"
#include "zigbee_types.h"

#define REST_APS_MAX 16u                /* waiting for the next event's place */
#define REST_APS_PER_S 20u
#define REST_APS_STALE_MS 2000u         /* one waiting longer is dropped: a map shows what goes on now */
#define REST_APS_TEXT_MAX 256u          /* one event's JSON */
#define REST_APS_AWAITED_MAX 16u
#define REST_APS_CONFIRM_WITHIN_MS 10000u

typedef struct RestApsEvent
{
    uint32_t atMs;                      /* received, or sent */
    uint16_t src;
    uint16_t dst;                       /* a group's id when isGroup */
    uint16_t clusterId;
    uint16_t profileId;
    uint8_t isRequest;
    uint8_t isGroup;
    uint8_t isDelivered;
    uint8_t lqi;
} RestApsEvent;

typedef struct RestApsAwaited
{
    uint32_t tag;
    RestApsEvent event;
} RestApsAwaited;

typedef struct RestAps
{
    int isWanted;
    uint32_t awaitedCount;
    RestApsAwaited awaited[REST_APS_AWAITED_MAX];
    uint32_t awaitedRefused;
    uint32_t head;
    uint32_t count;
    RestApsEvent waiting[REST_APS_MAX];
    uint32_t keptMs[REST_APS_MAX];      /* when each was kept: a request is told at its confirm, long after */
    uint32_t windowMs;                  /* the second the rate is counted in began */
    uint32_t inWindow;
    uint32_t dropped;                   /* past the rate, the room, or stale */
} RestAps;

void RestAps_Init(RestAps *events);

/* Wanted or not, as a socket asks; not wanted, what was kept is let go. */
void RestAps_Want(RestAps *events, int isWanted);

/* A request sent at nowMs, its confirm awaited; one awaited longer than
   REST_APS_CONFIRM_WITHIN_MS let go, and one refused when REST_APS_AWAITED_MAX are, counted. */
void RestAps_Sent(RestAps *events, const ZigbeeApsDataRequest *request, uint32_t nowMs);
/* 1 and the request awaited of confirm's tag and destination, the oldest. */
int RestAps_Confirmed(RestAps *events, const ZigbeeApsDataConfirm *confirm, RestApsEvent *out);
void RestAps_Received(const ZigbeeApsDataIndication *indication, uint32_t nowMs, RestApsEvent *out);

/* aps kept for its event at nowMs; 0 when dropped: past the rate, or no room. */
int RestAps_Add(RestAps *events, const RestApsEvent *aps, uint32_t nowMs);

/* The oldest kept no longer than REST_APS_STALE_MS before nowMs, the stale ones
   dropped; 0 when none waits. */
const RestApsEvent *RestAps_Oldest(RestAps *events, uint32_t nowMs);
void RestAps_Pop(RestAps *events);

/* aps's event: {"at": ms since startMs, "cluster", "dst", "e": "aps_ind" (received) or
   "aps_req" (sent), "group", "lqi" or "ok", "profile", "src", "t": "event"}, addresses and
   ids in hex; group only when it is one's. */
void RestAps_Event(const RestApsEvent *aps, uint32_t startMs, JsonWrite *out);

#endif /* REST_APS_H */
