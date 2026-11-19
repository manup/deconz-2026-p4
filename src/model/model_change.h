/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_CHANGE_H
#define MODEL_CHANGE_H

/* A state change: a sub-device's items set to their targets and seen to get there, as
   legacy deCONZ's StateChange does it (state_change.cpp); each outcome against
   legacy's in docs/internals/state-change-parity.md. A pure state machine, the
   caller's struct; the model holds one for each request, sends what it asks for when
   the device may be sent to, and hands back what came of it.

   Started to write (CALL), or to verify first (SYNC), as legacy's StateCallFunction and
   StateWaitSync. A target's write sent, its confirm waited for, then the next; all
   written, the values are waited for MODEL_CHANGE_STATE_MS, a target heard not at its
   value then written again, one not heard read (READ); all heard at their values, the
   change is FINISHED. MODEL_CHANGE_TIMEOUT_MS after its start it has FAILED.

   A command's change has sends too (docs/internals/ddf-commands.md): its frames, sent
   in order before any target's write, its targets then only verified. A report may be
   lost or late, and a toggle sent twice undoes itself: a target heard not at its value
   is read back first, and only when the read's answer disagrees too are the sends sent
   again, all of them, as legacy calls its function again; one not heard is read, never
   sent for.

   Where legacy does otherwise: a change has a deadline of its own, where legacy's is
   seen at the device's next event; a target with no read function is verified by its
   Write Attributes Response, where legacy's change fails unread; a write the device
   answers with a status other than SUCCESS ends the change REFUSED, where legacy
   writes it again until the change's timeout. */

#include <stdint.h>

#define MODEL_CHANGE_TARGET_MAX 8           /* items of one change: legacy's routes set at most 6 */
#define MODEL_CHANGE_STATE_MS 5000          /* legacy's m_stateTimeoutMs */
#define MODEL_CHANGE_TIMEOUT_MS 180000      /* m_changeTimeoutMs */
#define MODEL_CHANGE_CONFIRM_WITHIN_MS 20000 /* a send's confirm, as a read's (MaxConfirmTimeout) */
#define MODEL_CHANGE_SEND_MAX 8             /* a request's commands' frames */

typedef enum ModelChangeState
{
    MODEL_CHANGE_IDLE = 0,          /* not started, or ended */
    MODEL_CHANGE_CALL = 1,          /* a target's write due at the next turn */
    MODEL_CHANGE_WRITING = 2,       /* its confirm waited for */
    MODEL_CHANGE_SYNC = 3,          /* the values waited for */
    MODEL_CHANGE_READ = 4,          /* a target's read due at the next turn */
    MODEL_CHANGE_READING = 5,       /* its confirm waited for */
    MODEL_CHANGE_SENDING = 6        /* a send's confirm waited for */
} ModelChangeState;

typedef enum ModelChangeResult
{
    MODEL_CHANGE_OPEN = 0,
    MODEL_CHANGE_FINISHED = 1,      /* every target heard at its value */
    MODEL_CHANGE_FAILED = 2,        /* not so within the change's timeout */
    MODEL_CHANGE_REFUSED = 3,       /* the device answered a write or a send with another status than SUCCESS */
    MODEL_CHANGE_CANCELLED = 4,
    MODEL_CHANGE_REPLACED = 5,      /* by a later change of the same items */
    MODEL_CHANGE_GONE = 6           /* the device left, or its resources were made anew */
} ModelChangeResult;

typedef enum ModelChangeVerified
{
    MODEL_CHANGE_UNKNOWN = 0,       /* not heard since it was written */
    MODEL_CHANGE_SYNCED = 1,
    MODEL_CHANGE_NOT_SYNCED = 2
} ModelChangeVerified;

typedef enum ModelChangeEventType
{
    MODEL_CHANGE_EV_TURN = 1,       /* the device may be sent to now */
    MODEL_CHANGE_EV_DEADLINE = 2,
    MODEL_CHANGE_EV_CONFIRMED = 3,  /* the send asked for last */
    MODEL_CHANGE_EV_NOT_SENT = 4,   /* its confirm said it failed, or the network did not take it */
    MODEL_CHANGE_EV_HEARD = 5,      /* `target`'s item set from the device, at its value or not */
    MODEL_CHANGE_EV_WRITTEN = 6,    /* `target`'s Write Attributes Response, its `status` */
    MODEL_CHANGE_EV_END = 7,        /* cancelled, replaced or gone: `result` */
    MODEL_CHANGE_EV_SEND_STATUS = 8 /* send `target`'s Default Response, its `status` */
} ModelChangeEventType;

typedef struct ModelChangeEvent
{
    ModelChangeEventType type;
    uint32_t nowMs;
    uint32_t target;
    int isSynced;                   /* HEARD */
    uint8_t status;                 /* WRITTEN */
    ModelChangeResult result;       /* END */
} ModelChangeEvent;

typedef enum ModelChangeActionType
{
    MODEL_CHANGE_ACT_NONE = 0,
    MODEL_CHANGE_ACT_WRITE = 1,     /* send `target`'s write */
    MODEL_CHANGE_ACT_READ = 2,      /* send `target`'s read */
    MODEL_CHANGE_ACT_SEND = 3       /* send send `target` */
} ModelChangeActionType;

typedef struct ModelChangeAction
{
    ModelChangeActionType type;
    uint32_t target;
    int isDone;                     /* the change ended with this event: its result is set */
} ModelChangeAction;

typedef struct ModelChangeTarget
{
    uint8_t verified;               /* ModelChangeVerified */
    uint8_t isReadable;             /* it has a read function: else its write's answer verifies it */
    uint8_t isBySend;               /* the change's sends set it: verified, never written */
    uint8_t isReadBack;             /* its read confirmed since the sends were last sent */
    uint8_t isWritten;              /* its write confirmed since the last call */
    uint8_t status;                 /* its write's answer, when the device gave one: 0 SUCCESS */
} ModelChangeTarget;

typedef struct ModelChangeSend
{
    uint8_t isSent;                 /* confirmed since the last call */
    uint8_t status;                 /* its Default Response, when the device gave one: 0 SUCCESS */
} ModelChangeSend;

/* What a change is made of, and how it starts. */
typedef struct ModelChangeSpec
{
    uint32_t targetCount;
    uint8_t isReadable[MODEL_CHANGE_TARGET_MAX];
    uint8_t isBySend[MODEL_CHANGE_TARGET_MAX];
    uint32_t sendCount;
    int isVerifyFirst;              /* legacy's StateWaitSync; else StateCallFunction */
    uint32_t stateMs;               /* 0: legacy's */
    uint32_t changeMs;
} ModelChangeSpec;

typedef struct ModelChange
{
    ModelChangeState state;
    ModelChangeResult result;
    uint32_t targetCount;
    ModelChangeTarget targets[MODEL_CHANGE_TARGET_MAX];
    uint32_t sendCount;
    ModelChangeSend sends[MODEL_CHANGE_SEND_MAX];
    uint32_t head;                  /* the target written or read now, or the send sent */
    uint32_t stateMs;               /* the state timeout */
    uint32_t endMs;                 /* the change's deadline */
    uint32_t deadlineMs;            /* the state's: a confirm's, or the values' */
    uint32_t writes;                /* sent */
    uint32_t reads;
    uint32_t sent;                  /* sends sent */
} ModelChange;

/* A change as spec has it, started at nowMs; at most MODEL_CHANGE_TARGET_MAX targets and
   MODEL_CHANGE_SEND_MAX sends are taken. */
void ModelChange_Start(ModelChange *change, const ModelChangeSpec *spec, uint32_t nowMs);

/* What to do after event; *action is always written. Nothing once the change ended. */
void ModelChange_Handle(ModelChange *change, const ModelChangeEvent *event, ModelChangeAction *action);

/* 1 while it is open. */
int ModelChange_IsOpen(const ModelChange *change);

/* 1 when the next turn sends: a write or a read is due. */
int ModelChange_WantsTurn(const ModelChange *change);

/* 1 while a send's confirm is waited for. */
int ModelChange_IsSending(const ModelChange *change);

/* When to call with MODEL_CHANGE_EV_DEADLINE: the state's or the change's, the earlier;
   0 once it ended. */
int ModelChange_Deadline(const ModelChange *change, uint32_t *atMs);

#endif /* MODEL_CHANGE_H */
