/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_H
#define NET_H

/* One Zigbee network: phoscon_zbstack's Zb_Stack, its lifecycle, the requests it
   holds for its clients, and joining, which it opens on the coordinator and tells every
   router of (net_permit.h); how long joining stays open, it alone tells its caller. It
   owns the stack and the RCP and never sees devices.

   It knows no actor, thread or clock: the caller turns it with the time, hands it
   commands, and receives what happens through the sink, as this tree's own types
   (net_types.h). The net actor (net_actor.c) does that on the network's thread; a
   simulation does it beside the devices it simulates, on one thread.

   The state machine (NetState):

     IDLE --start--> STARTING --up--> UP <--back-- LOST
       |                 ^  |         |  --lost-->
       +--> SCANNING ----+  +--failed--> FAILED
     SCANNING, STARTING, UP, LOST, FAILED --stop--> STOPPING --stopped--> STOPPED

   A new network with no channel named scans first: the stack measures the primary
   channels (Zb_StackEnergyScan), NetChannel_Choose picks one, and the network forms
   there; a scan that measured nothing leaves NET_CHANNEL_DEFAULT.

   Every request Net_Request takes ends in exactly one NET_EVENT_CONFIRM. */

#include <stdint.h>
#include "zb_stack.h"
#include "dc_status.h"
#include "net_channel.h"
#include "net_flow.h"
#include "net_permit.h"
#include "net_types.h"

#define NET_ENDPOINT_MAX 4
#define NET_KEY_OCTETS 16

typedef enum NetEventType
{
    NET_EVENT_STATE = 1,        /* info */
    NET_EVENT_CONFIRM = 2,
    NET_EVENT_INDICATION = 3,
    NET_EVENT_JOINED = 4,
    NET_EVENT_LEFT = 5,
    NET_EVENT_ADDRESS = 6,
    NET_EVENT_SCAN = 7,         /* the levels measured and the channel chosen */
    NET_EVENT_POLLED = 8,
    NET_EVENT_PERMIT = 9,       /* a broadcast telling the routers to permit joining: sent, refused or failed */
    NET_EVENT_JOINING = 10      /* how long joining now stays open */
} NetEventType;

#define NET_SCAN_DURATION 4         /* ScanDuration (R23.1 Table 3-19): 15.36 ms x 17 per channel */

typedef struct NetScan
{
    uint32_t stackStatus;       /* ZB_ERR_UNSUPPORTED for a radio that measures nothing */
    uint8_t chosenChannel;
    uint32_t count;
    NetChannelLevel levels[NET_CHANNEL_CANDIDATES];
} NetScan;

typedef enum NetPermitOutcome
{
    NET_PERMIT_OUTCOME_SENT = 1,
    NET_PERMIT_OUTCOME_REFUSED,         /* the stack would not take it */
    NET_PERMIT_OUTCOME_FAILED           /* taken, then confirmed failed */
} NetPermitOutcome;

typedef struct NetPermitBroadcast
{
    NetPermitOutcome outcome;
    uint8_t seconds;            /* PermitDuration; 0 closes joining */
    uint32_t stackStatus;
    uint8_t apsStatus;          /* Table 2-3's, of a failed confirm */
} NetPermitBroadcast;

typedef struct NetEvent
{
    NetEventType type;
    NetInfo info;
    NetDataConfirm confirm;
    NetDataIndication indication;
    NetJoined joined;
    NetLeft left;
    NetAddressChange address;
    NetScan scan;
    NetPolled polled;
    NetPermitBroadcast permit;
    NetJoining joining;
} NetEvent;

/* A network as it is kept between runs (net_state_db.h): the stack's state and the
   two items of configuration that must survive with it. */
typedef struct NetSaved
{
    uint32_t channel;
    uint8_t linkKeySeed[NET_KEY_OCTETS];
    Zb_State state;
} NetSaved;

typedef void (*NetSink)(void *context, const NetEvent *event);
/* Fills out with len secure random bytes; DC_OK when it filled them all. */
typedef DcStatus (*NetEntropy)(void *context, uint8_t *out, uint32_t len);

/* A coordinator's network. An RCP is named by path; a radio of the caller's own
   (a simulation's) by radio, which is then turned with the caller's time.

   With saved the network comes back as it was kept, and channel, panId, the keys and
   the seed below are not used; saved must outlive the network's coming up. Without
   it a new network is formed, from linkKeySeed, which the caller draws and keeps: a
   seed the stack drew itself could never be read back, and every Zigbee 3.0 device's
   link key would break at the next run. */
typedef struct NetConfig
{
    const char *path;
    uint32_t baud;              /* 0: the stack's default */
    Radio_Radio *radio;
    const NetSaved *saved;
    uint8_t channel;            /* 11 to 26; 0: chosen by an energy scan */
    uint16_t panId;             /* 0: drawn */
    uint64_t extendedPanId;     /* 0: the coordinator's own address */
    uint8_t permitSeconds;      /* joining open for this long once the network is up, to NET_PERMIT_SECONDS_MAX; 0: closed */
    uint8_t networkKey[NET_KEY_OCTETS];   /* all zero: drawn */
    uint8_t linkKeySeed[NET_KEY_OCTETS];  /* never all zero */
    NetEntropy entropy;
    void *entropyContext;
    uint32_t endpointCount;
    NetEndpoint endpoints[NET_ENDPOINT_MAX];
} NetConfig;

typedef struct NetStats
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
} NetStats;

typedef struct Net
{
    NetState state;
    uint32_t stackStatus;
    NetInfo info;
    NetSink sink;
    void *sinkContext;
    NetEntropy entropy;
    void *entropyContext;
    int hasOwnRadio;            /* 0: an RCP, which Net_Turn waits on */
    uint32_t channel;
    uint8_t linkKeySeed[NET_KEY_OCTETS];
    uint32_t nowMs;
    NetScan scan;
    Zb_StackConfig pending;     /* a new network's, while its channel is being chosen */
    NetFlow flow;
    NetPermit permit;
    uint8_t permitOnUpS;        /* the config's permitSeconds, told the routers once the network is up */
    NetStats stats;
    Zb_Stack stack;             /* large: a Net lives in static storage */
} Net;

void Net_Init(Net *net, NetSink sink, void *sinkContext);
/* DC_ERR_STATE unless idle, DC_ERR_INVALID for a config the stack cannot start from. */
DcStatus Net_Start(Net *net, const NetConfig *config, uint32_t nowMs);
/* The network as it stands, keys included, to be kept; DC_ERR_STATE unless it is up or lost. */
DcStatus Net_Capture(Net *net, NetSaved *out);
/* Flushes every outstanding request with NET_CONFIRM_STOPPED; NET_STATE_STOPPED follows. */
void Net_Stop(Net *net);

/* One turn at nowMs. On an RCP it waits for it up to waitMs; on a caller's radio it
   does not wait, and the caller paces the turns. */
void Net_Turn(Net *net, uint32_t nowMs, uint32_t waitMs);
/* 1 when Net_Turn waits on an RCP: an RCP's network that is neither idle nor stopped. */
int Net_WaitsOnRcp(const Net *net);

/* DC_OK: taken, and a NET_EVENT_CONFIRM follows. DC_ERR_NO_SPACE: the table is full,
   DC_ERR_STATE: the network is not running, DC_ERR_INVALID: the request is malformed;
   then nothing follows. */
DcStatus Net_Request(Net *net, const NetDataRequest *request);
/* Joining open for seconds on the coordinator and every router, 0 closing it
   (net_permit.h), and a NET_EVENT_JOINING told; DC_ERR_INVALID past NET_PERMIT_SECONDS_MAX,
   DC_ERR_STATE while the network is not up, DC_ERR_IO when the stack refuses: then joining
   is as it was, and nothing is told. */
DcStatus Net_PermitJoin(Net *net, uint8_t seconds);
/* The device's own link key forgotten at the trust centre, so that it joins again with the
   global key once it is reset (Zb_CoreForgetLinkKey); DC_ERR_NOT_FOUND for a device that
   holds no key of its own, DC_ERR_STATE while the network is not up. Its frame counter
   window is the stack's: a new join through the coordinator clears it. */
DcStatus Net_Forget(Net *net, uint64_t ieee);

NetState Net_State(const Net *net);
const NetStats *Net_Stats(const Net *net);
uint32_t Net_Outstanding(const Net *net);

#endif /* NET_H */
