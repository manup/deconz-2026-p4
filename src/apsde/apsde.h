/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef APSDE_H
#define APSDE_H

/* The APS data service as the core thread uses it: every APSDE-DATA.request leaves
   through Apsde_DataRequest, every APSDE-DATA.confirm comes back through Apsde_OnConfirm to
   the owner its tag names, and every APSDE-DATA.indication is read once and handed to each
   receiver in turn by Apsde_OnIndication. Here are the ZCL and the ZDP sequence numbers,
   and the count of requests not yet confirmed that every sender keeps below
   APSDE_REQUESTS_OUT_MAX. Pure: the network is reached through the sink. */

#include <stdint.h>
#include "dc_status.h"
#include "zcl_codec.h"
#include "zigbee_types.h"

#define APSDE_REQUESTS_OUT_MAX 4              /* no visit, read or table round while as many wait for their confirm */
#define APSDE_OWNER_TAG_MASK 0x0fffffffu      /* the owner's part of a tag */
#define APSDE_RECEIVERS_MAX 4                /* the behaviours an indication is handed to */

/* Whose a confirm is. */
typedef enum ApsdeOwner
{
    APSDE_OWNER_NONE = 0,                     /* no one waits: a groupcast, a Mgmt_Leave_req */
    APSDE_OWNER_DEVICE_MACHINE = 1,           /* a machine of the device layer; the owner's tag a DeviceTag */
    APSDE_OWNER_DEVICE = 2,                   /* a frame to a device no machine waits on; the owner's tag its index */
    APSDE_OWNER_MGMT_LQI = 3                  /* the round of neighbour tables; the owner's tag its step */
} ApsdeOwner;

typedef struct ApsdeSink
{
    /* DC_OK when the network took the request, which it then confirms */
    DcStatus (*dataRequest)(void *context, const ZigbeeApsDataRequest *request);
    void *context;
} ApsdeSink;

/* An indication as the receivers take it: the network's, its ZCL header read once. */
typedef struct ApsdeIndication
{
    const ZigbeeApsDataIndication *aps;
    int isZcl;                              /* of a profile other than ZDP's, its ZCL header whole */
    ZclCodecHeader zcl;                     /* when isZcl */
    const uint8_t *payload;                 /* the ZCL payload, after its header, when isZcl */
    uint32_t payloadLength;
} ApsdeIndication;

/* A behaviour an indication is handed to: what it made of the frame, told what the
   receivers before it made of it, the last one deciding the frame's Default Response. */
typedef struct ApsdeReceiver
{
    ZclCodecHandling (*onIndication)(void *context, const ApsdeIndication *indication, ZclCodecHandling handling,
                                     uint32_t nowMs);
    void *context;
} ApsdeReceiver;

typedef struct ApsdeStats
{
    uint32_t requestsSent;
    uint32_t requestsRefused;               /* the network took no more */
    uint32_t confirms;
    uint32_t indications;
} ApsdeStats;

typedef struct Apsde
{
    ApsdeSink sink;
    uint32_t requestsOut;                   /* sent, not confirmed yet */
    uint8_t zclSequence;                    /* the last ZCL transaction sequence number given */
    uint8_t zdpSequence;                    /* the last ZDP transaction sequence number given */
    uint32_t receiverCount;
    ApsdeReceiver receivers[APSDE_RECEIVERS_MAX];
    ApsdeStats stats;
} Apsde;

void Apsde_Init(Apsde *apsde, const ApsdeSink *sink);

/* The next ZCL or ZDP transaction sequence number: one count each for every sender. */
uint8_t Apsde_NextZclSequence(Apsde *apsde);
uint8_t Apsde_NextZdpSequence(Apsde *apsde);

/* A request's addressing, the rest of it zeroed: a ZDP request to a node; a ZCL frame
   from the coordinator's endpoint to a node's; each APS acknowledged when isAcked, as
   deCONZ v2 asks for it at the same send. And a ZCL frame to a group, to every endpoint
   of its members, never acknowledged. */
void Apsde_ZdpUnicast(ZigbeeApsDataRequest *request, uint16_t networkAddress, uint16_t clusterId, int isAcked);
void Apsde_ZclUnicast(ZigbeeApsDataRequest *request, uint16_t networkAddress, uint8_t endpoint, uint16_t clusterId,
                    int isAcked);
void Apsde_ZclGroupcast(ZigbeeApsDataRequest *request, uint16_t group, uint16_t clusterId);

/* The request tagged for owner and sent: DC_ERR_NO_SPACE when the network takes no more. */
DcStatus Apsde_DataRequest(Apsde *apsde, ApsdeOwner owner, uint32_t ownerTag, ZigbeeApsDataRequest *request);

/* A confirm counted: its owner, and the owner's tag in *ownerTag. */
ApsdeOwner Apsde_OnConfirm(Apsde *apsde, const ZigbeeApsDataConfirm *confirm, uint32_t *ownerTag);

/* A receiver added after those before it: DC_ERR_NO_SPACE past APSDE_RECEIVERS_MAX. */
DcStatus Apsde_AddReceiver(Apsde *apsde, const ApsdeReceiver *receiver);

/* The indication's ZCL header read: what every receiver is handed. */
void Apsde_ReadIndication(const ZigbeeApsDataIndication *aps, ApsdeIndication *out);

/* The indication read once and handed to each receiver in the order they were added. */
void Apsde_OnIndication(Apsde *apsde, const ZigbeeApsDataIndication *aps, uint32_t nowMs);

/* The network down: what it held is confirmed by a stop or a failed start, or comes
   once it is back, so the count starts again. */
void Apsde_OnNetworkDown(Apsde *apsde);

/* 1 when as many requests wait for their confirm as APSDE_REQUESTS_OUT_MAX. */
int Apsde_IsBusy(const Apsde *apsde);

#endif /* APSDE_H */
