/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_TYPES_H
#define NET_TYPES_H

/* What a network and its clients exchange, in this tree's own types: no type of the
   Zigbee stack crosses the net actor's messages (net_msg.h). Addressing modes and
   endpoints are APS's (Zigbee R23.1 Table 2-2). */

#include <stdint.h>

/* The longest ASDU a request or an indication carries; net.c asserts it holds the stack's. */
#define NET_ASDU_MAX 128

#define NET_CLUSTER_MAX 16

/* One of the coordinator's endpoints, its simple descriptor (R23 2.3.2.5). */
typedef struct NetEndpoint
{
    uint8_t endpoint;
    uint16_t profileId;
    uint16_t deviceId;
    uint8_t deviceVersion;
    uint8_t inputClusterCount;
    uint16_t inputClusters[NET_CLUSTER_MAX];
    uint8_t outputClusterCount;
    uint16_t outputClusters[NET_CLUSTER_MAX];
} NetEndpoint;

/* APS addressing modes, Table 2-2 */
#define NET_ADDR_MODE_GROUP 0x01
#define NET_ADDR_MODE_NWK 0x02
#define NET_ADDR_MODE_IEEE 0x03

#define NET_TX_OPTION_ACK 0x04          /* a data request's txOptions: APS acknowledged (Table 2-2) */

typedef enum NetState
{
    NET_STATE_IDLE = 0,
    NET_STATE_STARTING = 1,     /* the RCP comes up and the network forms or comes back */
    NET_STATE_UP = 2,
    NET_STATE_LOST = 3,         /* the RCP reset or went away; the stack brings it back by itself */
    NET_STATE_STOPPING = 4,
    NET_STATE_STOPPED = 5,
    NET_STATE_FAILED = 6,       /* the network did not come up: NetInfo.stackStatus says why */
    NET_STATE_SCANNING = 7      /* a new network's channel is being chosen by an energy scan */
} NetState;

/* What became of a request: exactly one confirm per request taken (net_flow.h). */
typedef enum NetConfirmStatus
{
    NET_CONFIRM_SUCCESS = 0,
    NET_CONFIRM_FAILED = 1,     /* the stack sent it and it failed: apsStatus and stackStatus say how */
    NET_CONFIRM_REFUSED = 2,    /* the stack would not take it: stackStatus says why */
    NET_CONFIRM_NO_SPACE = 3,   /* the network holds as many requests as it can */
    NET_CONFIRM_NOT_UP = 4,     /* sent while the network was not running */
    NET_CONFIRM_STOPPED = 5,    /* still outstanding when the network stopped */
    NET_CONFIRM_TIMEOUT = 6,    /* no outcome within NET_REQUEST_TIMEOUT_MS */
    NET_CONFIRM_INVALID = 7,    /* the request message did not decode */
    NET_CONFIRM_HELD = 8        /* never sent: held for a save of the network until its held deadline */
} NetConfirmStatus;

/* From taken until a request held for a save, one its client sends again, leaves as
   held: shorter by NET_HELD_MARGIN_MS than any such client's own wait for a confirm or
   an answer, so none sends it again while the network has it. One its client never
   sends again waits for the network's own deadline, NET_REQUEST_TIMEOUT_MS. */
#define NET_HELD_TIMEOUT_MS 8000
#define NET_HELD_MARGIN_MS 2000     /* the confirm on its way to the client, and the client's next turn */

/* phoscon_rcp's version of the radio's firmware; 0.0.0 not known */
typedef struct NetVersion
{
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
} NetVersion;

typedef struct NetInfo
{
    NetState state;
    uint32_t stackStatus;       /* the stack's own status of the last failure or loss, 0 otherwise */
    uint16_t networkAddress;
    uint16_t panId;
    uint64_t extendedPanId;
    uint8_t channel;
    uint64_t ieee;
    uint16_t capacity;          /* requests the network takes at once */
    NetVersion firmware;        /* the radio's, once the network is up */
} NetInfo;

typedef struct NetDataRequest
{
    uint16_t tag;               /* the client's, given back in the confirm */
    uint8_t dstAddrMode;
    uint16_t dstAddress;
    uint64_t dstExtAddress;
    uint8_t dstEndpoint;
    uint8_t srcEndpoint;
    uint16_t profileId;
    uint16_t clusterId;
    uint8_t txOptions;
    uint8_t radius;             /* 0: the network's default */
    uint8_t isResent;           /* 1: the client sends it again when no confirm comes in its own time */
    uint16_t asduLength;
    uint8_t asdu[NET_ASDU_MAX];
} NetDataRequest;

typedef struct NetDataConfirm
{
    uint16_t tag;
    uint8_t status;             /* NetConfirmStatus */
    uint8_t apsStatus;          /* Table 2-3 status when the stack reports one, 0 otherwise */
    uint8_t stackStatus;        /* the stack's ZbStatus, for the log */
    uint8_t dstAddrMode;
    uint16_t dstAddress;
    uint8_t dstEndpoint;
    uint8_t srcEndpoint;
} NetDataConfirm;

typedef struct NetDataIndication
{
    uint8_t dstAddrMode;
    uint16_t dstAddress;
    uint8_t dstEndpoint;
    uint8_t srcAddrMode;
    uint16_t srcAddress;
    uint64_t srcExtAddress;     /* when srcAddrMode is NET_ADDR_MODE_IEEE */
    uint8_t srcEndpoint;
    uint16_t profileId;
    uint16_t clusterId;
    uint8_t linkQuality;
    uint8_t securityStatus;
    uint16_t asduLength;
    uint8_t asdu[NET_ASDU_MAX];
} NetDataIndication;

typedef struct NetPermitJoin
{
    uint16_t tag;               /* the client's, for its own log: no answer follows */
    uint8_t seconds;            /* 0 closes */
} NetPermitJoin;

/* A device the trust centre is to forget: its own link key, so that it joins again with
   the global key once it is reset (Zb_CoreForgetLinkKey). */
typedef struct NetForget
{
    uint16_t tag;               /* the client's, for its own log: no answer follows */
    uint64_t ieee;
} NetForget;

typedef struct NetJoined
{
    uint16_t networkAddress;
    uint64_t ieee;
    uint8_t capability;         /* the Device_annce's Capability Information */
} NetJoined;

typedef struct NetLeft
{
    uint16_t networkAddress;
    uint64_t ieee;
    uint8_t rejoin;             /* 1: it said it comes back */
    uint8_t reported;           /* 1: its parent said so, which is informative only */
} NetLeft;

/* A child of the coordinator polled it with a MAC Data Request: it listens now, as a
   sleeper does for a moment after each poll. */
typedef struct NetPolled
{
    uint16_t networkAddress;
    uint64_t ieee;              /* 0: the network does not know it */
    uint8_t framePending;       /* 1: a frame was held for it, and goes out as the poll's answer */
} NetPolled;

typedef enum NetAddressReason
{
    NET_ADDRESS_LEARNED = 1,
    NET_ADDRESS_CHANGED = 2,
    NET_ADDRESS_CONFLICT = 3
} NetAddressReason;

typedef struct NetAddressChange
{
    uint8_t reason;             /* NetAddressReason */
    uint16_t networkAddress;
    uint64_t ieee;
} NetAddressChange;

#endif /* NET_TYPES_H */
