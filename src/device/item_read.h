/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ITEM_READ_H
#define ITEM_READ_H

/* A device's items read, as legacy deCONZ's poll states read them (device.cpp,
   DEV_GetPollItems and DEV_Poll*StateHandler). A pure state machine, one per device, the caller's
   struct; the device layer says which items are due, sends what it asks for and hands
   back what came of it.

   A visit: the items due, in the DDF's order, each read in turn with a Read Attributes
   of its read function (zcl:attr). Its confirm is waited for ITEM_READ_CONFIRM_WITHIN_MS,
   its answer then ITEM_READ_ANSWER_RX_ON_MS, or _RX_OFF_MS for a sleeper; an item whose
   read fails, by its confirm, no confirm or no answer, is tried again, at most
   ITEM_READ_ATTEMPTS times, and then left for its next interval. One the network did
   not take is tried again after the answer's wait; one it held for a save of its own
   state too, but as no attempt, and the device not taken for quiet. The visit ends with
   its last item.

   Where legacy goes on reading a device that answers nothing, each visit every item
   three times, p4 backs off, as the owner asked of the binding rounds (2026-11-19:
   "indeed this should be exponatial backoff"): a visit ends once an item is given up
   and nothing in it was answered, and after such a visit the device's reads rest
   ITEM_READ_REST_MS, twice as long after each that follows it, an hour at most; any
   frame from the device ends the rest (ItemRead_Heard). */

#include <stdint.h>
#include "device_item.h"
#include "model_item.h"

#define ITEM_READ_QUEUE_MAX 32                 /* items a visit reads: the bench's most is 10 */
#define ITEM_READ_ATTEMPTS 3                   /* legacy's MaxPollItemRetries */
#define ITEM_READ_CONFIRM_WITHIN_MS 20000      /* MaxConfirmTimeout */
#define ITEM_READ_ANSWER_RX_ON_MS 2000         /* RxOnWhenIdleResponseTime */
#define ITEM_READ_ANSWER_RX_OFF_MS 8000        /* RxOffWhenIdleResponseTime */
#define ITEM_READ_INTERVAL_DEFAULT_S 30        /* an item with a read function and no refresh.interval */
#define ITEM_READ_REST_MS 5000                 /* after the first visit nothing answered */
#define ITEM_READ_REST_MAX_MS 3600000u

typedef enum ItemReadState
{
    ITEM_READ_IDLE = 0,            /* no visit */
    ITEM_READ_WAIT = 1,            /* the network did not take the last: the next is sent at the deadline */
    ITEM_READ_SENT = 2,            /* its confirm waited for */
    ITEM_READ_ANSWER = 3           /* confirmed, its answer waited for */
} ItemReadState;

typedef enum ItemReadEventType
{
    ITEM_READ_EV_DEADLINE = 1,
    ITEM_READ_EV_CONFIRMED = 2,
    ITEM_READ_EV_NOT_SENT = 3,     /* its confirm said it failed */
    ITEM_READ_EV_BUSY = 4,         /* the network did not take it */
    ITEM_READ_EV_ANSWERED = 5,     /* a response of the read's cluster and sequence number */
    ITEM_READ_EV_HELD = 6          /* the network held it for a save, never sent */
} ItemReadEventType;

typedef struct ItemReadEvent
{
    ItemReadEventType type;
    uint32_t nowMs;
    uint32_t step;
    int isUnsupported;              /* ANSWERED: the attribute is not the device's (UNSUPPORTED_ATTRIBUTE) */
} ItemReadEvent;

typedef enum ItemReadActionType
{
    ITEM_READ_ACT_NONE = 0,
    ITEM_READ_ACT_SEND = 1,        /* send the read of `item` for `step`, and call again at `deadlineMs` */
    ITEM_READ_ACT_WAIT = 2         /* nothing to send; call again at `deadlineMs` */
} ItemReadActionType;

typedef struct ItemReadNotes
{
    int isAnswered;                 /* the item at `item` was answered */
    int isUnsupported;              /* and not the device's: the caller marks it */
    int isGivenUp;                  /* its last attempt failed */
    int isVisitDone;
    int isQuiet;                    /* the visit ended with nothing answered: the reads rest */
    uint32_t item;
} ItemReadNotes;

typedef struct ItemReadAction
{
    ItemReadActionType type;
    uint32_t item;                  /* the caller's index of the item to read */
    uint32_t step;
    uint32_t deadlineMs;
    ItemReadNotes notes;
} ItemReadAction;

typedef struct ItemReadEntry
{
    uint32_t item;
    uint32_t attempts;
} ItemReadEntry;

typedef struct ItemRead
{
    ItemReadState state;
    uint32_t step;                  /* counts every read sent */
    uint32_t deadlineMs;
    int isRxOn;
    uint32_t head;                  /* the entry read now */
    uint32_t count;
    ItemReadEntry queue[ITEM_READ_QUEUE_MAX];
    int isVisitAnswered;            /* some read of the visit running was answered */
    uint32_t quiet;                 /* visits in a row that ended with nothing answered */
    uint32_t restUntilMs;           /* while quiet: no visit before */
    uint32_t dropped;               /* items due beyond ITEM_READ_QUEUE_MAX, read in a later visit */
    uint32_t stale;                 /* events of an older step, or of no visit, ignored */
} ItemRead;

void ItemRead_Init(ItemRead *read, int isRxOn);

/* 1 when item, with what the device layer keeps beside it, is to be read at nowMs: its
   DDF item's read function a zcl:attr one with a cluster and an attribute, not answered
   as unsupported, and neither a value from the device nor an answer to its read within
   its refresh interval (ITEM_READ_INTERVAL_DEFAULT_S when it gives none): an answer
   whose value its script could not set waits its interval too, so it is not read on
   every visit. */
int ItemRead_IsDue(const ModelItem *item, const DeviceItem *beside, uint32_t nowMs);

/* How long the reads rest after the quiet-th visit in a row with nothing answered. */
uint32_t ItemRead_RestMs(uint32_t quiet);

/* A frame from the device: the rest is over. */
void ItemRead_Heard(ItemRead *read);

/* A visit of the items due, the caller's indices in their order; the first sent at once.
   Nothing to do while a visit runs or the reads rest, and none when no item is due. */
void ItemRead_Visit(ItemRead *read, const uint32_t *items, uint32_t count, uint32_t nowMs, ItemReadAction *action);

/* What to do after event; *action is always written. */
void ItemRead_Handle(ItemRead *read, const ItemReadEvent *event, ItemReadAction *action);

int ItemRead_IsRunning(const ItemRead *read);

/* The caller's items from first + count on moved down by count, as the model packs its
   pool when a device's items are released: the visit's indices follow them. */
void ItemRead_Moved(ItemRead *read, uint32_t first, uint32_t count);

/* When to call again with ITEM_READ_EV_DEADLINE; 0 when nothing waits. */
int ItemRead_Deadline(const ItemRead *read, uint32_t *atMs);

/* The answer the read sent last waits for, while one does. */
int ItemRead_IsWaiting(const ItemRead *read);

#endif /* ITEM_READ_H */
