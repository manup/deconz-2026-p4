/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_READ_H
#define MODEL_READ_H

/* A device's items read, as legacy deCONZ's poll states read them (device.cpp,
   DEV_GetPollItems and DEV_Poll*StateHandler); each outcome against legacy's in
   docs/internals/read-parity.md. A pure state machine, one per device, the caller's
   struct; the model says which items are due, sends what it asks for and hands back
   what came of it.

   A visit: the items due, in the DDF's order, each read in turn with a Read Attributes
   of its read function (zcl:attr). Its confirm is waited for MODEL_READ_CONFIRM_WITHIN_MS,
   its answer then MODEL_READ_ANSWER_RX_ON_MS, or _RX_OFF_MS for a sleeper; an item whose
   read fails, by its confirm, no confirm or no answer, is tried again, at most
   MODEL_READ_ATTEMPTS times, and then left for its next interval. One the network did
   not take is tried again after the answer's wait. The visit ends with its last item.

   Where legacy goes on reading a device that answers nothing, each visit every item
   three times, p4 backs off, as the owner asked of the binding rounds (2026-11-19:
   "indeed this should be exponatial backoff"): a visit ends once an item is given up
   and nothing in it was answered, and after such a visit the device's reads rest
   MODEL_READ_REST_MS, twice as long after each that follows it, an hour at most; any
   frame from the device ends the rest (ModelRead_Heard). */

#include <stdint.h>
#include "model_item.h"

#define MODEL_READ_QUEUE_MAX 32                 /* items a visit reads: the bench's most is 10 */
#define MODEL_READ_ATTEMPTS 3                   /* legacy's MaxPollItemRetries */
#define MODEL_READ_CONFIRM_WITHIN_MS 20000      /* MaxConfirmTimeout */
#define MODEL_READ_ANSWER_RX_ON_MS 2000         /* RxOnWhenIdleResponseTime */
#define MODEL_READ_ANSWER_RX_OFF_MS 8000        /* RxOffWhenIdleResponseTime */
#define MODEL_READ_INTERVAL_DEFAULT_S 30        /* an item with a read function and no refresh.interval */
#define MODEL_READ_REST_MS 5000                 /* after the first visit nothing answered */
#define MODEL_READ_REST_MAX_MS 3600000u

typedef enum ModelReadState
{
    MODEL_READ_IDLE = 0,            /* no visit */
    MODEL_READ_WAIT = 1,            /* the network did not take the last: the next is sent at the deadline */
    MODEL_READ_SENT = 2,            /* its confirm waited for */
    MODEL_READ_ANSWER = 3           /* confirmed, its answer waited for */
} ModelReadState;

typedef enum ModelReadEventType
{
    MODEL_READ_EV_DEADLINE = 1,
    MODEL_READ_EV_CONFIRMED = 2,
    MODEL_READ_EV_NOT_SENT = 3,     /* its confirm said it failed */
    MODEL_READ_EV_BUSY = 4,         /* the network did not take it */
    MODEL_READ_EV_ANSWERED = 5      /* a response of the read's cluster and sequence number */
} ModelReadEventType;

typedef struct ModelReadEvent
{
    ModelReadEventType type;
    uint32_t nowMs;
    uint32_t step;
    int isUnsupported;              /* ANSWERED: the attribute is not the device's (UNSUPPORTED_ATTRIBUTE) */
} ModelReadEvent;

typedef enum ModelReadActionType
{
    MODEL_READ_ACT_NONE = 0,
    MODEL_READ_ACT_SEND = 1,        /* send the read of `item` for `step`, and call again at `deadlineMs` */
    MODEL_READ_ACT_WAIT = 2         /* nothing to send; call again at `deadlineMs` */
} ModelReadActionType;

typedef struct ModelReadNotes
{
    int isAnswered;                 /* the item at `item` was answered */
    int isUnsupported;              /* and not the device's: the caller marks it */
    int isGivenUp;                  /* its last attempt failed */
    int isVisitDone;
    int isQuiet;                    /* the visit ended with nothing answered: the reads rest */
    uint32_t item;
} ModelReadNotes;

typedef struct ModelReadAction
{
    ModelReadActionType type;
    uint32_t item;                  /* the caller's index of the item to read */
    uint32_t step;
    uint32_t deadlineMs;
    ModelReadNotes notes;
} ModelReadAction;

typedef struct ModelReadEntry
{
    uint32_t item;
    uint32_t attempts;
} ModelReadEntry;

typedef struct ModelRead
{
    ModelReadState state;
    uint32_t step;                  /* counts every read sent */
    uint32_t deadlineMs;
    int isRxOn;
    uint32_t head;                  /* the entry read now */
    uint32_t count;
    ModelReadEntry queue[MODEL_READ_QUEUE_MAX];
    int isVisitAnswered;            /* some read of the visit running was answered */
    uint32_t quiet;                 /* visits in a row that ended with nothing answered */
    uint32_t restUntilMs;           /* while quiet: no visit before */
    uint32_t dropped;               /* items due beyond MODEL_READ_QUEUE_MAX, read in a later visit */
    uint32_t stale;                 /* events of an older step, or of no visit, ignored */
} ModelRead;

void ModelRead_Init(ModelRead *read, int isRxOn);

/* 1 when item is to be read at nowMs: its read function a zcl:attr one with a cluster
   and an attribute, not answered as unsupported, and neither a value from the device nor
   an answer to its read within its refresh interval (MODEL_READ_INTERVAL_DEFAULT_S when
   it gives none): an answer whose value its script could not set waits its interval
   too, so it is not read on every visit. */
int ModelRead_IsDue(const ModelItem *item, uint32_t nowMs);

/* How long the reads rest after the quiet-th visit in a row with nothing answered. */
uint32_t ModelRead_RestMs(uint32_t quiet);

/* A frame from the device: the rest is over. */
void ModelRead_Heard(ModelRead *read);

/* A visit of the items due, the caller's indices in their order; the first sent at once.
   Nothing to do while a visit runs or the reads rest, and none when no item is due. */
void ModelRead_Visit(ModelRead *read, const uint32_t *items, uint32_t count, uint32_t nowMs, ModelReadAction *action);

/* What to do after event; *action is always written. */
void ModelRead_Handle(ModelRead *read, const ModelReadEvent *event, ModelReadAction *action);

int ModelRead_IsRunning(const ModelRead *read);

/* The caller's items from first + count on moved down by count, as the model packs its
   pool when a device's items are released: the visit's indices follow them. */
void ModelRead_Moved(ModelRead *read, uint32_t first, uint32_t count);

/* When to call again with MODEL_READ_EV_DEADLINE; 0 when nothing waits. */
int ModelRead_Deadline(const ModelRead *read, uint32_t *atMs);

/* The answer the read sent last waits for, while one does. */
int ModelRead_IsWaiting(const ModelRead *read);

#endif /* MODEL_READ_H */
