/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The binding rounds over any sequence of events, answers of any content, of the
   current step or of older ones, for a DDF of three unicast bindings (one with eight
   reports of two manufacturer codes) and a groupcast one, whose config/group names a
   group or none, and a table's records to a device the model marks unknown or not.

   Held: one request out at a time (a send always comes with a new step, one past the
   last); an event of another step changes nothing but the stale count; the iterators
   stay within the bindings and reports; a frame asks at most six records, all of the
   binding at hand and of one manufacturer code, never of the groupcast one; that one is
   bound to its group only, and a group binding unbound only of its cluster and endpoint
   and to another group; a running round always has a deadline;
   and a round ends: from any point, deadlines alone bring it back to READY within two. */

#include "dc_mem.h"
#include "fuzz.h"
#include "bind_round.h"

#define FUZZ_BIND_EVENTS 256
#define FUZZ_BIND_IEEE 0xF0D1B8FFFE000001u
#define FUZZ_BIND_COORDINATOR 0x00212EFFFF0A0B0Cu

static const uint16_t s_group[1] = { 0x4e20 };
static DdfReport s_reports[10];
static DdfBinding s_bindings[4];
static DdfDevice s_ddf;
static const uint16_t s_clusters[] = { 0x0006, 0x0702, 0x0b04, 0x0008, 0x0300 };

static void fuzzDdf(void)
{
    uint32_t i;

    Dc_memset(s_reports, 0, sizeof(s_reports));
    Dc_memset(s_bindings, 0, sizeof(s_bindings));
    Dc_memset(&s_ddf, 0, sizeof(s_ddf));

    for (i = 0; i < 10; i++)
    {
        s_reports[i].at = (uint16_t)(0x0500 + i);
        s_reports[i].dt = 0x21;
        s_reports[i].min = 1;
        s_reports[i].max = 300;
        s_reports[i].change = i;
    }

    s_reports[0].at = 0x0000;
    s_reports[0].dt = 0x10;
    s_reports[1].dt = 0x25;
    s_reports[8].hasMf = 1;
    s_reports[8].mf = 0x115f;
    s_reports[9].hasMf = 1;
    s_reports[9].mf = 0x115f;
    s_bindings[0].cluster = 0x0006;
    s_bindings[0].srcEp = 0x01;
    s_bindings[0].reports = &s_reports[0];
    s_bindings[0].reportCount = 1;
    s_bindings[1].cluster = 0x0702;
    s_bindings[1].srcEp = 0x01;
    s_bindings[1].reports = &s_reports[1];
    s_bindings[1].reportCount = 1;
    s_bindings[2].cluster = 0x0b04;
    s_bindings[2].srcEp = 0x01;
    s_bindings[2].reports = &s_reports[2];
    s_bindings[2].reportCount = 8;
    s_bindings[3].cluster = 0x0008;
    s_bindings[3].srcEp = 0x01;
    s_bindings[3].isGroupcast = 1;
    s_ddf.bindings = s_bindings;
    s_ddf.bindingCount = 4;
}

static BindRoundEventType fuzzAwaited(const BindRound *bind, BindRoundEventType otherwise)
{
    switch (bind->state)
    {
    case BIND_ROUND_READ_TABLE:
        return BIND_ROUND_EV_TABLE;

    case BIND_ROUND_CREATE:
        return BIND_ROUND_EV_BOUND;

    case BIND_ROUND_READ_CONFIG:
        return BIND_ROUND_EV_CONFIG;

    case BIND_ROUND_CONFIGURE:
        return BIND_ROUND_EV_CONFIGURED;

    case BIND_ROUND_REMOVE:
        return BIND_ROUND_EV_UNBOUND;

    default:
        return otherwise;
    }
}

static void fuzzTable(FuzzInput *in, ZdpCodecMgmtBindRsp *table)
{
    ZdpCodecBindingRecord *record;
    uint8_t byte;
    uint32_t i;

    Dc_memset(table, 0, sizeof(*table));
    byte = Fuzz_Byte(in);
    table->status = 0;

    if ((byte & 0x07) == 0x07)
        table->status = (uint8_t)(0x80 + (byte >> 3) % 16);

    table->entries = (uint8_t)(Fuzz_Byte(in) % 12);
    table->startIndex = (uint8_t)(Fuzz_Byte(in) % 12);
    table->count = (uint8_t)(Fuzz_Byte(in) % 5);
    table->recordCount = table->count;

    for (i = 0; i < table->recordCount; i++)
    {
        record = &table->records[i];
        byte = Fuzz_Byte(in);
        record->srcIeee = FUZZ_BIND_IEEE;
        record->srcEndpoint = (uint8_t)(1 + (byte & 0x01));
        record->clusterId = s_clusters[(byte >> 1) % 5];
        record->dstMode = ZDP_ADDR_MODE_IEEE;
        record->dstIeee = FUZZ_BIND_COORDINATOR;
        record->dstEndpoint = (uint8_t)(1 + ((byte >> 4) & 0x01));

        if ((byte & 0x40) != 0)
            record->dstIeee = FUZZ_BIND_IEEE;

        /* a group record to the binding's group, or to another */
        if ((byte & 0x80) != 0)
        {
            record->dstMode = ZDP_ADDR_MODE_GROUP;
            record->dstGroup = (uint16_t)(0x4e20 + ((byte >> 5) & 0x01));
        }
    }
}

/* The records asked, each as the DDF has it or changed by the input. */
static uint32_t fuzzConfig(FuzzInput *in, const BindRound *bind, ZclCodecReporting *records, uint16_t *mf)
{
    const DdfReport *ddf;
    uint32_t count = Fuzz_Byte(in) % (ZCL_CODEC_REPORTING_MAX + 1);
    uint32_t i;
    uint8_t byte;

    *mf = 0;

    for (i = 0; i < count; i++)
    {
        Dc_memset(&records[i], 0, sizeof(records[i]));
        byte = Fuzz_Byte(in);
        records[i].attributeId = (uint16_t)(0x0500 + byte % 12);

        if (i < bind->askedCount)
        {
            ddf = bind->reports[bind->asked[i]].ddf;
            records[i].attributeId = ddf->at;
            records[i].minInterval = ddf->min;
            records[i].maxInterval = ddf->max;
            records[i].change = ddf->change;
            *mf = ddf->mf;
        }

        if ((byte & 0x80) != 0)
            records[i].status = 0x8b;

        if ((byte & 0x40) != 0)
            records[i].maxInterval++;
    }

    if ((Fuzz_Byte(in) & 0x0f) == 0)
        *mf = 0x1234;

    return count;
}

static void fuzzCheck(const BindRound *before, const BindRound *after, const BindRoundEvent *event,
                      const BindRoundAction *action)
{
    const BindRoundEntry *entry;
    uint16_t mf;
    uint32_t atMs;
    uint32_t i;
    uint32_t j;
    int isOfBinding;

    if (action->type == BIND_ROUND_ACT_SEND)
        FUZZ_REQUIRE(after->step == before->step + 1 && action->step == after->step);
    else
        FUZZ_REQUIRE(after->step == before->step);

    if (BindRound_IsRunning(before) && event->type != BIND_ROUND_EV_AWAKE && event->step != before->step)
    {
        FUZZ_REQUIRE(action->type == BIND_ROUND_ACT_NONE && after->state == before->state);
        FUZZ_REQUIRE(after->stale == before->stale + 1);
    }

    FUZZ_REQUIRE(after->bindingIter <= after->bindingCount && after->askedCount <= ZCL_CODEC_REPORTING_MAX);
    FUZZ_REQUIRE(after->strayCount <= BIND_ROUND_STRAY_MAX && after->removals <= BIND_ROUND_REMOVALS_MAX);
    FUZZ_REQUIRE(after->state == BIND_ROUND_OFF || BindRound_Deadline(after, &atMs) ||
                 (after->state == BIND_ROUND_READY && after->isWaitingOnAwake));

    if (after->bindingIter < after->bindingCount)
    {
        entry = &after->bindings[after->bindingIter];
        FUZZ_REQUIRE(after->reportIter <= entry->reportCount && after->configIter <= entry->reportCount);
    }

    if (action->type != BIND_ROUND_ACT_SEND)
        return;

    FUZZ_REQUIRE(BindRound_IsRunning(after));

    /* a groupcast binding is bound to its group only, and only while config/group names one */
    if (action->request == BIND_ROUND_REQ_BIND && after->bindings[action->binding].isGroupcast)
        FUZZ_REQUIRE(after->bindings[action->binding].group == 0x4e20);

    /* a unicast binding removed is the coordinator's or one a table named, to a device the model marked unknown */
    if (action->request == BIND_ROUND_REQ_UNBIND && action->stray.dstMode == ZDP_ADDR_MODE_IEEE)
        FUZZ_REQUIRE(action->stray.dstIeee == FUZZ_BIND_COORDINATOR || action->stray.dstIeee == FUZZ_BIND_IEEE);

    if (action->request == BIND_ROUND_REQ_UNBIND && action->stray.dstMode == ZDP_ADDR_MODE_GROUP)
        FUZZ_REQUIRE(action->stray.clusterId == 0x0008 && action->stray.srcEndpoint == 0x01 &&
                     action->stray.group != after->bindings[3].group);

    if (action->request != BIND_ROUND_REQ_READ_CONFIG && action->request != BIND_ROUND_REQ_CONFIGURE)
        return;

    entry = &after->bindings[action->binding];
    FUZZ_REQUIRE(action->binding < after->bindingCount && !entry->isGroupcast);
    FUZZ_REQUIRE(action->recordCount >= 1 && action->recordCount <= ZCL_CODEC_REPORTING_MAX);

    for (i = 0; i < action->recordCount; i++)
    {
        isOfBinding = 0;

        for (j = 0; j < entry->reportCount; j++)
        {
            mf = 0;

            if (after->reports[entry->firstReport + j].ddf->hasMf)
                mf = after->reports[entry->firstReport + j].ddf->mf;

            if (after->reports[entry->firstReport + j].ddf->at == action->records[i].attributeId &&
                mf == action->manufacturerCode)
                isOfBinding = 1;
        }

        FUZZ_REQUIRE(isOfBinding);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static BindRound bind;
    static BindRound before;
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX];
    ZdpCodecMgmtBindRsp table;
    BindRoundEvent event;
    BindRoundAction action;
    FuzzInput in;
    uint32_t nowMs = 1000;
    uint32_t i;
    uint8_t byte;

    Fuzz_Begin(&in, data, size);
    fuzzDdf();
    byte = Fuzz_Byte(&in);
    s_ddf.hasMgmtBind = (byte & 0x01) != 0;
    s_ddf.supportsMgmtBind = (byte & 0x02) != 0;
    BindRound_Init(&bind, &s_ddf, FUZZ_BIND_IEEE, (byte & 0x04) != 0);
    FUZZ_REQUIRE(bind.bindingCount == 4 && bind.reportCount == 10 && bind.bindings[3].isGroupcast &&
                 bind.bindings[3].reportCount == 0);

    /* the groupcast binding's group, or none, as config/group names it */
    if ((byte & 0x08) != 0)
        BindRound_SetGroups(&bind, s_group, 1);

    BindRound_Start(&bind, FUZZ_BIND_COORDINATOR, nowMs, 1);

    for (i = 0; i < FUZZ_BIND_EVENTS && !Fuzz_AtEnd(&in); i++)
    {
        Dc_memset(&event, 0, sizeof(event));
        byte = Fuzz_Byte(&in);
        event.type = (BindRoundEventType)(1 + byte % 10);

        /* half the time the answer the round waits for, so that rounds reach their end */
        if ((byte & 0x08) != 0)
            event.type = fuzzAwaited(&bind, event.type);

        nowMs += Fuzz_Byte(&in) * 100u;

        /* now and then a long way on: past the hour, past a binding's 1800 s */
        if ((byte & 0x10) != 0)
            nowMs += BIND_ROUND_FRESH_MS;

        event.nowMs = nowMs;
        event.step = bind.step;

        if ((byte & 0x80) != 0)
            event.step = bind.step - 1 + (uint32_t)((byte >> 5) & 0x03);

        event.isAtCapacity = (byte & 0x20) != 0 && (byte & 0x40) != 0;
        event.status = 0;

        if ((Fuzz_Byte(&in) & 0x07) == 0)
            event.status = 0x86;

        if (event.type == BIND_ROUND_EV_TABLE)
        {
            fuzzTable(&in, &table);
            event.table = &table;
            event.unknownMask = Fuzz_Byte(&in);
        }
        else if (event.type == BIND_ROUND_EV_CONFIG)
        {
            event.recordCount = fuzzConfig(&in, &bind, records, &event.manufacturerCode);
            event.records = records;
        }

        before = bind;
        BindRound_Handle(&bind, &event, &action);
        fuzzCheck(&before, &bind, &event, &action);
    }

    /* deadlines alone end a running round */
    for (i = 0; i < 2 && BindRound_IsRunning(&bind); i++)
    {
        Dc_memset(&event, 0, sizeof(event));
        event.type = BIND_ROUND_EV_DEADLINE;
        nowMs += BIND_ROUND_CONFIRM_WITHIN_MS;
        event.nowMs = nowMs;
        event.step = bind.step;
        BindRound_Handle(&bind, &event, &action);
    }

    FUZZ_REQUIRE(!BindRound_IsRunning(&bind));
    return 0;
}
