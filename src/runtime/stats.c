/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/message_rw.h"
#include "dc_mem.h"
#include "rt.h"
#include "stats.h"

static void statsName(char *out, DcStr name)
{
    if (name.length > STATS_NAME_MAX - 1)
        name.length = STATS_NAME_MAX - 1;

    Dc_memcpy(out, name.text, name.length);
    out[name.length] = '\0';
}

void Stats_Begin(StatsReport *report, DcStr source, DcStr thread)
{
    Dc_memset(report, 0, (uint32_t)sizeof(*report));
    statsName(report->source, source);
    statsName(report->thread, thread);
}

void Stats_Region(StatsReport *report, DcStr name, uint8_t kind, uint64_t size, uint64_t used, uint64_t peak,
                  uint32_t refused)
{
    StatsRegion *region;

    if (report->regionCount == STATS_REGION_MAX)
        return;

    region = &report->regions[report->regionCount];
    report->regionCount++;
    statsName(region->name, name);
    region->kind = kind;
    region->size = size;
    region->used = used;
    region->peak = peak;
    region->refused = refused;
}

void Stats_Counter(StatsReport *report, DcStr name, uint64_t value)
{
    StatsCounter *counter;

    if (report->counterCount == STATS_COUNTER_MAX)
        return;

    counter = &report->counters[report->counterCount];
    report->counterCount++;
    statsName(counter->name, name);
    counter->value = value;
}

int Stats_IsAsk(struct am_message *msg, uint16_t *tag)
{
    if (msg->id != STATS_M_ASK)
        return 0;

    *tag = AM_MessageGetU16(msg);
    return msg->status == AM_MSG_STATUS_OK;
}

DcStatus Stats_Ask(am_actor_id asker, am_actor_id owner, uint16_t tag)
{
    struct am_message *msg = Rt_NewMessage(asker, owner, STATS_M_ASK);

    if (!msg)
        return DC_ERR_NO_SPACE;

    AM_MessagePutU16(msg, tag);
    AM_MessagePutU8(msg, 0);            /* the service's least message is 3 octets */
    return Rt_Send(msg);
}

DcStatus Stats_Send(am_actor_id owner, am_actor_id asker, uint16_t tag, const StatsReport *report)
{
    struct am_message *msg = Rt_NewMessage(owner, asker, STATS_M_REPORT);

    if (!msg)
        return DC_ERR_NO_SPACE;

    Stats_PutReport(msg, tag, report);
    return Rt_Send(msg);
}

static void statsPutName(struct am_message *msg, const char *name)
{
    AM_MessagePutString(msg, name, Dc_strnlen(name, STATS_NAME_MAX - 1));
}

static int statsGetName(struct am_message *msg, char *out)
{
    am_string text = AM_MessageGetString(msg);

    if (text.size > STATS_NAME_MAX - 1)
        return 0;

    statsName(out, DcStr_Make((const char *)text.data, text.size));
    return 1;
}

void Stats_PutReport(struct am_message *msg, uint16_t tag, const StatsReport *report)
{
    uint32_t i;

    AM_MessagePutU16(msg, tag);
    statsPutName(msg, report->source);
    statsPutName(msg, report->thread);
    AM_MessagePutU8(msg, (unsigned char)report->regionCount);

    for (i = 0; i < report->regionCount; i++)
    {
        statsPutName(msg, report->regions[i].name);
        AM_MessagePutU8(msg, report->regions[i].kind);
        AM_MessagePutU64(msg, report->regions[i].size);
        AM_MessagePutU64(msg, report->regions[i].used);
        AM_MessagePutU64(msg, report->regions[i].peak);
        AM_MessagePutU32(msg, report->regions[i].refused);
    }

    AM_MessagePutU8(msg, (unsigned char)report->counterCount);

    for (i = 0; i < report->counterCount; i++)
    {
        statsPutName(msg, report->counters[i].name);
        AM_MessagePutU64(msg, report->counters[i].value);
    }
}

DcStatus Stats_GetReport(struct am_message *msg, uint16_t *tag, StatsReport *report)
{
    int isWhole = 1;
    uint32_t i;

    Dc_memset(report, 0, (uint32_t)sizeof(*report));
    *tag = AM_MessageGetU16(msg);
    isWhole &= statsGetName(msg, report->source);
    isWhole &= statsGetName(msg, report->thread);
    report->regionCount = AM_MessageGetU8(msg);

    if (report->regionCount > STATS_REGION_MAX)
        return DC_ERR_INVALID;

    for (i = 0; i < report->regionCount; i++)
    {
        isWhole &= statsGetName(msg, report->regions[i].name);
        report->regions[i].kind = AM_MessageGetU8(msg);
        report->regions[i].size = AM_MessageGetU64(msg);
        report->regions[i].used = AM_MessageGetU64(msg);
        report->regions[i].peak = AM_MessageGetU64(msg);
        report->regions[i].refused = AM_MessageGetU32(msg);
    }

    report->counterCount = AM_MessageGetU8(msg);

    if (report->counterCount > STATS_COUNTER_MAX)
        return DC_ERR_INVALID;

    for (i = 0; i < report->counterCount; i++)
    {
        isWhole &= statsGetName(msg, report->counters[i].name);
        report->counters[i].value = AM_MessageGetU64(msg);
    }

    if (!isWhole || msg->status != AM_MSG_STATUS_OK || msg->pos != msg->size)
        return DC_ERR_INVALID;

    return DC_OK;
}
