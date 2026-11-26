/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZCL_SERVER_H
#define ZCL_SERVER_H

/* The coordinator answering devices (docs/internal/zcl-server-plan.md): the endpoint it
   declares, the sides of each cluster it plays, and the answers to a device's frames,
   given each after the device layer has had it: the OTA query's, and the Default
   Response (docs/internal/answer-parity.md). A behaviour beside the device layer; it
   sends through its sink, which the core points at the device layer's budget, so the
   two share the requests out and the ZCL sequence numbers. Pure: the time is the
   caller's. */

#include <stdint.h>
#include "dc_status.h"
#include "model.h"
#include "net.h"
#include "zcl_codec.h"

#define ZCL_SERVER_ENDPOINT MODEL_ENDPOINT
#define ZCL_SERVER_PROFILE_HA 0x0104
#define ZCL_SERVER_NAME_MAX 32              /* a character string of Basic's, at most */

/* What happened, for the core's log. */
typedef enum ZclServerEventType
{
    ZCL_SERVER_EVENT_DEFAULT_RESPONSE = 1 /* device, status, cluster, command: its first of the status in this run */
} ZclServerEventType;

typedef struct ZclServerEvent
{
    ZclServerEventType type;
    const ModelDevice *device;
    uint8_t status;
    uint16_t cluster;
    uint8_t command;
    uint8_t isClusterCommand;
} ZclServerEvent;

typedef struct ZclServerSink
{
    /* DC_OK when the request went to the network, an answer to device, counted in the
       device layer's budget; its tag the sink's */
    DcStatus (*send)(void *context, const ModelDevice *device, NetDataRequest *request);
    void (*event)(void *context, const ZclServerEvent *event);
    void *context;
} ZclServerSink;

/* The behaviour's state, the caller's, beside the model, which outlives it. */
typedef struct ZclServer
{
    Model *model;
    ZclServerSink sink;
    char modelId[ZCL_SERVER_NAME_MAX + 1];  /* Basic's model identifier: the RCP's name */
    char swBuild[ZCL_SERVER_NAME_MAX + 1];  /* Basic's SW build id: the program's version */
    uint8_t defaultsTold[MODEL_DEVICE_MAX]; /* the statuses of Default Responses told in this run, a bit each */
} ZclServer;

void ZclServer_Init(ZclServer *server, Model *model, const ZclServerSink *sink);

/* What Basic tells of the coordinator: its model identifier, legacy's the radio's name
   ("ConBee II"), and its SW build id; each cut to ZCL_SERVER_NAME_MAX octets. */
void ZclServer_SetIdentity(ZclServer *server, DcStr modelId, DcStr swBuild);

/* The coordinator's endpoint as legacy's firmware declared it: HA, a configuration tool;
   the server of Basic, On/Off, Time, OTA Upgrade and IAS ACE, the client of Power
   Configuration, Poll Control, IAS Zone and IAS WD. */
void ZclServer_Endpoint(NetEndpoint *out);

/* 1 when the coordinator's endpoint is the server of cluster. */
int ZclServer_IsServer(uint16_t cluster);

/* A frame from a device, after the device layer: taken, what it made of it. A request to
   a server the coordinator plays is answered, then the Default Response it is due:
   - OTA Upgrade: a Query Next Image Request, no image available;
   - Basic: a Read Attributes, client to server, as legacy's basic.cpp answers it. */
void ZclServer_OnIndication(ZclServer *server, const NetDataIndication *indication, ZclCodecTaken taken,
                            uint32_t nowMs);

#endif /* ZCL_SERVER_H */
