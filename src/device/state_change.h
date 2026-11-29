/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef STATE_CHANGE_H
#define STATE_CHANGE_H

/* A state change: a sub-device's items set to their targets and seen to get there, as
   legacy deCONZ's StateChange does it (state_change.cpp). A pure state machine, the
   caller's struct; the device layer holds one for each request, sends what it asks for
   when the device may be sent to, and hands back what came of it.

   Started to write (CALL), or to verify first (SYNC), as legacy's StateCallFunction and
   StateWaitSync. A target's write sent, its confirm waited for, then the next; all
   written, the values are waited for STATE_CHANGE_STATE_MS, a target heard not at its
   value then written again, one not heard read (READ); all heard at their values, the
   change is FINISHED. STATE_CHANGE_TIMEOUT_MS after its start it has FAILED.

   A command's change has sends too: its frames, sent
   in order before any target's write, its targets then only verified. A report may be
   lost or late, and a toggle sent twice undoes itself: a target heard not at its value
   is read back first, and only when the read's answer disagrees too are the sends sent
   again, all of them, as legacy calls its function again; one not heard is read, never
   sent for. A change of sends and no target, an identify or a stop, is FINISHED once its
   last send is confirmed, as legacy's task is done once sent.

   Where legacy does otherwise: a change has a deadline of its own, where legacy's is
   seen at the device's next event; a target with no read function is verified by its
   Write Attributes Response, where legacy's change fails unread; a write the device
   answers with a status other than SUCCESS ends the change REFUSED, where legacy
   writes it again until the change's timeout. */

#include <stdint.h>

#define STATE_CHANGE_TARGET_MAX 8           /* items of one change: legacy's routes set at most 6 */
#define STATE_CHANGE_STATE_MS 5000          /* legacy's m_stateTimeoutMs */
#define STATE_CHANGE_TIMEOUT_MS 180000      /* m_changeTimeoutMs */
#define STATE_CHANGE_CONFIRM_WITHIN_MS 20000 /* a send's confirm, as a read's (MaxConfirmTimeout) */
#define STATE_CHANGE_SEND_MAX 8             /* a request's commands' frames */

typedef enum StateChangeState
{
    STATE_CHANGE_IDLE = 0,          /* not started, or ended */
    STATE_CHANGE_CALL = 1,          /* a target's write due at the next turn */
    STATE_CHANGE_WRITING = 2,       /* its confirm waited for */
    STATE_CHANGE_SYNC = 3,          /* the values waited for */
    STATE_CHANGE_READ = 4,          /* a target's read due at the next turn */
    STATE_CHANGE_READING = 5,       /* its confirm waited for */
    STATE_CHANGE_SENDING = 6        /* a send's confirm waited for */
} StateChangeState;

typedef enum StateChangeResult
{
    STATE_CHANGE_OPEN = 0,
    STATE_CHANGE_FINISHED = 1,      /* every target heard at its value, or with none every send confirmed */
    STATE_CHANGE_FAILED = 2,        /* not so within the change's timeout */
    STATE_CHANGE_REFUSED = 3,       /* the device answered a write or a send with another status than SUCCESS */
    STATE_CHANGE_CANCELLED = 4,
    STATE_CHANGE_REPLACED = 5,      /* by a later change of the same items, or one moving the same state */
    STATE_CHANGE_GONE = 6           /* the device left, or its resources were made anew */
} StateChangeResult;

typedef enum StateChangeVerified
{
    STATE_CHANGE_UNKNOWN = 0,       /* not heard since it was written */
    STATE_CHANGE_SYNCED = 1,
    STATE_CHANGE_NOT_SYNCED = 2
} StateChangeVerified;

typedef enum StateChangeEventType
{
    STATE_CHANGE_EV_TURN = 1,       /* the device may be sent to now */
    STATE_CHANGE_EV_DEADLINE = 2,
    STATE_CHANGE_EV_CONFIRMED = 3,  /* the send asked for last */
    STATE_CHANGE_EV_NOT_SENT = 4,   /* its confirm said it failed, or the network did not take it */
    STATE_CHANGE_EV_HEARD = 5,      /* `target`'s item set from the device, at its value or not */
    STATE_CHANGE_EV_WRITTEN = 6,    /* `target`'s Write Attributes Response, its `status` */
    STATE_CHANGE_EV_END = 7,        /* cancelled, replaced or gone: `result` */
    STATE_CHANGE_EV_SEND_STATUS = 8 /* send `target`'s Default Response, its `status` */
} StateChangeEventType;

typedef struct StateChangeEvent
{
    StateChangeEventType type;
    uint32_t nowMs;
    uint32_t target;
    int isSynced;                   /* HEARD */
    uint8_t status;                 /* WRITTEN, SEND_STATUS */
    StateChangeResult result;       /* END */
} StateChangeEvent;

typedef enum StateChangeActionType
{
    STATE_CHANGE_ACT_NONE = 0,
    STATE_CHANGE_ACT_WRITE = 1,     /* send `target`'s write */
    STATE_CHANGE_ACT_READ = 2,      /* send `target`'s read */
    STATE_CHANGE_ACT_SEND = 3       /* send `target`'s entry of the sends */
} StateChangeActionType;

typedef struct StateChangeAction
{
    StateChangeActionType type;
    uint32_t target;
    int isDone;                     /* the change ended with this event: its result is set */
} StateChangeAction;

typedef struct StateChangeTarget
{
    uint8_t verified;               /* StateChangeVerified */
    uint8_t isReadable;             /* it has a read function: else its write's answer verifies it */
    uint8_t isBySend;               /* the change's sends set it: verified, never written */
    uint8_t isReadBack;             /* its read confirmed since the sends were last sent */
    uint8_t isWritten;              /* its write confirmed since the last call */
    uint8_t status;                 /* its write's answer, when the device gave one: 0 SUCCESS */
} StateChangeTarget;

typedef struct StateChangeSend
{
    uint8_t isSent;                 /* confirmed since the last call */
    uint8_t status;                 /* its Default Response, when the device gave one: 0 SUCCESS */
} StateChangeSend;

/* What a change is made of, and how it starts. */
typedef struct StateChangeSpec
{
    uint32_t targetCount;
    uint8_t isReadable[STATE_CHANGE_TARGET_MAX];
    uint8_t isBySend[STATE_CHANGE_TARGET_MAX];
    uint32_t sendCount;
    int isVerifyFirst;              /* legacy's StateWaitSync; else StateCallFunction */
    uint32_t stateTimeoutMs;        /* 0: legacy's */
    uint32_t moveMs;                /* the values' wait after the sends, when longer: a move's transition */
    uint32_t changeMs;
} StateChangeSpec;

typedef struct StateChange
{
    StateChangeState state;
    StateChangeResult result;
    uint32_t targetCount;
    StateChangeTarget targets[STATE_CHANGE_TARGET_MAX];
    uint32_t sendCount;
    StateChangeSend sends[STATE_CHANGE_SEND_MAX];
    uint8_t isSentOnce;             /* every send confirmed at least once */
    uint8_t isMoving;               /* a send confirmed since the values were last waited for */
    uint32_t head;                  /* the target written or read now, or the send sent */
    uint32_t stateTimeoutMs;
    uint32_t moveMs;
    uint32_t endMs;                 /* the change's deadline */
    uint32_t deadlineMs;            /* the state's: a confirm's, or the values' */
    uint32_t writesSent;
    uint32_t reads;
    uint32_t sendsSent;
} StateChange;

/* A change as spec has it, started at nowMs; at most STATE_CHANGE_TARGET_MAX targets and
   STATE_CHANGE_SEND_MAX sends are taken. */
void StateChange_Start(StateChange *change, const StateChangeSpec *spec, uint32_t nowMs);

/* What to do after event; *action is always written. Nothing once the change ended. */
void StateChange_Handle(StateChange *change, const StateChangeEvent *event, StateChangeAction *action);

/* 1 while it is open. */
int StateChange_IsOpen(const StateChange *change);

/* 1 when the next turn sends: a write or a read is due. */
int StateChange_WantsTurn(const StateChange *change);

/* 1 while a send's confirm is waited for. */
int StateChange_IsSending(const StateChange *change);

/* 1 once every send was confirmed at least once; 0 for a change without sends. */
int StateChange_IsSentOnce(const StateChange *change);

/* Its targets given up, as a later change undoes them: its sends not yet out still go,
   and it is FINISHED once the last is confirmed. Nothing for a change without sends. */
void StateChange_DropTargets(StateChange *change);

/* When to call with STATE_CHANGE_EV_DEADLINE: the state's or the change's, the earlier;
   0 once it ended. */
int StateChange_Deadline(const StateChange *change, uint32_t *atMs);

#endif /* STATE_CHANGE_H */
