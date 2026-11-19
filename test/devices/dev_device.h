/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEV_DEVICE_H
#define DEV_DEVICE_H

/* A simulated device: a phoscon_zbstack router or end device that
   holds a real device's endpoints, clusters and attributes, taken from its DDF and from
   what the real one sent, and answers ZCL as that device does.

   Throwaway by intent, one profile per device (dev_*.c); kept to the audits all the same.
   The ZCL here is written as bytes from the Cluster Library's tables and shares no code
   with src/, so a codec bug on one side cannot cancel out on the other. The same device
   runs on the sim's loopback radio (`radio`) or on an RCP (`path`). The caller owns the
   struct, which is large: static storage, never a small stack frame. */

#include <stdint.h>
#include "dc_status.h"
#include "zb_stack.h"

#define DEV_ENDPOINT_MAX 2
#define DEV_CLUSTER_MAX 12
#define DEV_ATTRIBUTE_MAX 8
#define DEV_VALUE_MAX 33            /* a string of 32 octets and its length octet */
#define DEV_ASDU_MAX 82             /* what one APS frame of the stack carries (AF_ASDU_MAX) */

/* The Cluster Library R8's frame (Figure 2-2) and the parts of it a device answers */
#define DEV_ZCL_FC_CLUSTER 0x01
#define DEV_ZCL_FC_MANUFACTURER 0x04
#define DEV_ZCL_FC_SERVER_TO_CLIENT 0x08
#define DEV_ZCL_FC_NO_DEFAULT_RESPONSE 0x10
#define DEV_ZCL_READ_ATTRIBUTES 0x00
#define DEV_ZCL_READ_ATTRIBUTES_RESPONSE 0x01
#define DEV_ZCL_WRITE_ATTRIBUTES 0x02
#define DEV_ZCL_WRITE_ATTRIBUTES_RESPONSE 0x04
#define DEV_ZCL_CONFIGURE_REPORTING 0x06
#define DEV_ZCL_CONFIGURE_REPORTING_RESPONSE 0x07
#define DEV_ZCL_READ_REPORTING_CONFIG 0x08
#define DEV_ZCL_READ_REPORTING_CONFIG_RESPONSE 0x09
#define DEV_ZCL_REPORT_ATTRIBUTES 0x0a
#define DEV_ZCL_DEFAULT_RESPONSE 0x0b
#define DEV_ZCL_SUCCESS 0x00
#define DEV_ZCL_MALFORMED_COMMAND 0x80
#define DEV_ZCL_UNSUP_CLUSTER_COMMAND 0x81
#define DEV_ZCL_UNSUP_GENERAL_COMMAND 0x82
#define DEV_ZCL_UNSUPPORTED_ATTRIBUTE 0x86
#define DEV_ZCL_INVALID_VALUE 0x87
#define DEV_ZCL_NOT_FOUND 0x8b
#define DEV_ZCL_INVALID_DATA_TYPE 0x8d

/* Table 2-18's data types the profiles use */
#define DEV_ZCL_BOOLEAN 0x10
#define DEV_ZCL_BITMAP8 0x18
#define DEV_ZCL_UINT8 0x20
#define DEV_ZCL_UINT16 0x21
#define DEV_ZCL_UINT48 0x25
#define DEV_ZCL_INT16 0x29
#define DEV_ZCL_ENUM8 0x30
#define DEV_ZCL_STRING 0x42

typedef struct DevAttribute
{
    uint16_t id;
    uint8_t type;
    uint8_t length;                 /* the value's octets on the air, a string's length octet included */
    uint8_t value[DEV_VALUE_MAX];
    int isReported;                 /* a Configure Reporting asked for it */
    uint16_t minSeconds;
    uint16_t maxSeconds;
    uint8_t changeLength;           /* the reportable change asked for, as its octets came */
    uint8_t change[8];
    uint32_t reportedAtMs;
    int hasChanged;                 /* since its last report */
} DevAttribute;

typedef struct DevCluster
{
    uint8_t endpoint;
    uint16_t id;                    /* a server cluster of that endpoint */
    uint32_t attributeCount;
    DevAttribute attributes[DEV_ATTRIBUTE_MAX];
} DevCluster;

typedef struct DevDevice DevDevice;

/* A cluster-specific command for the device's own behaviour: answers a ZCL status. */
typedef uint8_t (*DevCommandFn)(DevDevice *device, DevCluster *cluster, uint8_t command, const uint8_t *payload,
                                uint32_t length);

/* What a real device is, as its profile module states it. */
typedef struct DevProfile
{
    const char *name;
    uint32_t role;                  /* ZB_STACK_ROUTER or ZB_STACK_END_DEVICE */
    uint16_t manufacturerCode;      /* its node descriptor's */
    uint32_t endpointCount;
    Af_SimpleDescriptor endpoints[DEV_ENDPOINT_MAX];
    uint32_t clusterCount;
    DevCluster clusters[DEV_CLUSTER_MAX];
    DevCommandFn command;
} DevProfile;

/* Where the device runs: a radio of the caller's (the sim's), or an RCP at `path`;
   a network it joins, or one it comes back to. */
typedef struct DevStart
{
    Radio_Radio *radio;
    const char *path;
    uint32_t baud;
    uint32_t channelMask;           /* the channels a join looks on */
    uint64_t extendedPanId;         /* the only network it joins; 0: the best it hears */
    const Zb_State *state;          /* Zb_StackCapture's, to come back without a join; 0 joins */
    uint32_t channel;               /* the state's channel */
    int announceAfterRestore;       /* a Device_annce once back, as many products send after power returns */
    int keepJoinedLinkKey;          /* 1: an older device, which never asks for a link key of its own */
    int sleepy;                     /* an end device's: 1 rests its receiver and polls its parent */
    uint32_t pollIntervalMs;        /* a sleepy one's polls once attached; 0: the stack's 7.5 s */
    ZbStatus (*entropy)(void *context, uint8_t *out, uint32_t len);
    void *entropyContext;
} DevStart;

/* What some real devices do otherwise than the Cluster Library has it, set by a test after
   Dev_Start: none by default. */
typedef struct DevQuirks
{
    uint8_t readSequenceOffset;     /* added to a Read Reporting Configuration Response's sequence number */
    uint8_t reportingEndpoint;      /* it and a Configure Reporting Response sent from this endpoint, when not 0 */
    int refusesReportingRead;       /* Read Reporting Configuration answered UNSUP_GENERAL_COMMAND */
    int configuresByDefaultResponse; /* Configure Reporting answered by a Default Response of its status */
    int refusesWrite;               /* a write of refusedAttribute answered INVALID_VALUE */
    uint16_t refusedAttribute;
} DevQuirks;

typedef struct DevStats
{
    uint32_t framesIn;              /* ZCL frames for its endpoints */
    uint32_t answers;               /* responses it sent */
    uint32_t reports;
    uint32_t configureFrames;       /* Configure Reporting frames taken */
    uint32_t configReads;           /* Read Reporting Configuration frames answered */
    uint32_t sendsRefused;          /* requests the stack did not take */
    uint32_t sendsFailed;           /* taken, and confirmed as failed: a report to a binding whose address is not known */
    uint32_t lastApsStatus;         /* the last failure's APS status */
    uint32_t unsupported;           /* commands answered as unsupported */
    uint32_t writes;                /* Write Attributes frames answered */
} DevStats;

struct DevDevice
{
    Zb_Stack stack;
    DevProfile profile;             /* the device's own copy: its attributes change */
    int isUp;
    int hasFailed;
    int isStopped;
    int isOnOwnRadio;               /* a caller's radio, turned at its time; else an RCP */
    uint16_t networkAddress;
    uint64_t ieee;                  /* its own, as the network up told it */
    uint32_t channel;
    uint8_t sequence;               /* the ZCL transaction sequence number of frames it starts */
    uint16_t nextTag;
    uint32_t nowMs;                 /* the time of its turn */
    DevQuirks quirks;
    DevStats stats;
};

/* Joins a network on the start's channels, or comes back to its state, with joining
   through it kept closed. */
DcStatus Dev_Start(DevDevice *device, const DevProfile *profile, const DevStart *start);
/* One turn at nowMs: on a caller's radio at once; on an RCP waiting up to waitMs for it. */
void Dev_Turn(DevDevice *device, uint32_t nowMs, uint32_t waitMs);
void Dev_Stop(DevDevice *device);

/* The attribute a cluster of an endpoint holds, or 0. */
DevAttribute *Dev_Attribute(DevDevice *device, uint8_t endpoint, uint16_t clusterId, uint16_t attributeId);
/* A new value, as on the air; reported when the device next turns, as its reporting allows. */
DcStatus Dev_SetValue(DevAttribute *attribute, const uint8_t *value, uint32_t length);

/* A profile's attribute, filled where the profile is built. */
void Dev_InitAttribute(DevAttribute *attribute, uint16_t id, uint8_t type, const uint8_t *value, uint32_t length);
void Dev_InitString(DevAttribute *attribute, uint16_t id, const char *text);

#endif /* DEV_DEVICE_H */
