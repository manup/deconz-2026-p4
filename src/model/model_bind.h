/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_BIND_H
#define MODEL_BIND_H

/* A device's bindings and reporting as its DDF states them, made and checked as legacy
   deCONZ's binding sub-state machine does (device.cpp, DEV_BindingHandler and the states
   after it); each outcome against legacy's in docs/internals/binding-parity.md. A pure state machine, one per device, the caller's struct; the model
   sends what it asks for and hands back what came of it.

   A round: the device's binding table is read (Mgmt_Bind_req, page by page), unless the
   device or its DDF says it has no such command; then each binding in turn is made
   (Bind_req) when the table lacks it or it was made more than 1800 s ago, and its
   reports are read back (Read Reporting Configuration) and configured (Configure
   Reporting) when they are not as the DDF has them. In the first round every report is
   read back; in a later one only those not read back as valid for an hour. Last, as
   legacy's DEV_BindingRemoveHandler, a binding the table holds and the DDF no longer
   asks for is removed (Unbind_req), one at a time, each followed by a new round.
   Rounds come an hour apart. One that fails is tried again MODEL_BIND_TICK_MS later,
   and each that fails after it twice as long as the one before, up to the hour between
   rounds (the owner, 2026-11-19: "indeed this should be exponatial backoff"), where
   legacy tries again each tick: a device switched off is asked every 5 s no more. A
   round done, or the device announcing itself again, starts over at the tick; being
   heard does not, so a device that reports but refuses a step is not asked each tick
   either. A device whose receiver sleeps starts a round only when it is heard, as
   legacy starts one when it is awake.

   The bindings are the DDF's, merged as legacy's Device::addBinding merges them (its
   isSame): one a cluster and source endpoint, a unicast one apart from a groupcast one
   and a groupcast one per config.group index; the reports of the later ones added to
   the first by attribute; a destination endpoint not stated is the coordinator's 0x01.
   A groupcast binding binds to the group config/group names at its index
   (ModelBind_SetGroups, model_group.h), is skipped while that names none, and has no
   reports read or configured, as legacy reads them only for a unicast binding.

   What is removed, from a table read whole in the round, so never on a device without
   Mgmt_Bind_req:
   - legacy's group binding of a cluster and source endpoint the DDF binds to a group,
     to another group than config/group names (or to any while it names none);
   - a binding of the device to the coordinator that no binding of
     the DDF names by cluster, source and destination endpoint, as when an updated DDF
     dropped it or moved its endpoint; legacy keeps those;
   - legacy's binding to a device its core does not know: the model marks such a
     record (the event's unknownMask) only while it knows every node of the network
     (model.h), so a binding to another device it knows, a switch's to a light, stays. */

#include <stdint.h>
#include "ddf_compile.h"
#include "zcl_codec.h"
#include "zdp_codec.h"

#define MODEL_BIND_MAX 16                       /* a device's bindings: the corpus's most is 13 */
#define MODEL_BIND_REPORT_MAX 32                /* their reports: the corpus's most is 20 */
#define MODEL_BIND_STRAY_MAX 8                  /* bindings to the coordinator the DDF no longer names, kept a round */
#define MODEL_BIND_REMOVALS_MAX 16              /* between two rounds done: a device that keeps a stray does not loop */
#define MODEL_BIND_CONFIRM_WITHIN_MS 31000      /* past NET_REQUEST_TIMEOUT_MS, as an interview waits */
#define MODEL_BIND_ANSWER_RX_ON_MS 2000         /* legacy's RxOnWhenIdleResponseTime */
#define MODEL_BIND_ANSWER_RX_OFF_MS 8000        /* RxOffWhenIdleResponseTime */
#define MODEL_BIND_TICK_MS 5000                 /* legacy's device tick reaches a device each second times the devices */
#define MODEL_BIND_BUSY_RETRY_MS 1000
#define MODEL_BIND_CHECK_MS 3600000u            /* BindingAutoCheckInterval: rounds an hour apart */
#define MODEL_BIND_FRESH_MS 1800000u            /* a binding made longer ago is made again */
#define MODEL_BIND_REPORT_FRESH_MS 3600000u     /* a report read back longer ago is read back again */
#define MODEL_BIND_COORDINATOR_ENDPOINT 0x01

typedef enum ModelBindState
{
    MODEL_BIND_OFF = 0,             /* not started, or no binding to make */
    MODEL_BIND_READY = 1,           /* legacy's DEV_BindingHandler: a round starts at the deadline */
    MODEL_BIND_READ_TABLE = 2,      /* Mgmt_Bind_req of startIndex */
    MODEL_BIND_CREATE = 3,          /* Bind_req of the binding at bindingIter */
    MODEL_BIND_READ_CONFIG = 4,     /* Read Reporting Configuration of the records asked */
    MODEL_BIND_CONFIGURE = 5,       /* Configure Reporting */
    MODEL_BIND_REMOVE = 6           /* Unbind_req of strays[0] */
} ModelBindState;

typedef enum ModelBindMgmt
{
    MODEL_BIND_MGMT_UNKNOWN = 0,
    MODEL_BIND_MGMT_SUPPORTED = 1,
    MODEL_BIND_MGMT_NOT_SUPPORTED = 2
} ModelBindMgmt;

typedef enum ModelBindEventType
{
    MODEL_BIND_EV_DEADLINE = 1,     /* the deadline passed */
    MODEL_BIND_EV_AWAKE = 2,        /* the device was heard */
    MODEL_BIND_EV_CONFIRMED = 3,    /* the step's request was delivered */
    MODEL_BIND_EV_NOT_SENT = 4,
    MODEL_BIND_EV_BUSY = 5,         /* the network was full: the round starts again */
    MODEL_BIND_EV_TABLE = 6,        /* a Mgmt_Bind_rsp: table */
    MODEL_BIND_EV_BOUND = 7,        /* a Bind_rsp: status */
    MODEL_BIND_EV_CONFIG = 8,       /* a Read Reporting Configuration Response: manufacturerCode, records;
                                       none when a Default Response refused the read */
    MODEL_BIND_EV_CONFIGURED = 9,   /* a Configure Reporting Response, or a Default Response to it: status */
    MODEL_BIND_EV_UNBOUND = 10      /* an Unbind_rsp: status */
} ModelBindEventType;

typedef struct ModelBindEvent
{
    ModelBindEventType type;
    uint32_t nowMs;
    uint32_t step;                  /* the step it belongs to; DEADLINE and AWAKE in READY name none */
    int isAtCapacity;               /* DEADLINE and AWAKE: as many rounds run as may at once; one due waits */
    uint8_t status;
    const ZdpCodecBindTable *table;
    uint8_t unknownMask;            /* TABLE: bit i, the record i's IEEE destination is a device the network does not know */
    uint16_t manufacturerCode;
    uint32_t recordCount;
    const ZclCodecReporting *records;
} ModelBindEvent;

typedef enum ModelBindActionType
{
    MODEL_BIND_ACT_NONE = 0,
    MODEL_BIND_ACT_SEND = 1,        /* send `request` for `step`, and call again at `deadlineMs` */
    MODEL_BIND_ACT_WAIT = 2         /* nothing to send; call again at `deadlineMs` */
} ModelBindActionType;

typedef enum ModelBindRequest
{
    MODEL_BIND_REQ_MGMT_BIND = 1,   /* startIndex */
    MODEL_BIND_REQ_BIND = 2,        /* the binding's */
    MODEL_BIND_REQ_READ_CONFIG = 3, /* the binding's cluster and endpoint: manufacturerCode, the records' identifiers */
    MODEL_BIND_REQ_CONFIGURE = 4,   /* manufacturerCode, records */
    MODEL_BIND_REQ_UNBIND = 5       /* stray */
} ModelBindRequest;

/* A binding of the device's table the DDF does not name: to the coordinator, or to a group. */
typedef struct ModelBindStray
{
    uint16_t clusterId;
    uint8_t srcEndpoint;
    uint8_t dstMode;                /* ZDP_CODEC_BIND_IEEE: dstIeee's dstEndpoint; ZDP_CODEC_BIND_GROUP: group */
    uint8_t dstEndpoint;
    uint16_t group;
    uint64_t dstIeee;               /* the coordinator's, or a device's the network does not know */
} ModelBindStray;

/* What came of the event, besides what to do next. */
typedef struct ModelBindNotes
{
    int isBound;                    /* a Bind_rsp said SUCCESS for the binding at `binding` */
    uint32_t binding;
    uint32_t verified;              /* reports read back as the DDF has them */
    uint32_t configured;            /* reports a Configure Reporting Response took, of the binding at `binding` */
    int isUnbound;                  /* an Unbind_rsp said SUCCESS for `unbound` */
    int isUnbindRefused;            /* it said otherwise for `unbound`: left in place until the next round */
    ModelBindStray unbound;
    int isRoundDone;
    int isRoundFailed;
} ModelBindNotes;

typedef struct ModelBindAction
{
    ModelBindActionType type;
    ModelBindRequest request;
    uint32_t step;
    uint32_t deadlineMs;
    uint32_t binding;               /* the index of the binding the request is about */
    uint8_t startIndex;
    uint16_t manufacturerCode;
    uint32_t recordCount;
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX];
    ModelBindStray stray;           /* the one an Unbind_req removes */
    ModelBindNotes notes;
} ModelBindAction;

typedef struct ModelBindReport
{
    const DdfReport *ddf;
    uint8_t isChecked;              /* read back as the DDF has it, at checkedAtMs */
    uint8_t isBusy;                 /* asked and not read back as valid yet: legacy's MarkZclConfigureBusy */
    uint32_t checkedAtMs;
} ModelBindReport;

typedef struct ModelBindEntry
{
    const DdfBinding *ddf;          /* the first of those merged into it */
    uint8_t isGroupcast;
    uint8_t configGroup;            /* a groupcast one's index into config/group */
    uint16_t group;                 /* and the group there; 0 while it names none */
    uint8_t dstEndpoint;
    uint8_t isBound;                /* in the device's table as last read, or a Bind_rsp said so */
    uint32_t boundAtMs;
    uint32_t firstReport;           /* reports[firstReport..] */
    uint32_t reportCount;
} ModelBindEntry;

typedef struct ModelBind
{
    ModelBindState state;
    uint32_t step;                  /* counts every request sent */
    int isConfirmed;
    int isWaitingToSend;            /* the network was full: the round starts again at the deadline */
    int isWaitingOnAwake;           /* READY, due, and the device asleep */
    int isAwake;                    /* heard just now: a round may start though its receiver sleeps */
    int isRxOn;                     /* its receiver is on when idle (the capability's bit 3) */
    uint32_t deadlineMs;
    uint64_t ieee;
    uint64_t coordinator;
    ModelBindMgmt mgmtBind;
    uint32_t round;                 /* rounds done since the start */
    uint32_t failures;              /* rounds failed since the last done, or the start */
    uint32_t roundStartMs;          /* when the round running started */
    uint32_t bindingIter;
    uint32_t reportIter;            /* within the binding's reports */
    uint32_t configIter;
    uint8_t startIndex;
    uint16_t manufacturerCode;      /* of the records last asked */
    uint32_t sentCount;             /* the records of the last Configure Reporting */
    uint32_t askedCount;            /* the reports last asked, as indices into reports */
    uint32_t asked[ZCL_CODEC_REPORTING_MAX];
    uint32_t bindingCount;
    ModelBindEntry bindings[MODEL_BIND_MAX];
    uint32_t reportCount;
    ModelBindReport reports[MODEL_BIND_REPORT_MAX];
    int isTableWhole;               /* this round read the table to its end */
    uint32_t strayCount;
    ModelBindStray strays[MODEL_BIND_STRAY_MAX];
    uint32_t straysDropped;         /* beyond MODEL_BIND_STRAY_MAX: removed in a later round */
    uint32_t removals;              /* since the last round done */
    uint32_t dropped;               /* bindings and reports beyond the limits above */
    uint32_t stale;                 /* events of an older step, ignored */
} ModelBind;

/* How long after a round fails the next starts, when it is the failures-th in a row:
   MODEL_BIND_TICK_MS after the first, doubled for each after it, MODEL_BIND_CHECK_MS at
   most. */
uint32_t ModelBind_RetryMs(uint32_t failures);

/* The bindings of ddf, merged; for the device of ieee, whose receiver isRxOn. OFF until started. */
void ModelBind_Init(ModelBind *bind, const DdfDevice *ddf, uint64_t ieee, int isRxOn);
/* The groups of config/group, entry by entry (model_group.h's ModelGroups_Parse): each
   groupcast binding's at its index, 0 past the end. The model sets them once the
   sub-device's config/group is allocated, and again whenever it changes. */
void ModelBind_SetGroups(ModelBind *bind, const uint16_t *groups, uint32_t count);
/* A first round, due at once: after the interview, the device announced itself again, or
   p4 started with it kept (model_keep.h). Every report is read back in it. isHeard: the
   device was heard just now, so a sleeper's round starts too; a kept sleeper's waits
   until it is heard. Nothing starts without a binding or a coordinator. */
void ModelBind_Start(ModelBind *bind, uint64_t coordinator, uint32_t nowMs, int isHeard);
/* What to do after event; *action is always written. */
void ModelBind_Handle(ModelBind *bind, const ModelBindEvent *event, ModelBindAction *action);
/* 1 while a deadline is armed, with it in *atMs. */
int ModelBind_Deadline(const ModelBind *bind, uint32_t *atMs);
/* The reports counted as checked since the round running started, each once: a busy
   one a valid read of another marked checked (legacy's MarkZclConfigureBusy) as well. */
uint32_t ModelBind_CheckedInRound(const ModelBind *bind);
/* 1 while a round runs: a request is out or about to go. */
int ModelBind_IsRunning(const ModelBind *bind);

#endif /* MODEL_BIND_H */
