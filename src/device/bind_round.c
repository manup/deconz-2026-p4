/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "bind_round.h"
#include "dc_mem.h"

/* Time passed since sinceMs at nowMs, across the wrap of a 32-bit millisecond clock. */
static uint32_t bindRoundAge(uint32_t sinceMs, uint32_t nowMs)
{
    return nowMs - sinceMs;
}

static int bindRoundIsDue(uint32_t deadlineMs, uint32_t nowMs)
{
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

/* a report's manufacturer code, 0 when the DDF states none, as legacy reads it */
static uint16_t bindRoundMf(const DdfReport *report)
{
    if (report->hasMf)
        return report->mf;

    return 0;
}

static uint32_t bindRoundAnswerWithin(const BindRound *bind)
{
    if (bind->isRxOn)
        return BIND_ROUND_ANSWER_RX_ON_MS;

    return BIND_ROUND_ANSWER_RX_OFF_MS;
}

/* The entry a DDF binding merges into, legacy's isSame: the same cluster and source
   endpoint, and both unicast (every unicast destination being the coordinator) or both
   groupcast of the same config.group index; bindingCount when none. */
static uint32_t bindRoundEntryOf(const BindRound *bind, const DdfBinding *ddf)
{
    const DdfBinding *other;
    uint32_t i;

    for (i = 0; i < bind->bindingCount; i++)
    {
        other = bind->bindings[i].ddf;

        if (other->cluster != ddf->cluster || other->srcEp != ddf->srcEp || other->isGroupcast != ddf->isGroupcast)
            continue;

        if (!ddf->isGroupcast || other->configGroup == ddf->configGroup)
            return i;
    }

    return bind->bindingCount;
}

static int bindRoundHasReport(const BindRound *bind, const BindRoundEntry *entry, uint16_t attributeId)
{
    uint32_t i;

    for (i = 0; i < entry->reportCount; i++)
    {
        if (bind->reports[entry->firstReport + i].ddf->at == attributeId)
            return 1;
    }

    return 0;
}

/* The reports of every DDF binding merged into entry, the first of each attribute kept. */
static void bindRoundTakeReports(BindRound *bind, BindRoundEntry *entry, const DdfDevice *ddf, uint32_t index)
{
    const DdfBinding *b;
    uint32_t i;
    uint32_t j;

    entry->firstReport = bind->reportCount;

    for (i = 0; i < ddf->bindingCount; i++)
    {
        b = &ddf->bindings[i];

        /* legacy merges a groupcast binding's reports too, and never reads them */
        if (b->isGroupcast || bindRoundEntryOf(bind, b) != index)
            continue;

        for (j = 0; j < b->reportCount; j++)
        {
            if (bindRoundHasReport(bind, entry, b->reports[j].at))
                continue;

            if (bind->reportCount >= BIND_ROUND_REPORT_MAX)
            {
                bind->dropped++;
                continue;
            }

            Dc_memset(&bind->reports[bind->reportCount], 0, sizeof(bind->reports[0]));
            bind->reports[bind->reportCount].ddf = &b->reports[j];
            bind->reportCount++;
            entry->reportCount++;
        }
    }
}

void BindRound_Init(BindRound *bind, const DdfDevice *ddf, uint64_t ieee, int isRxOn)
{
    BindRoundEntry *entry;
    const DdfBinding *b;
    uint32_t i;

    Dc_memset(bind, 0, sizeof(*bind));
    bind->state = BIND_ROUND_OFF;
    bind->ieee = ieee;
    bind->isRxOn = isRxOn;

    if (!ddf)
        return;

    if (ddf->hasMgmtBind && ddf->supportsMgmtBind)
        bind->mgmtBind = BIND_ROUND_MGMT_SUPPORTED;
    else if (ddf->hasMgmtBind)
        bind->mgmtBind = BIND_ROUND_MGMT_NOT_SUPPORTED;

    for (i = 0; i < ddf->bindingCount; i++)
    {
        b = &ddf->bindings[i];

        if (bindRoundEntryOf(bind, b) < bind->bindingCount)
            continue;

        if (bind->bindingCount >= BIND_ROUND_MAX)
        {
            bind->dropped++;
            continue;
        }

        entry = &bind->bindings[bind->bindingCount];
        Dc_memset(entry, 0, sizeof(*entry));
        entry->ddf = b;
        entry->isGroupcast = b->isGroupcast;
        entry->configGroup = b->configGroup;
        entry->dstEndpoint = BIND_ROUND_COORDINATOR_ENDPOINT;

        /* legacy reads a destination endpoint not stated as 0, and binds 0 to 0x01 */
        if (b->hasDstEp && b->dstEp != 0)
            entry->dstEndpoint = b->dstEp;

        bind->bindingCount++;
    }

    for (i = 0; i < bind->bindingCount; i++)
        bindRoundTakeReports(bind, &bind->bindings[i], ddf, i);
}

/* The state's request under a new step. */
static void bindRoundSend(BindRound *bind, BindRoundState state, uint32_t nowMs, BindRoundAction *action)
{
    bind->state = state;
    bind->step++;
    bind->isConfirmed = 0;
    bind->isWaitingToSend = 0;
    bind->deadlineMs = nowMs + BIND_ROUND_CONFIRM_WITHIN_MS;
    action->type = BIND_ROUND_ACT_SEND;
    action->step = bind->step;
    action->deadlineMs = bind->deadlineMs;
    action->binding = bind->bindingIter;
    action->startIndex = bind->startIndex;
    action->manufacturerCode = bind->manufacturerCode;

    switch (state)
    {
    case BIND_ROUND_READ_TABLE:
        action->request = BIND_ROUND_REQ_MGMT_BIND;
        break;

    case BIND_ROUND_CREATE:
        action->request = BIND_ROUND_REQ_BIND;
        break;

    case BIND_ROUND_READ_CONFIG:
        action->request = BIND_ROUND_REQ_READ_CONFIG;
        break;

    case BIND_ROUND_REMOVE:
        action->request = BIND_ROUND_REQ_UNBIND;
        action->stray = bind->strays[0];
        break;

    default:
        action->request = BIND_ROUND_REQ_CONFIGURE;
        break;
    }
}

/* Back to legacy's DEV_BindingHandler: a round starts again at afterMs from now. */
static void bindRoundReady(BindRound *bind, uint32_t nowMs, uint32_t afterMs, BindRoundAction *action)
{
    bind->state = BIND_ROUND_READY;
    bind->isConfirmed = 0;
    bind->isWaitingOnAwake = 0;
    bind->deadlineMs = nowMs + afterMs;
    action->type = BIND_ROUND_ACT_WAIT;
    action->step = bind->step;
    action->deadlineMs = bind->deadlineMs;
}

uint32_t BindRound_RetryMs(uint32_t failures)
{
    uint32_t ms = BIND_ROUND_TICK_MS;
    uint32_t i;

    for (i = 1; i < failures && ms < BIND_ROUND_CHECK_MS; i++)
        ms *= 2;

    if (ms > BIND_ROUND_CHECK_MS)
        ms = BIND_ROUND_CHECK_MS;

    return ms;
}

static void bindRoundFailed(BindRound *bind, uint32_t nowMs, BindRoundAction *action)
{
    action->notes.isRoundFailed = 1;

    if (bind->failures < 0xffffffffu)
        bind->failures++;

    bindRoundReady(bind, nowMs, BindRound_RetryMs(bind->failures), action);
}

static void bindRoundVerify(BindRound *bind, uint32_t nowMs, BindRoundAction *action);

static void bindRoundNextBinding(BindRound *bind, uint32_t nowMs, BindRoundAction *action)
{
    bind->bindingIter++;
    bindRoundVerify(bind, nowMs, action);
}

/* DEV_ReadReportConfigurationHandler's entry: the binding's next reports to read back, of
   one manufacturer code, at most ZCL_CODEC_REPORTING_MAX; in a later round only those not
   read back for an hour. */
static void bindRoundReadConfig(BindRound *bind, uint32_t nowMs, BindRoundAction *action)
{
    const BindRoundEntry *entry = &bind->bindings[bind->bindingIter];
    BindRoundReport *report;
    uint16_t mf;
    uint32_t i;

    bind->askedCount = 0;
    bind->manufacturerCode = 0;

    for (; bind->reportIter < entry->reportCount; bind->reportIter++)
    {
        report = &bind->reports[entry->firstReport + bind->reportIter];

        if (bind->round != 0 && report->isChecked &&
            bindRoundAge(report->checkedAtMs, nowMs) < BIND_ROUND_REPORT_FRESH_MS)
            continue;

        mf = bindRoundMf(report->ddf);

        if (bind->askedCount == 0)
            bind->manufacturerCode = mf;
        else if (mf != bind->manufacturerCode)
            break;

        report->isBusy = 1;
        report->isChecked = 0;
        bind->asked[bind->askedCount] = entry->firstReport + bind->reportIter;
        bind->askedCount++;

        /* legacy leaves the loop before it counts the sixth, which the next frame asks again */
        if (bind->askedCount == ZCL_CODEC_REPORTING_MAX)
            break;
    }

    if (bind->askedCount == 0)
    {
        bindRoundNextBinding(bind, nowMs, action);
        return;
    }

    bindRoundSend(bind, BIND_ROUND_READ_CONFIG, nowMs, action);
    action->recordCount = bind->askedCount;

    for (i = 0; i < bind->askedCount; i++)
        action->records[i].attributeId = bind->reports[bind->asked[i]].ddf->at;
}

/* DEV_ConfigureReportingHandler's entry: the reports from configIter to reportIter of the
   manufacturer code last read, as the DDF has them; none left fails the round, as in
   legacy, where nothing is sent then. */
static void bindRoundConfigure(BindRound *bind, uint32_t nowMs, BindRoundAction *action)
{
    const BindRoundEntry *entry = &bind->bindings[bind->bindingIter];
    const DdfReport *ddf;
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX];
    uint32_t count = 0;
    uint32_t i;

    for (i = bind->configIter; i < bind->reportIter && i < entry->reportCount; i++)
    {
        ddf = bind->reports[entry->firstReport + i].ddf;
        bind->configIter++;

        if (bindRoundMf(ddf) != bind->manufacturerCode)
            continue;

        Dc_memset(&records[count], 0, sizeof(records[0]));
        records[count].attributeId = ddf->at;
        records[count].type = ddf->dt;
        records[count].minInterval = ddf->min;
        records[count].maxInterval = ddf->max;
        records[count].change = ddf->change;
        count++;

        if (count == ZCL_CODEC_REPORTING_MAX)
            break;
    }

    if (count == 0)
    {
        bindRoundFailed(bind, nowMs, action);
        return;
    }

    bind->sentCount = count;
    bindRoundSend(bind, BIND_ROUND_CONFIGURE, nowMs, action);
    action->recordCount = count;
    Dc_memcpy(action->records, records, count * sizeof(records[0]));
}

/* The round's end: the next is an hour away. */
static void bindRoundDone(BindRound *bind, uint32_t nowMs, BindRoundAction *action)
{
    action->notes.isRoundDone = 1;
    bind->removals = 0;
    bind->failures = 0;
    bindRoundReady(bind, nowMs, BIND_ROUND_CHECK_MS, action);
}

/* DEV_BindingTableVerifyHandler: the binding at bindingIter made when it is not in the
   table or was made too long ago, its reports read back when it is; after the last, a
   stray of a table read whole is removed, and else the round is done. */
static void bindRoundVerify(BindRound *bind, uint32_t nowMs, BindRoundAction *action)
{
    const BindRoundEntry *entry;

    bind->configIter = 0;
    bind->reportIter = 0;

    if (bind->bindingIter >= bind->bindingCount)
    {
        bind->round++;

        if (bind->isTableWhole && bind->strayCount > 0 && bind->removals < BIND_ROUND_REMOVALS_MAX)
            bindRoundSend(bind, BIND_ROUND_REMOVE, nowMs, action);
        else
            bindRoundDone(bind, nowMs, action);

        return;
    }

    entry = &bind->bindings[bind->bindingIter];

    /* legacy's groupcast binding whose config/group names no group is passed over */
    if (entry->isGroupcast && entry->group == 0)
    {
        bindRoundNextBinding(bind, nowMs, action);
        return;
    }

    if (!entry->isBound || bindRoundAge(entry->boundAtMs, nowMs) > BIND_ROUND_FRESH_MS)
    {
        bindRoundSend(bind, BIND_ROUND_CREATE, nowMs, action);
        return;
    }

    if (entry->isGroupcast)
    {
        bindRoundNextBinding(bind, nowMs, action);
        return;
    }

    bindRoundReadConfig(bind, nowMs, action);
}

/* DEV_BindingHandler on a tick: the table read first, unless the device has no Mgmt_Bind_req. */
static void bindRoundStartRound(BindRound *bind, uint32_t nowMs, BindRoundAction *action)
{
    uint32_t i;

    bind->isWaitingOnAwake = 0;
    bind->isAwake = 0;
    bind->roundStartMs = nowMs;
    bind->bindingIter = 0;
    bind->reportIter = 0;
    bind->configIter = 0;
    bind->isTableWhole = 0;
    bind->strayCount = 0;

    if (bind->mgmtBind == BIND_ROUND_MGMT_NOT_SUPPORTED)
    {
        bindRoundVerify(bind, nowMs, action);
        return;
    }

    /* the table is read afresh: what it lacks is not bound, whatever a Bind_rsp said */
    for (i = 0; i < bind->bindingCount; i++)
        bind->bindings[i].isBound = 0;

    bind->startIndex = 0;
    bindRoundSend(bind, BIND_ROUND_READ_TABLE, nowMs, action);
}

/* A binding to the coordinator that the DDF does not name, kept for the end of the round. */
static void bindRoundStray(BindRound *bind, const ZdpCodecBindRecord *record)
{
    BindRoundStray *stray;

    if (bind->strayCount >= BIND_ROUND_STRAY_MAX)
    {
        bind->straysDropped++;
        return;
    }

    stray = &bind->strays[bind->strayCount];
    Dc_memset(stray, 0, sizeof(*stray));
    stray->clusterId = record->clusterId;
    stray->srcEndpoint = record->srcEndpoint;
    stray->dstMode = record->dstMode;
    stray->dstEndpoint = record->dstEndpoint;
    stray->group = record->dstGroup;
    stray->dstIeee = record->dstIeee;
    bind->strayCount++;
}

/* A unicast record to the coordinator: 1 when it is a binding of ours, which is bound now. */
static int bindRoundTakeUnicast(BindRound *bind, const ZdpCodecBindRecord *record, uint32_t nowMs)
{
    BindRoundEntry *entry;
    int isOurs = 0;
    uint32_t j;

    for (j = 0; j < bind->bindingCount; j++)
    {
        entry = &bind->bindings[j];

        if (!entry->isGroupcast && entry->ddf->cluster == record->clusterId &&
            entry->ddf->srcEp == record->srcEndpoint && entry->dstEndpoint == record->dstEndpoint)
        {
            entry->isBound = 1;
            entry->boundAtMs = nowMs;
            isOurs = 1;
        }
    }

    return isOurs;
}

/* A group record: bound when a groupcast binding of its cluster and endpoint names its
   group; a stray when one names another, or none (legacy's DEV_BindingRemoveHandler);
   else none of the DDF's business. */
static void bindRoundTakeGroup(BindRound *bind, const ZdpCodecBindRecord *record, uint32_t nowMs)
{
    BindRoundEntry *entry;
    int hasBinding = 0;
    int isOurs = 0;
    uint32_t j;

    for (j = 0; j < bind->bindingCount; j++)
    {
        entry = &bind->bindings[j];

        if (!entry->isGroupcast || entry->ddf->cluster != record->clusterId || entry->ddf->srcEp != record->srcEndpoint)
            continue;

        hasBinding = 1;

        if (entry->group != 0 && entry->group == record->dstGroup)
        {
            entry->isBound = 1;
            entry->boundAtMs = nowMs;
            isOurs = 1;
        }
    }

    if (hasBinding && !isOurs)
        bindRoundStray(bind, record);
}

/* A page of the table: each record of a binding of ours marks it bound now; one to the
   coordinator that is none of ours is a stray. */
static void bindRoundTable(BindRound *bind, const BindRoundEvent *event, BindRoundAction *action)
{
    const ZdpCodecBindTable *table = event->table;
    const ZdpCodecBindRecord *record;
    uint32_t i;

    if (table->status != ZDP_STATUS_SUCCESS)
    {
        if (table->status == ZDP_STATUS_NOT_SUPPORTED || table->status == ZDP_STATUS_NOT_PERMITTED)
            bind->mgmtBind = BIND_ROUND_MGMT_NOT_SUPPORTED;

        bindRoundFailed(bind, event->nowMs, action);
        return;
    }

    bind->mgmtBind = BIND_ROUND_MGMT_SUPPORTED;

    for (i = 0; i < table->recordCount; i++)
    {
        record = &table->records[i];

        if (record->srcIeee != bind->ieee)
            continue;

        if (record->dstMode == ZDP_ADDR_MODE_GROUP)
            bindRoundTakeGroup(bind, record, event->nowMs);
        else if (record->dstMode == ZDP_ADDR_MODE_IEEE && record->dstIeee == bind->coordinator &&
                 !bindRoundTakeUnicast(bind, record, event->nowMs))
            bindRoundStray(bind, record);
        else if (record->dstMode == ZDP_ADDR_MODE_IEEE && record->dstIeee != bind->coordinator &&
                 (event->unknownMask & (1u << i)) != 0)
            bindRoundStray(bind, record);
    }

    /* the next page; one of no records ends the reading, where legacy would ask the same again */
    if (table->count != 0 && (uint32_t)table->entries > (uint32_t)table->startIndex + table->count)
    {
        bind->startIndex = (uint8_t)(table->startIndex + table->count);
        bindRoundSend(bind, BIND_ROUND_READ_TABLE, event->nowMs, action);
        return;
    }

    bind->isTableWhole = 1;
    bind->bindingIter = 0;
    bindRoundVerify(bind, event->nowMs, action);
}

/* legacy's reportingConfigurationValid: every record asked came back SUCCESS, with the
   DDF's manufacturer code, intervals and reportable change. */
static int bindRoundConfigIsValid(const BindRound *bind, const BindRoundEvent *event)
{
    const BindRoundEntry *entry = &bind->bindings[bind->bindingIter];
    const ZclCodecReporting *record;
    const DdfReport *ddf;
    uint32_t ok = 0;
    uint32_t i;
    uint32_t j;
    uint32_t k;
    int isAsked;

    for (i = 0; i < event->recordCount; i++)
    {
        record = &event->records[i];

        for (j = 0; j < entry->reportCount; j++)
        {
            ddf = bind->reports[entry->firstReport + j].ddf;
            isAsked = 0;

            for (k = 0; k < bind->askedCount; k++)
            {
                if (bind->reports[bind->asked[k]].ddf->at == ddf->at)
                    isAsked = 1;
            }

            if (!isAsked || record->status != ZCL_STATUS_SUCCESS || bindRoundMf(ddf) != event->manufacturerCode ||
                ddf->at != record->attributeId || ddf->min != record->minInterval ||
                ddf->max != record->maxInterval || (uint64_t)ddf->change != record->change)
                continue;

            ok++;
        }
    }

    return ok == bind->askedCount;
}

static void bindRoundConfig(BindRound *bind, const BindRoundEvent *event, BindRoundAction *action)
{
    const BindRoundEntry *entry = &bind->bindings[bind->bindingIter];
    uint32_t i;

    if (!bindRoundConfigIsValid(bind, event))
    {
        bindRoundConfigure(bind, event->nowMs, action);
        return;
    }

    /* every report marked busy is checked now, as legacy marks them, of any binding */
    for (i = 0; i < bind->reportCount; i++)
    {
        if (!bind->reports[i].isBusy)
            continue;

        bind->reports[i].isBusy = 0;
        bind->reports[i].isChecked = 1;
        bind->reports[i].checkedAtMs = event->nowMs;
        action->notes.verified++;
    }

    if (bind->reportIter < entry->reportCount)
        bindRoundReadConfig(bind, event->nowMs, action);
    else
        bindRoundNextBinding(bind, event->nowMs, action);
}

static void bindRoundConfigured(BindRound *bind, const BindRoundEvent *event, BindRoundAction *action)
{
    const BindRoundEntry *entry = &bind->bindings[bind->bindingIter];

    if (event->status != ZCL_STATUS_SUCCESS)
    {
        bindRoundFailed(bind, event->nowMs, action);
        return;
    }

    action->notes.configured = bind->sentCount;
    action->notes.binding = bind->bindingIter;

    if (bind->configIter < bind->reportIter)
        bindRoundConfigure(bind, event->nowMs, action);
    else if (bind->reportIter < entry->reportCount)
        bindRoundReadConfig(bind, event->nowMs, action);
    else
        bindRoundNextBinding(bind, event->nowMs, action);
}

void BindRound_SetGroups(BindRound *bind, const uint16_t *groups, uint32_t count)
{
    BindRoundEntry *entry;
    uint32_t i;

    for (i = 0; i < bind->bindingCount; i++)
    {
        entry = &bind->bindings[i];

        if (!entry->isGroupcast)
            continue;

        entry->group = 0;

        if (entry->configGroup < count)
            entry->group = groups[entry->configGroup];
    }
}

void BindRound_Start(BindRound *bind, uint64_t coordinator, uint32_t nowMs, int isHeard)
{
    if (bind->bindingCount == 0 || coordinator == 0)
    {
        bind->state = BIND_ROUND_OFF;
        return;
    }

    bind->coordinator = coordinator;
    bind->round = 0;
    bind->failures = 0;
    bind->state = BIND_ROUND_READY;
    bind->isConfirmed = 0;
    bind->isWaitingOnAwake = 0;
    bind->isWaitingToSend = 0;
    bind->isAwake = isHeard;
    bind->deadlineMs = nowMs;
}

static void bindRoundReadyEvent(BindRound *bind, const BindRoundEvent *event, BindRoundAction *action)
{
    switch (event->type)
    {
    case BIND_ROUND_EV_DEADLINE:
        if (!bindRoundIsDue(bind->deadlineMs, event->nowMs) || bind->isWaitingOnAwake)
            break;

        if (!bind->isRxOn && !bind->isAwake)
            bind->isWaitingOnAwake = 1;
        else if (event->isAtCapacity)
            bindRoundReady(bind, event->nowMs, BIND_ROUND_BUSY_RETRY_MS, action);
        else
            bindRoundStartRound(bind, event->nowMs, action);

        break;

    case BIND_ROUND_EV_AWAKE:
        if (!bind->isWaitingOnAwake)
            break;

        /* a sleeper heard while too many rounds run starts at the next deadline, still counted awake */
        bind->isAwake = 1;

        if (event->isAtCapacity)
            bindRoundReady(bind, event->nowMs, BIND_ROUND_BUSY_RETRY_MS, action);
        else
            bindRoundStartRound(bind, event->nowMs, action);

        break;

    default:
        bind->stale++;
        break;
    }
}

void BindRound_Handle(BindRound *bind, const BindRoundEvent *event, BindRoundAction *action)
{
    Dc_memset(action, 0, sizeof(*action));
    action->type = BIND_ROUND_ACT_NONE;

    if (bind->state == BIND_ROUND_OFF)
        return;

    if (bind->state == BIND_ROUND_READY)
    {
        bindRoundReadyEvent(bind, event, action);
        return;
    }

    /* a sleeper heard while a round runs needs nothing */
    if (event->type == BIND_ROUND_EV_AWAKE)
        return;

    if (event->step != bind->step)
    {
        bind->stale++;
        return;
    }

    switch (event->type)
    {
    case BIND_ROUND_EV_CONFIRMED:
        bind->isConfirmed = 1;
        bind->deadlineMs = event->nowMs + bindRoundAnswerWithin(bind);
        action->type = BIND_ROUND_ACT_WAIT;
        action->step = bind->step;
        action->deadlineMs = bind->deadlineMs;
        break;

    case BIND_ROUND_EV_BUSY:
        bindRoundReady(bind, event->nowMs, BIND_ROUND_BUSY_RETRY_MS, action);
        bind->isAwake = 1;
        break;

    case BIND_ROUND_EV_NOT_SENT:
    case BIND_ROUND_EV_DEADLINE:
        bindRoundFailed(bind, event->nowMs, action);
        break;

    case BIND_ROUND_EV_TABLE:
        if (bind->state != BIND_ROUND_READ_TABLE || !event->table)
        {
            bind->stale++;
            break;
        }

        bindRoundTable(bind, event, action);
        break;

    case BIND_ROUND_EV_BOUND:
        if (bind->state != BIND_ROUND_CREATE)
        {
            bind->stale++;
            break;
        }

        if (event->status != ZDP_STATUS_SUCCESS)
        {
            bindRoundFailed(bind, event->nowMs, action);
            break;
        }

        /* legacy's core adds the binding to its table: it counts as bound from now */
        bind->bindings[bind->bindingIter].isBound = 1;
        bind->bindings[bind->bindingIter].boundAtMs = event->nowMs;
        action->notes.isBound = 1;
        action->notes.binding = bind->bindingIter;
        bindRoundVerify(bind, event->nowMs, action);
        break;

    case BIND_ROUND_EV_CONFIG:
        if (bind->state != BIND_ROUND_READ_CONFIG || (event->recordCount != 0 && !event->records))
        {
            bind->stale++;
            break;
        }

        bindRoundConfig(bind, event, action);
        break;

    case BIND_ROUND_EV_CONFIGURED:
        if (bind->state != BIND_ROUND_CONFIGURE)
        {
            bind->stale++;
            break;
        }

        bindRoundConfigured(bind, event, action);
        break;

    case BIND_ROUND_EV_UNBOUND:
        if (bind->state != BIND_ROUND_REMOVE)
        {
            bind->stale++;
            break;
        }

        action->notes.unbound = bind->strays[0];

        /* legacy starts a round again at once, and reads the table anew; a refusal waits for
           the next round rather than asking again each tick */
        if (event->status == ZDP_STATUS_SUCCESS)
        {
            action->notes.isUnbound = 1;
            bind->removals++;
            bindRoundStartRound(bind, event->nowMs, action);
        }
        else
        {
            action->notes.isUnbindRefused = 1;
            bindRoundDone(bind, event->nowMs, action);
        }

        break;

    default:
        bind->stale++;
        break;
    }
}

int BindRound_Deadline(const BindRound *bind, uint32_t *atMs)
{
    if (bind->state == BIND_ROUND_OFF || (bind->state == BIND_ROUND_READY && bind->isWaitingOnAwake))
        return 0;

    *atMs = bind->deadlineMs;
    return 1;
}

uint32_t BindRound_CheckedInRound(const BindRound *bind)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < bind->reportCount; i++)
    {
        if (bind->reports[i].isChecked && bindRoundIsDue(bind->roundStartMs, bind->reports[i].checkedAtMs))
            count++;
    }

    return count;
}

int BindRound_IsRunning(const BindRound *bind)
{
    return bind->state != BIND_ROUND_OFF && bind->state != BIND_ROUND_READY;
}
