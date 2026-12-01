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

/* The coordinator answering devices: the endpoint it
   declares, the sides of each cluster it plays, and the answers to a device's frames,
   given each after the device layer has had it: the OTA query's, and the Default
   Response. A behaviour beside the device layer; it
   sends through its sink, which the core points at the device layer's budget, so the
   two share the requests out and the ZCL sequence numbers. Pure: the time is the
   caller's. */

#include <stdint.h>
#include "dc_status.h"
#include "model.h"
#include "dc_time.h"
#include "ddf_quirks.h"
#include "net_types.h"
#include "zcl_codec.h"

#define ZCL_SERVER_ENDPOINT MODEL_ENDPOINT
#define ZCL_SERVER_NAME_MAX 32              /* a character string of Basic's, at most */
#define ZCL_SERVER_SCRATCH_BYTES 4096       /* a reply script's run: its payload's text and the steps to it */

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

/* Time's attributes (ZCL 3.12.2), as legacy's time.cpp gives them: seconds since
   2000-01-01T00:00:00Z, 0xFFFFFFFF for one not known. */
typedef struct ZclServerTime
{
    uint32_t time;                  /* UTC */
    uint8_t status;                 /* master, master zone DST, superseding; 0 when the time is not known */
    int32_t timeZone;               /* the standard offset, outside DST; legacy's the offset at the year's start */
    uint32_t dstStart;
    uint32_t dstEnd;
    int32_t dstShift;
    uint32_t standardTime;          /* time and timeZone */
    uint32_t localTime;             /* and dstShift while DST holds */
    uint32_t validUntil;            /* time and legacy's span of validity */
} ZclServerTime;

/* Time's attributes at utcS (seconds since 1970), the zone's DST transitions of that
   year found by a search, offset the zone; a time zone not known as UTC, a time before
   2000 or unknown (0) as none known. */
void ZclServer_TimeOf(int64_t utcS, DcTimeUtcOffset offset, void *context, ZclServerTime *out);

typedef struct ZclServerSink
{
    /* DC_OK when the request went to the network, an answer to device, counted in the
       device layer's budget; its tag the sink's */
    DcStatus (*send)(void *context, const ModelDevice *device, NetDataRequest *request);
    uint8_t (*nextSequence)(void *context);  /* a frame of zcl_server's own: the device layer's counter */
    void (*event)(void *context, const ZclServerEvent *event);
    uint64_t (*wallMs)(void *context);      /* the wall clock, 0 when none: Pl_WallClockMs */
    DcTimeUtcOffset utcOffset;           /* the system's time zone: Pl_UtcOffset */
    /* the alarm system's, for a keypad's IAS ACE, each 0 for none: an Arm of mode with code, whole
       when its length fits the frame, its Arm Response's notification; the keypad's panel status
       and seconds left, 0 when it is in no system; an Emergency, Fire or Panic of command heard */
    uint8_t (*aceArm)(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t mode, DcStr code,
                      int isWhole);
    int (*acePanel)(void *context, const ModelDevice *device, uint8_t *status, uint8_t *seconds);
    void (*aceAlarm)(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t command);
    void *context;
} ZclServerSink;

/* A zone's enrolment, as legacy's checkIasEnrollmentStatus walks it (ias_zone.cpp). */
typedef enum ZclServerZoneState
{
    ZCL_SERVER_ZONE_INIT = 0,
    ZCL_SERVER_ZONE_ENROLLED = 1,
    ZCL_SERVER_ZONE_READ = 2,               /* ZoneState, ZoneType and the CIE address to be read */
    ZCL_SERVER_ZONE_WAIT_READ = 3,
    ZCL_SERVER_ZONE_WRITE_CIE = 4,          /* the coordinator's address to be written */
    ZCL_SERVER_ZONE_WAIT_WRITE = 5,
    ZCL_SERVER_ZONE_DELAY_ENROLL = 6,       /* an Enroll Response due, after a delay */
    ZCL_SERVER_ZONE_ENROLL = 7,
    ZCL_SERVER_ZONE_WAIT_ENROLL = 8         /* read again, after a pause */
} ZclServerZoneState;

#define ZCL_SERVER_ZONE_PENDING_CIE 0x10    /* legacy's R_PENDING_WRITE_CIE_ADDRESS */
#define ZCL_SERVER_ZONE_PENDING_ENROLL 0x20 /* R_PENDING_ENROLL_RESPONSE */

typedef struct ZclServerZone
{
    uint8_t state;                          /* ZclServerZoneState */
    uint8_t pending;
    uint32_t sinceMs;                       /* when the state was entered */
} ZclServerZone;

/* The behaviour's state, the caller's, beside the model, which outlives it. */
typedef struct ZclServer
{
    Model *model;
    ZclServerSink sink;
    char modelId[ZCL_SERVER_NAME_MAX + 1];  /* Basic's model identifier: the RCP's name */
    char swBuild[ZCL_SERVER_NAME_MAX + 1];  /* Basic's SW build id: the program's version */
    uint8_t defaultsTold[MODEL_DEVICE_MAX]; /* the statuses of Default Responses told in this run, a bit each */
    ZclServerZone zones[MODEL_DEVICE_MAX];  /* each device's enrolment, by its index; in memory, so each run starts again */
    int64_t timeDay;                        /* the UTC day timeZone holds the zone of, its transitions searched once */
    ZclServerTime timeZone;                 /* while timeDay is not 0 */
    const DdfQuirks *quirks;                /* what a device is answered unlike every other; 0: none */
    Arena scratch;                          /* a quirk's reply script's run, rewound after it */
    uint8_t scratchStorage[ZCL_SERVER_SCRATCH_BYTES];
} ZclServer;

void ZclServer_Init(ZclServer *server, Model *model, const ZclServerSink *sink);

/* The vendor quirks, read-only, which outlive the server (ddf_quirks.h). */
void ZclServer_SetQuirks(ZclServer *server, const DdfQuirks *quirks);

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
   - Basic: a Read Attributes, client to server, as legacy's basic.cpp answers it;
   - Time: a Read Attributes, client to server, as legacy's time.cpp answers it;
   - IAS ACE: a keypad's Arm and Get Panel Status, client to server, as legacy's
     ias_ace.cpp answers them without an alarm system: not ready;
   - IAS Zone, as the zone's CIE, its client: a Zone Enroll Request answered, a Zone
     Status Change Notification taken; and the zone's enrolment moved on;
   - Poll Control, its client: a Check-in answered, no fast poll. */
void ZclServer_OnIndication(ZclServer *server, const NetDataIndication *indication, ZclCodecTaken taken,
                            uint32_t nowMs);

/* What zcl_server holds of the device of index forgotten: one deleted. */
void ZclServer_Forget(ZclServer *server, uint32_t index);

/* A zone's enrolment moved on, as legacy's checkIasEnrollmentStatus is called: on the
   zone's frames (ZclServer_OnIndication does that), on its polls while joining is open,
   when its interview is done and when its binding round is: no timer of its own, so a
   wait ends when the zone is next heard of. A device that serves no IAS Zone is left be. */
void ZclServer_Enroll(ZclServer *server, const ModelDevice *device, uint32_t nowMs);

#endif /* ZCL_SERVER_H */
