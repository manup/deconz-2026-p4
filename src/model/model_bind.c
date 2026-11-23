/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_bind.h"
#include "dc_mem.h"

/* Time passed since sinceMs at nowMs, across the wrap of a 32-bit millisecond clock. */
static uint32_t modelBindAge(uint32_t sinceMs, uint32_t nowMs)
{
    return nowMs - sinceMs;
}

static int modelBindIsDue(uint32_t deadlineMs, uint32_t nowMs)
{
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

/* a report's manufacturer code, 0 when the DDF states none, as legacy reads it */
static uint16_t modelBindMf(const DdfReport *report)
{
    if (report->hasMf)
        return report->mf;

    return 0;
}

static uint32_t modelBindAnswerWithin(const ModelBind *bind)
{
    if (bind->isRxOn)
        return MODEL_BIND_ANSWER_RX_ON_MS;

    return MODEL_BIND_ANSWER_RX_OFF_MS;
}

/* The entry a DDF binding merges into, legacy's isSame: the same cluster and source
   endpoint, and both unicast (every unicast destination being the coordinator) or both
   groupcast of the same config.group index; bindingCount when none. */
static uint32_t modelBindEntryOf(const ModelBind *bind, const DdfBinding *ddf)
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

static int modelBindHasReport(const ModelBind *bind, const ModelBindEntry *entry, uint16_t attributeId)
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
static void modelBindTakeReports(ModelBind *bind, ModelBindEntry *entry, const DdfDevice *ddf, uint32_t index)
{
    const DdfBinding *b;
    uint32_t i;
    uint32_t j;

    entry->firstReport = bind->reportCount;

    for (i = 0; i < ddf->bindingCount; i++)
    {
        b = &ddf->bindings[i];

        /* legacy merges a groupcast binding's reports too, and never reads them */
        if (b->isGroupcast || modelBindEntryOf(bind, b) != index)
            continue;

        for (j = 0; j < b->reportCount; j++)
        {
            if (modelBindHasReport(bind, entry, b->reports[j].at))
                continue;

            if (bind->reportCount >= MODEL_BIND_REPORT_MAX)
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

void ModelBind_Init(ModelBind *bind, const DdfDevice *ddf, uint64_t ieee, int isRxOn)
{
    ModelBindEntry *entry;
    const DdfBinding *b;
    uint32_t i;

    Dc_memset(bind, 0, sizeof(*bind));
    bind->state = MODEL_BIND_OFF;
    bind->ieee = ieee;
    bind->isRxOn = isRxOn;

    if (!ddf)
        return;

    if (ddf->hasMgmtBind && ddf->supportsMgmtBind)
        bind->mgmtBind = MODEL_BIND_MGMT_SUPPORTED;
    else if (ddf->hasMgmtBind)
        bind->mgmtBind = MODEL_BIND_MGMT_NOT_SUPPORTED;

    for (i = 0; i < ddf->bindingCount; i++)
    {
        b = &ddf->bindings[i];

        if (modelBindEntryOf(bind, b) < bind->bindingCount)
            continue;

        if (bind->bindingCount >= MODEL_BIND_MAX)
        {
            bind->dropped++;
            continue;
        }

        entry = &bind->bindings[bind->bindingCount];
        Dc_memset(entry, 0, sizeof(*entry));
        entry->ddf = b;
        entry->isGroupcast = b->isGroupcast;
        entry->configGroup = b->configGroup;
        entry->dstEndpoint = MODEL_BIND_COORDINATOR_ENDPOINT;

        /* legacy reads a destination endpoint not stated as 0, and binds 0 to 0x01 */
        if (b->hasDstEp && b->dstEp != 0)
            entry->dstEndpoint = b->dstEp;

        bind->bindingCount++;
    }

    for (i = 0; i < bind->bindingCount; i++)
        modelBindTakeReports(bind, &bind->bindings[i], ddf, i);
}

/* The state's request under a new step. */
static void modelBindSend(ModelBind *bind, ModelBindState state, uint32_t nowMs, ModelBindAction *action)
{
    bind->state = state;
    bind->step++;
    bind->isConfirmed = 0;
    bind->isWaitingToSend = 0;
    bind->deadlineMs = nowMs + MODEL_BIND_CONFIRM_WITHIN_MS;
    action->type = MODEL_BIND_ACT_SEND;
    action->step = bind->step;
    action->deadlineMs = bind->deadlineMs;
    action->binding = bind->bindingIter;
    action->startIndex = bind->startIndex;
    action->manufacturerCode = bind->manufacturerCode;

    switch (state)
    {
    case MODEL_BIND_READ_TABLE:
        action->request = MODEL_BIND_REQ_MGMT_BIND;
        break;

    case MODEL_BIND_CREATE:
        action->request = MODEL_BIND_REQ_BIND;
        break;

    case MODEL_BIND_READ_CONFIG:
        action->request = MODEL_BIND_REQ_READ_CONFIG;
        break;

    case MODEL_BIND_REMOVE:
        action->request = MODEL_BIND_REQ_UNBIND;
        action->stray = bind->strays[0];
        break;

    default:
        action->request = MODEL_BIND_REQ_CONFIGURE;
        break;
    }
}

/* Back to legacy's DEV_BindingHandler: a round starts again at afterMs from now. */
static void modelBindReady(ModelBind *bind, uint32_t nowMs, uint32_t afterMs, ModelBindAction *action)
{
    bind->state = MODEL_BIND_READY;
    bind->isConfirmed = 0;
    bind->isWaitingOnAwake = 0;
    bind->deadlineMs = nowMs + afterMs;
    action->type = MODEL_BIND_ACT_WAIT;
    action->step = bind->step;
    action->deadlineMs = bind->deadlineMs;
}

uint32_t ModelBind_RetryMs(uint32_t failures)
{
    uint32_t ms = MODEL_BIND_TICK_MS;
    uint32_t i;

    for (i = 1; i < failures && ms < MODEL_BIND_CHECK_MS; i++)
        ms *= 2;

    if (ms > MODEL_BIND_CHECK_MS)
        ms = MODEL_BIND_CHECK_MS;

    return ms;
}

static void modelBindFailed(ModelBind *bind, uint32_t nowMs, ModelBindAction *action)
{
    action->notes.isRoundFailed = 1;

    if (bind->failures < 0xffffffffu)
        bind->failures++;

    modelBindReady(bind, nowMs, ModelBind_RetryMs(bind->failures), action);
}

static void modelBindVerify(ModelBind *bind, uint32_t nowMs, ModelBindAction *action);

static void modelBindNextBinding(ModelBind *bind, uint32_t nowMs, ModelBindAction *action)
{
    bind->bindingIter++;
    modelBindVerify(bind, nowMs, action);
}

/* DEV_ReadReportConfigurationHandler's entry: the binding's next reports to read back, of
   one manufacturer code, at most ZCL_CODEC_REPORTING_MAX; in a later round only those not
   read back for an hour. */
static void modelBindReadConfig(ModelBind *bind, uint32_t nowMs, ModelBindAction *action)
{
    const ModelBindEntry *entry = &bind->bindings[bind->bindingIter];
    ModelBindReport *report;
    uint16_t mf;
    uint32_t i;

    bind->askedCount = 0;
    bind->manufacturerCode = 0;

    for (; bind->reportIter < entry->reportCount; bind->reportIter++)
    {
        report = &bind->reports[entry->firstReport + bind->reportIter];

        if (bind->round != 0 && report->isChecked &&
            modelBindAge(report->checkedAtMs, nowMs) < MODEL_BIND_REPORT_FRESH_MS)
            continue;

        mf = modelBindMf(report->ddf);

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
        modelBindNextBinding(bind, nowMs, action);
        return;
    }

    modelBindSend(bind, MODEL_BIND_READ_CONFIG, nowMs, action);
    action->recordCount = bind->askedCount;

    for (i = 0; i < bind->askedCount; i++)
        action->records[i].attributeId = bind->reports[bind->asked[i]].ddf->at;
}

/* DEV_ConfigureReportingHandler's entry: the reports from configIter to reportIter of the
   manufacturer code last read, as the DDF has them; none left fails the round, as in
   legacy, where nothing is sent then. */
static void modelBindConfigure(ModelBind *bind, uint32_t nowMs, ModelBindAction *action)
{
    const ModelBindEntry *entry = &bind->bindings[bind->bindingIter];
    const DdfReport *ddf;
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX];
    uint32_t count = 0;
    uint32_t i;

    for (i = bind->configIter; i < bind->reportIter && i < entry->reportCount; i++)
    {
        ddf = bind->reports[entry->firstReport + i].ddf;
        bind->configIter++;

        if (modelBindMf(ddf) != bind->manufacturerCode)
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
        modelBindFailed(bind, nowMs, action);
        return;
    }

    bind->sentCount = count;
    modelBindSend(bind, MODEL_BIND_CONFIGURE, nowMs, action);
    action->recordCount = count;
    Dc_memcpy(action->records, records, count * sizeof(records[0]));
}

/* The round's end: the next is an hour away. */
static void modelBindDone(ModelBind *bind, uint32_t nowMs, ModelBindAction *action)
{
    action->notes.isRoundDone = 1;
    bind->removals = 0;
    bind->failures = 0;
    modelBindReady(bind, nowMs, MODEL_BIND_CHECK_MS, action);
}

/* DEV_BindingTableVerifyHandler: the binding at bindingIter made when it is not in the
   table or was made too long ago, its reports read back when it is; after the last, a
   stray of a table read whole is removed, and else the round is done. */
static void modelBindVerify(ModelBind *bind, uint32_t nowMs, ModelBindAction *action)
{
    const ModelBindEntry *entry;

    bind->configIter = 0;
    bind->reportIter = 0;

    if (bind->bindingIter >= bind->bindingCount)
    {
        bind->round++;

        if (bind->isTableWhole && bind->strayCount > 0 && bind->removals < MODEL_BIND_REMOVALS_MAX)
            modelBindSend(bind, MODEL_BIND_REMOVE, nowMs, action);
        else
            modelBindDone(bind, nowMs, action);

        return;
    }

    entry = &bind->bindings[bind->bindingIter];

    /* legacy's groupcast binding whose config/group names no group is passed over */
    if (entry->isGroupcast && entry->group == 0)
    {
        modelBindNextBinding(bind, nowMs, action);
        return;
    }

    if (!entry->isBound || modelBindAge(entry->boundAtMs, nowMs) > MODEL_BIND_FRESH_MS)
    {
        modelBindSend(bind, MODEL_BIND_CREATE, nowMs, action);
        return;
    }

    if (entry->isGroupcast)
    {
        modelBindNextBinding(bind, nowMs, action);
        return;
    }

    modelBindReadConfig(bind, nowMs, action);
}

/* DEV_BindingHandler on a tick: the table read first, unless the device has no Mgmt_Bind_req. */
static void modelBindStartRound(ModelBind *bind, uint32_t nowMs, ModelBindAction *action)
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

    if (bind->mgmtBind == MODEL_BIND_MGMT_NOT_SUPPORTED)
    {
        modelBindVerify(bind, nowMs, action);
        return;
    }

    /* the table is read afresh: what it lacks is not bound, whatever a Bind_rsp said */
    for (i = 0; i < bind->bindingCount; i++)
        bind->bindings[i].isBound = 0;

    bind->startIndex = 0;
    modelBindSend(bind, MODEL_BIND_READ_TABLE, nowMs, action);
}

/* A binding to the coordinator that the DDF does not name, kept for the end of the round. */
static void modelBindStray(ModelBind *bind, const ZdpCodecBindRecord *record)
{
    ModelBindStray *stray;

    if (bind->strayCount >= MODEL_BIND_STRAY_MAX)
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
static int modelBindTakeUnicast(ModelBind *bind, const ZdpCodecBindRecord *record, uint32_t nowMs)
{
    ModelBindEntry *entry;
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
static void modelBindTakeGroup(ModelBind *bind, const ZdpCodecBindRecord *record, uint32_t nowMs)
{
    ModelBindEntry *entry;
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
        modelBindStray(bind, record);
}

/* A page of the table: each record of a binding of ours marks it bound now; one to the
   coordinator that is none of ours is a stray. */
static void modelBindTable(ModelBind *bind, const ModelBindEvent *event, ModelBindAction *action)
{
    const ZdpCodecBindTable *table = event->table;
    const ZdpCodecBindRecord *record;
    uint32_t i;

    if (table->status != ZDP_CODEC_SUCCESS)
    {
        if (table->status == ZDP_CODEC_NOT_SUPPORTED || table->status == ZDP_CODEC_NOT_PERMITTED)
            bind->mgmtBind = MODEL_BIND_MGMT_NOT_SUPPORTED;

        modelBindFailed(bind, event->nowMs, action);
        return;
    }

    bind->mgmtBind = MODEL_BIND_MGMT_SUPPORTED;

    for (i = 0; i < table->recordCount; i++)
    {
        record = &table->records[i];

        if (record->srcIeee != bind->ieee)
            continue;

        if (record->dstMode == ZDP_CODEC_BIND_GROUP)
            modelBindTakeGroup(bind, record, event->nowMs);
        else if (record->dstMode == ZDP_CODEC_BIND_IEEE && record->dstIeee == bind->coordinator &&
                 !modelBindTakeUnicast(bind, record, event->nowMs))
            modelBindStray(bind, record);
        else if (record->dstMode == ZDP_CODEC_BIND_IEEE && record->dstIeee != bind->coordinator &&
                 (event->unknownMask & (1u << i)) != 0)
            modelBindStray(bind, record);
    }

    /* the next page; one of no records ends the reading, where legacy would ask the same again */
    if (table->count != 0 && (uint32_t)table->entries > (uint32_t)table->startIndex + table->count)
    {
        bind->startIndex = (uint8_t)(table->startIndex + table->count);
        modelBindSend(bind, MODEL_BIND_READ_TABLE, event->nowMs, action);
        return;
    }

    bind->isTableWhole = 1;
    bind->bindingIter = 0;
    modelBindVerify(bind, event->nowMs, action);
}

/* legacy's reportingConfigurationValid: every record asked came back SUCCESS, with the
   DDF's manufacturer code, intervals and reportable change. */
static int modelBindConfigIsValid(const ModelBind *bind, const ModelBindEvent *event)
{
    const ModelBindEntry *entry = &bind->bindings[bind->bindingIter];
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

            if (!isAsked || record->status != ZCL_CODEC_SUCCESS || modelBindMf(ddf) != event->manufacturerCode ||
                ddf->at != record->attributeId || ddf->min != record->minInterval ||
                ddf->max != record->maxInterval || (uint64_t)ddf->change != record->change)
                continue;

            ok++;
        }
    }

    return ok == bind->askedCount;
}

static void modelBindConfig(ModelBind *bind, const ModelBindEvent *event, ModelBindAction *action)
{
    const ModelBindEntry *entry = &bind->bindings[bind->bindingIter];
    uint32_t i;

    if (!modelBindConfigIsValid(bind, event))
    {
        modelBindConfigure(bind, event->nowMs, action);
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
        modelBindReadConfig(bind, event->nowMs, action);
    else
        modelBindNextBinding(bind, event->nowMs, action);
}

static void modelBindConfigured(ModelBind *bind, const ModelBindEvent *event, ModelBindAction *action)
{
    const ModelBindEntry *entry = &bind->bindings[bind->bindingIter];

    if (event->status != ZCL_CODEC_SUCCESS)
    {
        modelBindFailed(bind, event->nowMs, action);
        return;
    }

    action->notes.configured = bind->sentCount;
    action->notes.binding = bind->bindingIter;

    if (bind->configIter < bind->reportIter)
        modelBindConfigure(bind, event->nowMs, action);
    else if (bind->reportIter < entry->reportCount)
        modelBindReadConfig(bind, event->nowMs, action);
    else
        modelBindNextBinding(bind, event->nowMs, action);
}

void ModelBind_SetGroups(ModelBind *bind, const uint16_t *groups, uint32_t count)
{
    ModelBindEntry *entry;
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

void ModelBind_Start(ModelBind *bind, uint64_t coordinator, uint32_t nowMs, int isHeard)
{
    if (bind->bindingCount == 0 || coordinator == 0)
    {
        bind->state = MODEL_BIND_OFF;
        return;
    }

    bind->coordinator = coordinator;
    bind->round = 0;
    bind->failures = 0;
    bind->state = MODEL_BIND_READY;
    bind->isConfirmed = 0;
    bind->isWaitingOnAwake = 0;
    bind->isWaitingToSend = 0;
    bind->isAwake = isHeard;
    bind->deadlineMs = nowMs;
}

static void modelBindReadyEvent(ModelBind *bind, const ModelBindEvent *event, ModelBindAction *action)
{
    switch (event->type)
    {
    case MODEL_BIND_EV_DEADLINE:
        if (!modelBindIsDue(bind->deadlineMs, event->nowMs) || bind->isWaitingOnAwake)
            break;

        if (!bind->isRxOn && !bind->isAwake)
            bind->isWaitingOnAwake = 1;
        else if (event->isAtCapacity)
            modelBindReady(bind, event->nowMs, MODEL_BIND_BUSY_RETRY_MS, action);
        else
            modelBindStartRound(bind, event->nowMs, action);

        break;

    case MODEL_BIND_EV_AWAKE:
        if (!bind->isWaitingOnAwake)
            break;

        /* a sleeper heard while too many rounds run starts at the next deadline, still counted awake */
        bind->isAwake = 1;

        if (event->isAtCapacity)
            modelBindReady(bind, event->nowMs, MODEL_BIND_BUSY_RETRY_MS, action);
        else
            modelBindStartRound(bind, event->nowMs, action);

        break;

    default:
        bind->stale++;
        break;
    }
}

void ModelBind_Handle(ModelBind *bind, const ModelBindEvent *event, ModelBindAction *action)
{
    Dc_memset(action, 0, sizeof(*action));
    action->type = MODEL_BIND_ACT_NONE;

    if (bind->state == MODEL_BIND_OFF)
        return;

    if (bind->state == MODEL_BIND_READY)
    {
        modelBindReadyEvent(bind, event, action);
        return;
    }

    /* a sleeper heard while a round runs needs nothing */
    if (event->type == MODEL_BIND_EV_AWAKE)
        return;

    if (event->step != bind->step)
    {
        bind->stale++;
        return;
    }

    switch (event->type)
    {
    case MODEL_BIND_EV_CONFIRMED:
        bind->isConfirmed = 1;
        bind->deadlineMs = event->nowMs + modelBindAnswerWithin(bind);
        action->type = MODEL_BIND_ACT_WAIT;
        action->step = bind->step;
        action->deadlineMs = bind->deadlineMs;
        break;

    case MODEL_BIND_EV_BUSY:
        modelBindReady(bind, event->nowMs, MODEL_BIND_BUSY_RETRY_MS, action);
        bind->isAwake = 1;
        break;

    case MODEL_BIND_EV_NOT_SENT:
    case MODEL_BIND_EV_DEADLINE:
        modelBindFailed(bind, event->nowMs, action);
        break;

    case MODEL_BIND_EV_TABLE:
        if (bind->state != MODEL_BIND_READ_TABLE || !event->table)
        {
            bind->stale++;
            break;
        }

        modelBindTable(bind, event, action);
        break;

    case MODEL_BIND_EV_BOUND:
        if (bind->state != MODEL_BIND_CREATE)
        {
            bind->stale++;
            break;
        }

        if (event->status != ZDP_CODEC_SUCCESS)
        {
            modelBindFailed(bind, event->nowMs, action);
            break;
        }

        /* legacy's core adds the binding to its table: it counts as bound from now */
        bind->bindings[bind->bindingIter].isBound = 1;
        bind->bindings[bind->bindingIter].boundAtMs = event->nowMs;
        action->notes.isBound = 1;
        action->notes.binding = bind->bindingIter;
        modelBindVerify(bind, event->nowMs, action);
        break;

    case MODEL_BIND_EV_CONFIG:
        if (bind->state != MODEL_BIND_READ_CONFIG || (event->recordCount != 0 && !event->records))
        {
            bind->stale++;
            break;
        }

        modelBindConfig(bind, event, action);
        break;

    case MODEL_BIND_EV_CONFIGURED:
        if (bind->state != MODEL_BIND_CONFIGURE)
        {
            bind->stale++;
            break;
        }

        modelBindConfigured(bind, event, action);
        break;

    case MODEL_BIND_EV_UNBOUND:
        if (bind->state != MODEL_BIND_REMOVE)
        {
            bind->stale++;
            break;
        }

        action->notes.unbound = bind->strays[0];

        /* legacy starts a round again at once, and reads the table anew; a refusal waits for
           the next round rather than asking again each tick */
        if (event->status == ZDP_CODEC_SUCCESS)
        {
            action->notes.isUnbound = 1;
            bind->removals++;
            modelBindStartRound(bind, event->nowMs, action);
        }
        else
        {
            action->notes.isUnbindRefused = 1;
            modelBindDone(bind, event->nowMs, action);
        }

        break;

    default:
        bind->stale++;
        break;
    }
}

int ModelBind_Deadline(const ModelBind *bind, uint32_t *atMs)
{
    if (bind->state == MODEL_BIND_OFF || (bind->state == MODEL_BIND_READY && bind->isWaitingOnAwake))
        return 0;

    *atMs = bind->deadlineMs;
    return 1;
}

uint32_t ModelBind_CheckedInRound(const ModelBind *bind)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < bind->reportCount; i++)
    {
        if (bind->reports[i].isChecked && modelBindIsDue(bind->roundStartMs, bind->reports[i].checkedAtMs))
            count++;
    }

    return count;
}

int ModelBind_IsRunning(const ModelBind *bind)
{
    return bind->state != MODEL_BIND_OFF && bind->state != MODEL_BIND_READY;
}
