/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZDP_MGMT_LQI_H
#define ZDP_MGMT_LQI_H

/* The round of neighbour tables: the coordinator's, by its APS loopback, and each
   reachable router's in turn, read page by page by Mgmt_Lqi_req, a table replaced in the
   model once it is read whole. */

#include <stdint.h>
#include "apsde.h"
#include "model.h"
#include "zdp_codec.h"

#define ZDP_MGMT_LQI_FIRST_MS 30000             /* the first table read after the network is up */
#define ZDP_MGMT_LQI_EVERY_MS 60000             /* between two tables read */
#define ZDP_MGMT_LQI_ANSWER_MS 10000            /* a page's Mgmt_Lqi_rsp awaited */
#define ZDP_MGMT_LQI_BUSY_MS 1000               /* again so soon when as many requests are out as are allowed */
#define ZDP_MGMT_LQI_RECORD_MAX 64              /* one table's records gathered; a router lists up to some 30 */
#define ZDP_MGMT_LQI_PAGES_MAX 24               /* one table's pages asked */

typedef struct ZdpMgmtLqi
{
    Model *model;
    Apsde *apsde;
    uint8_t isScheduled;                    /* the network is up: nextAtMs holds */
    uint8_t isReading;                      /* a table is being read: deadlineMs holds */
    uint16_t owner;                         /* the one read: a device's index, or MODEL_NEIGHBOR_COORDINATOR */
    uint8_t sequence;                       /* the ZDP sequence number of the page asked, its tag too */
    uint8_t startIndex;
    uint8_t pages;
    uint16_t address;
    uint32_t cursor;                        /* the next to read: 0 the coordinator, i + 1 device i */
    uint32_t deadlineMs;
    uint32_t nextAtMs;
    uint32_t count;
    ZdpCodecNeighborRecord records[ZDP_MGMT_LQI_RECORD_MAX];
    uint32_t tablesRead;
    uint32_t tablesFailed;                  /* no answer, a refusal, or a send that failed */
} ZdpMgmtLqi;

void ZdpMgmtLqi_Init(ZdpMgmtLqi *lqi, Model *model, Apsde *apsde);

/* The round scheduled while the network is up, stopped while it is not. */
void ZdpMgmtLqi_Start(ZdpMgmtLqi *lqi, uint32_t nowMs);
void ZdpMgmtLqi_Stop(ZdpMgmtLqi *lqi);

void ZdpMgmtLqi_Turn(ZdpMgmtLqi *lqi, uint32_t nowMs);
int ZdpMgmtLqi_NextDeadline(const ZdpMgmtLqi *lqi, uint32_t *atMs);

/* 1 when the indication is a Mgmt_Lqi_rsp: taken by the round, or dropped as stale. */
int ZdpMgmtLqi_OnIndication(ZdpMgmtLqi *lqi, const ZigbeeApsDataIndication *indication, uint32_t nowMs);
/* The confirm of a page asked, its tag the page's sequence number. */
void ZdpMgmtLqi_OnConfirm(ZdpMgmtLqi *lqi, uint32_t ownerTag, const ZigbeeApsDataConfirm *confirm, uint32_t nowMs);

#endif /* ZDP_MGMT_LQI_H */
