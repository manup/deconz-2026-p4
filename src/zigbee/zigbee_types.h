/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZIGBEE_TYPES_H
#define ZIGBEE_TYPES_H

/* What a network and its clients exchange, in this tree's own types: no type of the
   Zigbee stack crosses the zigbee actor's messages. Addressing modes and endpoints are APS's
   (Zigbee R23.1 Table 2-2). */

#include <stdint.h>

/* The longest ASDU a request or an indication carries, at least the stack's. */
#define ZIGBEE_ASDU_MAX 128

#define ZIGBEE_CLUSTER_MAX 16

/* One of the coordinator's endpoints, its simple descriptor (R23 2.3.2.5). */
typedef struct ZigbeeSimpleDesc
{
    uint8_t endpoint;
    uint16_t profileId;
    uint16_t deviceId;
    uint8_t deviceVersion;
    uint8_t inputClusterCount;
    uint16_t inputClusters[ZIGBEE_CLUSTER_MAX];
    uint8_t outputClusterCount;
    uint16_t outputClusters[ZIGBEE_CLUSTER_MAX];
} ZigbeeSimpleDesc;

/* APS addressing modes, Table 2-2 */
#define ZIGBEE_ADDR_MODE_GROUP 0x01
#define ZIGBEE_ADDR_MODE_NWK 0x02
#define ZIGBEE_ADDR_MODE_IEEE 0x03

#define ZIGBEE_COORDINATOR_ADDRESS 0x0000  /* the coordinator's network address, its own frames' by APS loopback */
#define ZIGBEE_BROADCAST_MIN 0xFFF8         /* network addresses from here on are reserved or broadcasts (R23.1 Table 3-69) */
#define ZIGBEE_BROADCAST_ROUTERS 0xFFFC     /* every router and the coordinator */
#define ZIGBEE_ENDPOINT_BROADCAST 0xff      /* a data request's dstEndpoint: every endpoint (Table 2-2) */

#define ZIGBEE_TX_OPTION_ACK 0x04          /* a data request's txOptions: APS acknowledged (Table 2-2) */

typedef enum ZigbeeState
{
    ZIGBEE_STATE_IDLE = 0,
    ZIGBEE_STATE_STARTING = 1,     /* the RCP comes up and the network forms or comes back */
    ZIGBEE_STATE_UP = 2,
    ZIGBEE_STATE_LOST = 3,         /* the RCP reset or went away; the stack brings it back by itself */
    ZIGBEE_STATE_STOPPING = 4,
    ZIGBEE_STATE_STOPPED = 5,
    ZIGBEE_STATE_FAILED = 6,       /* the network did not come up: ZigbeeInfo.stackStatus says why */
    ZIGBEE_STATE_SCANNING = 7      /* a new network's channel is being chosen by an energy scan */
} ZigbeeState;

/* What became of a request: exactly one confirm per request taken. */
typedef enum ZigbeeConfirmStatus
{
    ZIGBEE_CONFIRM_SUCCESS = 0,
    ZIGBEE_CONFIRM_FAILED = 1,     /* the stack sent it and it failed: apsStatus and stackStatus say how */
    ZIGBEE_CONFIRM_REFUSED = 2,    /* the stack would not take it: stackStatus says why */
    ZIGBEE_CONFIRM_NO_SPACE = 3,   /* the network holds as many requests as it can */
    ZIGBEE_CONFIRM_NOT_UP = 4,     /* sent while the network was not running */
    ZIGBEE_CONFIRM_STOPPED = 5,    /* still outstanding when the network stopped */
    ZIGBEE_CONFIRM_TIMEOUT = 6,    /* no outcome within ZIGBEE_REQUEST_TIMEOUT_MS */
    ZIGBEE_CONFIRM_INVALID = 7     /* the request message did not decode */
} ZigbeeConfirmStatus;

/* phoscon_rcp's version of the radio's firmware; 0.0.0 not known */
typedef struct ZigbeeVersion
{
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
} ZigbeeVersion;

typedef struct ZigbeeInfo
{
    ZigbeeState state;
    uint32_t stackStatus;       /* the stack's own status of the last failure or loss, 0 otherwise */
    uint16_t networkAddress;
    uint16_t panId;
    uint64_t extendedPanId;
    uint8_t channel;
    uint64_t ieee;
    uint16_t capacity;          /* requests the network takes at once */
    ZigbeeVersion firmware;        /* the radio's, once the network is up */
} ZigbeeInfo;

typedef struct ZigbeeApsDataRequest
{
    uint32_t tag;               /* the client's, given back in the confirm */
    uint8_t dstAddrMode;
    uint16_t dstAddress;
    uint64_t dstExtAddress;
    uint8_t dstEndpoint;
    uint8_t srcEndpoint;
    uint16_t profileId;
    uint16_t clusterId;
    uint8_t txOptions;
    uint8_t radius;             /* 0: the network's default */
    uint16_t asduLength;
    uint8_t asdu[ZIGBEE_ASDU_MAX];
} ZigbeeApsDataRequest;

typedef struct ZigbeeApsDataConfirm
{
    uint32_t tag;
    uint8_t status;             /* ZigbeeConfirmStatus */
    uint8_t apsStatus;          /* Table 2-3 status when the stack reports one, 0 otherwise */
    uint8_t stackStatus;        /* the stack's ZbStatus, for the log */
    uint8_t dstAddrMode;
    uint16_t dstAddress;
    uint8_t dstEndpoint;
    uint8_t srcEndpoint;
} ZigbeeApsDataConfirm;

typedef struct ZigbeeApsDataIndication
{
    uint8_t dstAddrMode;
    uint16_t dstAddress;
    uint8_t dstEndpoint;
    uint8_t srcAddrMode;
    uint16_t srcAddress;
    uint64_t srcExtAddress;     /* when srcAddrMode is ZIGBEE_ADDR_MODE_IEEE */
    uint8_t srcEndpoint;
    uint16_t profileId;
    uint16_t clusterId;
    uint8_t linkQuality;
    uint8_t securityStatus;
    uint16_t asduLength;
    uint8_t asdu[ZIGBEE_ASDU_MAX];
} ZigbeeApsDataIndication;

typedef struct ZigbeePermitJoin
{
    uint16_t tag;               /* the client's, for its own log: no answer follows */
    uint8_t seconds;            /* 0 closes */
} ZigbeePermitJoin;

/* How long joining stays open from when the network tells it: on each change it makes,
   and as the network comes up. */
typedef struct ZigbeePermitJoining
{
    uint8_t seconds;            /* 0: closed */
} ZigbeePermitJoining;

/* A device the trust centre is to forget: its own link key, so that it joins again with
   the global key once it is reset (Zb_CoreForgetLinkKey). */
typedef struct ZigbeeForgetLinkKey
{
    uint16_t tag;               /* the client's, for its own log: no answer follows */
    uint64_t ieee;
} ZigbeeForgetLinkKey;

typedef struct ZigbeeDeviceAnnce
{
    uint16_t networkAddress;
    uint64_t ieee;
    uint8_t capability;         /* the Device_annce's Capability Information */
} ZigbeeDeviceAnnce;

typedef struct ZigbeeLeft
{
    uint16_t networkAddress;
    uint64_t ieee;
    uint8_t rejoin;             /* 1: it said it comes back */
    uint8_t reported;           /* 1: its parent said so, which is informative only */
} ZigbeeLeft;

/* A child of the coordinator polled it with a MAC Data Request: it listens now, as a
   sleeper does for a moment after each poll. */
typedef struct ZigbeePolled
{
    uint16_t networkAddress;
    uint64_t ieee;              /* 0: the network does not know it */
    uint8_t framePending;       /* 1: a frame was held for it, and goes out as the poll's answer */
} ZigbeePolled;

typedef enum ZigbeeAddressReason
{
    ZIGBEE_ADDRESS_LEARNED = 1,
    ZIGBEE_ADDRESS_CHANGED = 2,
    ZIGBEE_ADDRESS_CONFLICT = 3
} ZigbeeAddressReason;

typedef struct ZigbeeAddressChange
{
    uint8_t reason;             /* ZigbeeAddressReason */
    uint16_t networkAddress;
    uint64_t ieee;
} ZigbeeAddressChange;

#endif /* ZIGBEE_TYPES_H */
