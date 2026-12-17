/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZIGBEE_H
#define ZIGBEE_H

/* One Zigbee network: phoscon_zbstack's Zb_Stack, its lifecycle, the requests it holds for
   its clients, and joining, which it opens on the coordinator and tells every router of.
   It owns the stack and the RCP and never sees devices. It knows no actor, thread or clock:
   the caller turns it with the time, hands it commands, and receives what happens through
   the sink.

   The state machine (ZigbeeState):

     IDLE --start--> STARTING --up--> UP <--back-- LOST
       |                 ^  |         |  --lost-->
       +--> SCANNING ----+  +--failed--> FAILED
     SCANNING, STARTING, UP, LOST, FAILED --stop--> STOPPING --stopped--> STOPPED

   A new network with no channel named scans first and forms on the channel chosen; a scan
   that measured nothing leaves ZIGBEE_CHANNEL_DEFAULT. */

#include <stdint.h>
#include "zb_stack.h"
#include "dc_status.h"
#include "zigbee_channel.h"
#include "zigbee_requests.h"
#include "zigbee_permit.h"
#include "zigbee_types.h"

#define ZIGBEE_ENDPOINT_MAX 4
#define ZIGBEE_KEY_OCTETS 16

typedef enum ZigbeeEventType
{
    ZIGBEE_EVENT_STATE = 1,        /* info */
    ZIGBEE_EVENT_APS_DATA_CONFIRM = 2,
    ZIGBEE_EVENT_APS_DATA_INDICATION = 3,
    ZIGBEE_EVENT_DEVICE_ANNCE = 4,
    ZIGBEE_EVENT_LEFT = 5,
    ZIGBEE_EVENT_ADDRESS = 6,
    ZIGBEE_EVENT_SCAN = 7,         /* the levels measured and the channel chosen */
    ZIGBEE_EVENT_POLLED = 8,
    ZIGBEE_EVENT_PERMIT_BROADCAST = 9,       /* a broadcast telling the routers to permit joining: sent, refused or failed */
    ZIGBEE_EVENT_PERMIT_JOINING = 10      /* how long joining now stays open */
} ZigbeeEventType;

#define ZIGBEE_SCAN_DURATION 4         /* ScanDuration (R23.1 Table 3-19): 15.36 ms x 17 per channel */

typedef struct ZigbeeScan
{
    uint32_t stackStatus;       /* ZB_ERR_UNSUPPORTED for a radio that measures nothing */
    uint8_t chosenChannel;
    uint32_t count;
    ZigbeeChannelLevel levels[ZIGBEE_CHANNEL_CANDIDATES];
} ZigbeeScan;

typedef enum ZigbeePermitOutcome
{
    ZIGBEE_PERMIT_OUTCOME_SENT = 1,
    ZIGBEE_PERMIT_OUTCOME_REFUSED,         /* the stack would not take it */
    ZIGBEE_PERMIT_OUTCOME_FAILED           /* taken, then confirmed failed */
} ZigbeePermitOutcome;

typedef struct ZigbeePermitBroadcast
{
    ZigbeePermitOutcome outcome;
    uint8_t seconds;            /* PermitDuration; 0 closes joining */
    uint32_t stackStatus;
    uint8_t apsStatus;          /* Table 2-3's, of a failed confirm */
} ZigbeePermitBroadcast;

typedef struct ZigbeeEvent
{
    ZigbeeEventType type;
    ZigbeeInfo info;
    ZigbeeApsDataConfirm confirm;
    ZigbeeApsDataIndication indication;
    ZigbeeDeviceAnnce joined;
    ZigbeeLeft left;
    ZigbeeAddressChange address;
    ZigbeeScan scan;
    ZigbeePolled polled;
    ZigbeePermitBroadcast permit;
    ZigbeePermitJoining joining;
} ZigbeeEvent;

/* A network as it is kept between runs. */
typedef struct ZigbeeSaved
{
    uint32_t channel;
    uint8_t linkKeySeed[ZIGBEE_KEY_OCTETS];
    Zb_State state;
} ZigbeeSaved;

typedef void (*ZigbeeSink)(void *context, const ZigbeeEvent *event);
/* Fills out with len secure random bytes; DC_OK when it filled them all. */
typedef DcStatus (*ZigbeeEntropy)(void *context, uint8_t *out, uint32_t len);

/* A coordinator's network. An RCP is named by path; a radio of the caller's own
   (a simulation's) by radio, which is then turned with the caller's time.

   With saved the network comes back as it was kept, and channel, panId, the keys and
   the seed below are not used; saved must outlive the network's coming up. Without
   it a new network is formed, from linkKeySeed, which the caller draws and keeps: a
   seed the stack drew itself could never be read back, and every Zigbee 3.0 device's
   link key would break at the next run. */
typedef struct ZigbeeConfig
{
    const char *path;
    uint32_t baud;              /* 0: the stack's default */
    Radio_Radio *radio;
    const ZigbeeSaved *saved;
    uint8_t channel;            /* 11 to 26; 0: chosen by an energy scan */
    uint16_t panId;             /* 0: drawn */
    uint64_t extendedPanId;     /* 0: the coordinator's own address */
    uint8_t permitSeconds;      /* joining open for this long once the network is up, to ZIGBEE_PERMIT_SECONDS_MAX; 0: closed */
    uint8_t networkKey[ZIGBEE_KEY_OCTETS];   /* all zero: drawn */
    uint8_t linkKeySeed[ZIGBEE_KEY_OCTETS];  /* never all zero */
    ZigbeeEntropy entropy;
    void *entropyContext;
    uint32_t endpointCount;
    ZigbeeSimpleDesc endpoints[ZIGBEE_ENDPOINT_MAX];
} ZigbeeConfig;

typedef struct ZigbeeStats
{
    uint32_t requestsTaken;
    uint32_t requestsRefused;   /* by a full table */
    uint32_t confirmsUnknown;   /* late, or for no request of ours */
    uint32_t stackRefusals;     /* requests the stack would not take */
    uint32_t requestsExpired;
    uint32_t eventsIgnored;     /* stack events this layer does not pass on */
    uint32_t apsReceived;       /* data indications passed on */
    uint32_t apsSent;           /* data requests the stack took */
    uint32_t apsDelivered;      /* of those, confirmed */
    uint32_t apsFailed;         /* of those, confirmed failed */
    uint32_t permitsSent;       /* Mgmt_Permit_Joining_req broadcasts the stack took */
    uint32_t permitsRefused;    /* those it would not take */
    uint32_t permitsFailed;     /* of those it took, confirmed failed */
} ZigbeeStats;

typedef struct Zigbee
{
    ZigbeeState state;
    uint32_t stackStatus;
    ZigbeeInfo info;
    ZigbeeSink sink;
    void *sinkContext;
    ZigbeeEntropy entropy;
    void *entropyContext;
    int hasOwnRadio;            /* 0: an RCP, which Zigbee_Turn waits on */
    uint32_t channel;
    uint8_t linkKeySeed[ZIGBEE_KEY_OCTETS];
    uint32_t nowMs;
    ZigbeeScan scan;
    Zb_StackConfig pending;     /* a new network's, while its channel is being chosen */
    ZigbeeRequests flow;
    ZigbeePermit permit;
    uint8_t permitOnUpS;        /* the config's permitSeconds, told the routers once the network is up */
    ZigbeeStats stats;
    Zb_Stack stack;             /* large: a Zigbee lives in static storage */
} Zigbee;

void Zigbee_Init(Zigbee *net, ZigbeeSink sink, void *sinkContext);
/* DC_ERR_STATE unless idle, DC_ERR_INVALID for a config the stack cannot start from. */
DcStatus Zigbee_Start(Zigbee *net, const ZigbeeConfig *config, uint32_t nowMs);
/* The network as it stands, keys included, to be kept; DC_ERR_STATE unless it is up or lost. */
DcStatus Zigbee_Capture(Zigbee *net, ZigbeeSaved *out);
/* Flushes every outstanding request with ZIGBEE_CONFIRM_STOPPED; ZIGBEE_STATE_STOPPED follows. */
void Zigbee_Stop(Zigbee *net);

/* One turn at nowMs. On an RCP it waits for it up to waitMs; on a caller's radio it
   does not wait, and the caller paces the turns. */
void Zigbee_Turn(Zigbee *net, uint32_t nowMs, uint32_t waitMs);
/* 1 when Zigbee_Turn waits on an RCP: an RCP's network that is neither idle nor stopped. */
int Zigbee_WaitsOnRcp(const Zigbee *net);

/* DC_OK: taken, and a ZIGBEE_EVENT_APS_DATA_CONFIRM follows. DC_ERR_NO_SPACE: the table is full,
   DC_ERR_STATE: the network is not running, DC_ERR_INVALID: the request is malformed;
   then nothing follows. */
DcStatus Zigbee_ApsDataRequest(Zigbee *net, const ZigbeeApsDataRequest *request);
/* Joining open for seconds on the coordinator and every router, 0 closing it, and a
   ZIGBEE_EVENT_PERMIT_JOINING told; DC_ERR_INVALID past ZIGBEE_PERMIT_SECONDS_MAX,
   DC_ERR_STATE while the network is not up, DC_ERR_IO when the stack refuses: then joining
   is as it was, and nothing is told. */
DcStatus Zigbee_PermitJoin(Zigbee *net, uint8_t seconds);
/* The device's own link key forgotten at the trust centre, so that it joins again with the
   global key once it is reset (Zb_CoreForgetLinkKey); DC_ERR_NOT_FOUND for a device that
   holds no key of its own, DC_ERR_STATE while the network is not up. Its frame counter
   window is the stack's: a new join through the coordinator clears it. */
DcStatus Zigbee_ForgetLinkKey(Zigbee *net, uint64_t ieee);

ZigbeeState Zigbee_State(const Zigbee *net);
const ZigbeeStats *Zigbee_Stats(const Zigbee *net);
uint32_t Zigbee_Outstanding(const Zigbee *net);

#endif /* ZIGBEE_H */
