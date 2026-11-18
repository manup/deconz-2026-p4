/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef STATS_H
#define STATS_H

/* What an actor reports of itself for the web app's overview (webapp-plan.md §2): its
   fixed regions of memory and its counters, copied on its own thread, so no other
   thread reads its state. Asked with STATS_M_ASK, answered with STATS_M_REPORT; the
   report is a value, its names copied into it, nothing pointing into the owner. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "dc_str.h"

/* notify, anyone to an owner: u16 tag */
#define STATS_M_ASK     AM_MESSAGE_ID_COMMON_NOTIFY(10)
/* notify, owner to the one that asked: u16 tag, then the report (Stats_PutReport) */
#define STATS_M_REPORT  AM_MESSAGE_ID_COMMON_NOTIFY(11)

#define STATS_NAME_MAX 24                   /* a name and its terminator */
#define STATS_REGION_MAX 8
#define STATS_COUNTER_MAX 32

#define STATS_REGION_BYTES 0                /* its size, used and peak in bytes */
#define STATS_REGION_ENTRIES 1              /* in entries of a table */
#define STATS_REGION_FIXED 2                /* bytes, used whole from the start: its size alone */
#define STATS_REGION_HEAP 3                 /* bytes an allocator hands out: how many, not where */

typedef struct StatsRegion
{
    char name[STATS_NAME_MAX];
    uint8_t kind;                           /* STATS_REGION_* */
    uint64_t size;
    uint64_t used;
    uint64_t peak;
    uint32_t refused;
} StatsRegion;

typedef struct StatsCounter
{
    char name[STATS_NAME_MAX];
    uint64_t value;
} StatsCounter;

typedef struct StatsReport
{
    char source[STATS_NAME_MAX];            /* "store" */
    char thread[STATS_NAME_MAX];            /* "store" */
    uint32_t regionCount;
    StatsRegion regions[STATS_REGION_MAX];
    uint32_t counterCount;
    StatsCounter counters[STATS_COUNTER_MAX];
} StatsReport;

/* An empty report of source, on thread. Names longer than STATS_NAME_MAX - 1 are cut. */
void Stats_Begin(StatsReport *report, DcStr source, DcStr thread);
/* A region or a counter added; one past the room is left out. */
void Stats_Region(StatsReport *report, DcStr name, uint8_t kind, uint64_t size, uint64_t used, uint64_t peak,
                  uint32_t refused);
void Stats_Counter(StatsReport *report, DcStr name, uint64_t value);

/* 1 and the tag when msg is a STATS_M_ASK. */
int Stats_IsAsk(struct am_message *msg, uint16_t *tag);
/* A STATS_M_REPORT of report from owner to asker, answering tag. */
DcStatus Stats_Send(am_actor_id owner, am_actor_id asker, uint16_t tag, const StatsReport *report);
/* A STATS_M_ASK from asker to owner. */
DcStatus Stats_Ask(am_actor_id asker, am_actor_id owner, uint16_t tag);

void Stats_PutReport(struct am_message *msg, uint16_t tag, const StatsReport *report);
/* DC_ERR_INVALID for a message that is no whole report, or one past the room. */
DcStatus Stats_GetReport(struct am_message *msg, uint16_t *tag, StatsReport *report);

#endif /* STATS_H */
