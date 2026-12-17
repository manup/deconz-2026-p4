/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/service.h"
#include "dc_mem.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "stats.h"
#include "http_parse.h"
#include "http_msg.h"
#include "http_actor.h"
#include "core_actor.h"
#include "rest_actor.h"
#include "stats_json.h"
#include "stats_actor.h"

/* The sources, in the order the page lists them: those read here, then those asked. */
typedef enum StatsSourceIndex
{
    STATS_SOURCE_RUNTIME = 0,
    STATS_SOURCE_DDF = 1,
    STATS_SOURCE_MODEL = 2,
    STATS_SOURCE_ATOMS = 3,
    STATS_SOURCE_REST = 4,
    STATS_SOURCE_STORE = 5,
    STATS_SOURCE_NET = 6,
    STATS_SOURCE_HTTP = 7,
    STATS_SOURCE_COUNT = 8
} StatsSourceIndex;

/* the push's timer, apart from the rounds' ids, which are 16 bits */
#define STATS_ACTOR_PUSH_TIMER 0x10000u

typedef struct StatsWaiting
{
    uint32_t tag;                   /* the http actor's */
    uint32_t slot;
} StatsWaiting;

typedef struct StatsActor
{
    struct am_actor actor;
    StatsActorConfig config;
    int isCollecting;
    uint16_t round;                 /* the asks' tag and the timer's id: a late report is told apart */
    uint32_t asked;                 /* sources asked this round, as bits of StatsSourceIndex */
    uint32_t answered;
    uint32_t waitingCount;
    StatsWaiting waiting[HTTP_ACTOR_SLOT_COUNT];
    int hasEventPlace;              /* lent by the http actor for the sockets' next frame */
    uint32_t eventPlace;
    int hasPushed;
    uint64_t pushedMs;
    StatsSource sources[STATS_SOURCE_COUNT];
    uint32_t answersFailed;
} StatsActor;

static StatsActor s_stats;

/* The answer, its body the store's object, which the http actor lets go once sent; lost on
   its way, let go here. */
static void statsAnswer(uint32_t tag, uint32_t slot, uint16_t status, uint32_t object)
{
    HttpMsgAnswer answer;
    struct am_message *msg;

    Dc_memset(&answer, 0, sizeof(answer));
    answer.tag = tag;
    answer.slot = slot;
    answer.status = status;
    answer.object = object;
    answer.contentType = DC_STR("application/json");
    answer.cacheControl = DC_STR("no-store");
    answer.stream = HTTP_MSG_STREAM_SITE;
    msg = Rt_NewMessage(RT_ACTOR_STATS, RT_ACTOR_HTTP, HTTP_M_ANSWER);

    if (!msg)
    {
        /* the http actor's deadline answers the client, and the slot stays lent */
        s_stats.answersFailed++;

        if (object != HTTP_STORE_NONE)
            HttpStore_Release(HttpActor_Store(), object);

        return;
    }

    HttpMsg_PutAnswer(msg, &answer);

    if (Rt_Send(msg) != DC_OK)
    {
        s_stats.answersFailed++;

        if (object != HTTP_STORE_NONE)
            HttpStore_Release(HttpActor_Store(), object);
    }
}

/* The snapshot kept in the store as an answer's body: its id, HTTP_STORE_NONE when it did not fit. */
static uint32_t statsKeep(const StatsSnapshot *snapshot)
{
    HttpStore *store = HttpActor_Store();
    uint8_t *room;
    JsonWrite out;
    DcStr text;
    uint32_t cap;

    room = HttpStore_Begin(store, &cap);
    JsonWrite_Init(&out, (char *)room, cap);
    StatsJson_Write(&out, snapshot);

    if (JsonWrite_Finish(&out, &text) != DC_OK)
        text.length = 0;

    return HttpStore_Commit(store, text.length, 1);
}

static void statsRegionOfArena(StatsReport *report, DcStr name, const Arena *arena)
{
    Stats_Region(report, name, STATS_REGION_BYTES, arena->size, arena->used, arena->peak, arena->refused);
}

/* The device table is not packed: its entries in use, counted. */
static uint32_t statsDevicesUsed(const Model *model)
{
    uint32_t used = 0;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed)
            used++;
    }

    return used;
}

/* What core owns, read on core: the runtime's memory, the DDFs, the model, the atoms, the REST
   API's events. */
static void statsReadLocal(void)
{
    const ApiState *state = CoreActor_State();
    const CoreDbSyncStats *dbSync = CoreActor_DbSyncStats();
    const Model *model = state->model;
    const Devices *layer = state->devices;
    uint32_t devices = statsDevicesUsed(model);
    StatsReport *report;
    RestActorStats rest;
    DcAtomStats atoms;
    RtStats rt;

    Rt_GetStats(&rt);
    report = &s_stats.sources[STATS_SOURCE_RUNTIME].report;
    Stats_Begin(report, DC_STR("runtime"), DC_STR("any"));
    Stats_Region(report, DC_STR("messages"), STATS_REGION_BYTES, RT_MEMORY_BYTES, rt.memoryUsed, rt.memoryPeak,
                 rt.memoryRefused);
    Stats_Counter(report, DC_STR("messagesRefused"), rt.messagesRefused);
    Stats_Counter(report, DC_STR("sendsFailed"), rt.sendsFailed);

    report = &s_stats.sources[STATS_SOURCE_DDF].report;
    Stats_Begin(report, DC_STR("ddf"), DC_STR("core"));

    if (s_stats.config.ddfArena)
        statsRegionOfArena(report, DC_STR("ddfs"), s_stats.config.ddfArena);

    if (s_stats.config.ddf)
    {
        Stats_Counter(report, DC_STR("added"), s_stats.config.ddf->stats.added);
        Stats_Counter(report, DC_STR("refused"), s_stats.config.ddf->stats.refused);
        Stats_Counter(report, DC_STR("full"), s_stats.config.ddf->stats.full);
    }

    if (s_stats.config.ddfLoad)
    {
        Stats_Counter(report, DC_STR("compiled"), s_stats.config.ddfLoad->stats.compiled);
        Stats_Counter(report, DC_STR("unreadable"), s_stats.config.ddfLoad->stats.unreadable);
        Stats_Counter(report, DC_STR("changed"), s_stats.config.ddfLoad->stats.changed);
        Stats_Counter(report, DC_STR("invalid"), s_stats.config.ddfLoad->stats.invalid);
        Stats_Counter(report, DC_STR("arenaFull"), s_stats.config.ddfLoad->stats.full);
    }

    report = &s_stats.sources[STATS_SOURCE_MODEL].report;
    Stats_Begin(report, DC_STR("model"), DC_STR("core"));
    statsRegionOfArena(report, DC_STR("script scratch"), &layer->scratch);
    Stats_Region(report, DC_STR("devices"), STATS_REGION_ENTRIES, MODEL_DEVICE_MAX, devices, devices,
                 model->stats.tableRefused);
    Stats_Region(report, DC_STR("sub-devices"), STATS_REGION_ENTRIES, MODEL_RESOURCE_MAX, model->resourceCount,
                 model->resourceCount, model->stats.resourcesRefused);
    Stats_Region(report, DC_STR("items"), STATS_REGION_ENTRIES, MODEL_ITEM_MAX, model->itemCount, model->itemCount, 0);
    Stats_Region(report, DC_STR("learnt addresses"), STATS_REGION_ENTRIES, DEVICE_LEARNED_MAX, layer->learnedCount,
                 layer->learnedCount, 0);
    Stats_Counter(report, DC_STR("scriptRuns"), model->stats.scriptRuns);
    Stats_Counter(report, DC_STR("functionScriptRuns"), model->stats.functionScriptRuns);
    Stats_Counter(report, DC_STR("scriptErrors"), model->stats.scriptErrors);
    Stats_Counter(report, DC_STR("scriptsOutOfSpace"), model->stats.scriptsOutOfSpace);
    Stats_Counter(report, DC_STR("bindingRounds"), model->stats.bindingRoundsDone);
    Stats_Counter(report, DC_STR("bindingRoundsFailed"), model->stats.bindingRoundsFailed);
    Stats_Counter(report, DC_STR("bindingsMade"), model->stats.bindingsMade);
    Stats_Counter(report, DC_STR("reportsConfigured"), model->stats.reportsConfigured);
    Stats_Counter(report, DC_STR("answersUnmatched"), model->stats.answersUnmatched);
    Stats_Counter(report, DC_STR("answersMalformed"), model->stats.answersMalformed);
    Stats_Counter(report, DC_STR("framesMalformed"), model->stats.framesMalformed);
    Stats_Counter(report, DC_STR("indicationsUnknown"), model->stats.indicationsUnknown);
    Stats_Counter(report, DC_STR("devicesHeard"), model->stats.devicesHeard);
    Stats_Counter(report, DC_STR("polls"), model->stats.polls);
    Stats_Counter(report, DC_STR("readsSent"), model->stats.readsSent);
    Stats_Counter(report, DC_STR("readsAnswered"), model->stats.readsAnswered);
    Stats_Counter(report, DC_STR("readsGivenUp"), model->stats.readsGivenUp);
    Stats_Counter(report, DC_STR("attributesUnsupported"), model->stats.attributesUnsupported);
    Stats_Counter(report, DC_STR("devicesUnreachable"), model->stats.devicesUnreachable);
    Stats_Counter(report, DC_STR("requestsOut"), layer->apsde->requestsOut);
    Stats_Counter(report, DC_STR("groupCommandsSent"), state->groups->stats.sent);
    Stats_Counter(report, DC_STR("groupCommandsDone"), state->groups->stats.done);
    Stats_Counter(report, DC_STR("groupCommandsGivenUp"), state->groups->stats.givenUp);
    Stats_Counter(report, DC_STR("groupCommandsRefused"), state->groups->stats.refused);
    Stats_Counter(report, DC_STR("groupsLearnt"), state->groups->stats.learnt);
    Stats_Counter(report, DC_STR("groupCommandsFull"), state->groups->stats.full);
    Stats_Counter(report, DC_STR("alarmArmsRefused"), state->alarm->stats.refused);
    Stats_Counter(report, DC_STR("alarmTriggers"), state->alarm->stats.triggered);
    Stats_Counter(report, DC_STR("alarmDevicesFull"), state->alarm->stats.full);
    Stats_Counter(report, DC_STR("dbSaves"), dbSync->saves);
    Stats_Counter(report, DC_STR("dbSavesFailed"), dbSync->savesFailed);
    Stats_Counter(report, DC_STR("dbSubmitsRefused"), dbSync->submitsRefused);
    Stats_Counter(report, DC_STR("dbAnswersNotItsJob"), dbSync->answersNotItsJob);

    report = &s_stats.sources[STATS_SOURCE_ATOMS].report;
    Stats_Begin(report, DC_STR("atoms"), DC_STR("any"));

    if (s_stats.config.atoms)
    {
        DcAtoms_Stats(s_stats.config.atoms, &atoms);
        Stats_Region(report, DC_STR("text pool"), STATS_REGION_BYTES, DC_ATOM_POOL_BYTES, atoms.poolUsed, atoms.poolUsed,
                     atoms.refusedFull + atoms.refusedLong);
        Stats_Counter(report, DC_STR("count"), atoms.count);
    }

    report = &s_stats.sources[STATS_SOURCE_REST].report;
    Stats_Begin(report, DC_STR("rest"), DC_STR("core"));

    if (s_stats.config.hasHttp)
    {
        RestActor_GetStats(&rest);
        Stats_Counter(report, DC_STR("eventsSent"), rest.eventsSent);
        Stats_Counter(report, DC_STR("eventsDropped"), rest.eventsDropped);
        Stats_Counter(report, DC_STR("eventsRepeated"), rest.eventsRepeated);
        Stats_Counter(report, DC_STR("apsSent"), rest.apsSent);
        Stats_Counter(report, DC_STR("apsDropped"), rest.apsDropped);
        Stats_Counter(report, DC_STR("keysMade"), rest.keysMade);
        Stats_Counter(report, DC_STR("writesLost"), rest.writesLost);
    }

    s_stats.sources[STATS_SOURCE_RUNTIME].hasReport = 1;
    s_stats.sources[STATS_SOURCE_DDF].hasReport = 1;
    s_stats.sources[STATS_SOURCE_MODEL].hasReport = 1;
    s_stats.sources[STATS_SOURCE_ATOMS].hasReport = s_stats.config.atoms != 0;
    s_stats.sources[STATS_SOURCE_REST].hasReport = s_stats.config.hasHttp;
    s_stats.sources[STATS_SOURCE_RUNTIME].isAnswered = 1;
    s_stats.sources[STATS_SOURCE_DDF].isAnswered = 1;
    s_stats.sources[STATS_SOURCE_MODEL].isAnswered = 1;
    s_stats.sources[STATS_SOURCE_ATOMS].isAnswered = 1;
    s_stats.sources[STATS_SOURCE_REST].isAnswered = 1;
}

/* The sockets' frame: the snapshot kept in the store, sent to the place lent, or none. */
static void statsPush(const StatsSnapshot *snapshot)
{
    struct am_message *msg;
    uint32_t object;

    Timer_Stop(RT_ACTOR_STATS, STATS_ACTOR_PUSH_TIMER);
    object = statsKeep(snapshot);
    s_stats.hasEventPlace = 0;
    s_stats.hasPushed = 1;
    s_stats.pushedMs = Pl_MonotonicMs();
    msg = Rt_NewMessage(RT_ACTOR_STATS, RT_ACTOR_HTTP, HTTP_M_EVENT);

    if (!msg)
    {
        /* the place stays lent, and the sockets get no more frames */
        s_stats.answersFailed++;

        if (object != HTTP_STORE_NONE)
            HttpStore_Release(HttpActor_Store(), object);

        return;
    }

    HttpMsg_PutEvent(msg, s_stats.eventPlace, object, HTTP_MSG_EVENT_LATEST, HTTP_MSG_STREAM_SITE, 0);

    if (Rt_Send(msg) != DC_OK)
    {
        s_stats.answersFailed++;

        if (object != HTTP_STORE_NONE)
            HttpStore_Release(HttpActor_Store(), object);
    }
}

/* The snapshot kept for every waiting request, each answered, and for the sockets. */
static void statsFinish(void)
{
    StatsSnapshot snapshot;
    uint32_t object;
    uint32_t i;

    Timer_Stop(RT_ACTOR_STATS, s_stats.round);
    s_stats.isCollecting = 0;
    statsReadLocal();

    for (i = STATS_SOURCE_STORE; i < STATS_SOURCE_COUNT; i++)
        s_stats.sources[i].isAnswered = (s_stats.answered >> i) & 1u;

    Dc_memset(&snapshot, 0, (uint32_t)sizeof(snapshot));
    snapshot.t = Pl_MonotonicMs() - s_stats.config.startMs;
    snapshot.startMs = (uint32_t)s_stats.config.startMs;
    snapshot.version = s_stats.config.version;
    snapshot.hasNetwork = s_stats.config.hasNetwork;
    snapshot.hasProcess = Pl_ProcessMemory(&snapshot.resident, &snapshot.residentPeak) == DC_OK;
    snapshot.sourceCount = STATS_SOURCE_COUNT;
    snapshot.sources = s_stats.sources;
    snapshot.model = CoreActor_State()->model;
    snapshot.devices = CoreActor_State()->devices;
    snapshot.permitJoinS = CoreActor_JoiningSecondsLeft();

    for (i = 0; i < s_stats.waitingCount; i++)
    {
        object = statsKeep(&snapshot);

        if (object != HTTP_STORE_NONE)
            statsAnswer(s_stats.waiting[i].tag, s_stats.waiting[i].slot, 200, object);
        else
            statsAnswer(s_stats.waiting[i].tag, s_stats.waiting[i].slot, 503, HTTP_STORE_NONE);
    }

    s_stats.waitingCount = 0;

    if (s_stats.hasEventPlace)
        statsPush(&snapshot);
}

static void statsAskOne(StatsSourceIndex index, am_actor_id owner)
{
    if (Stats_Ask(RT_ACTOR_STATS, owner, s_stats.round) == DC_OK)
        s_stats.asked |= 1u << index;
}

/* A round of asks, and the wait for their reports. */
static void statsCollect(void)
{
    s_stats.isCollecting = 1;
    s_stats.round++;
    s_stats.asked = 0;
    s_stats.answered = 0;
    statsAskOne(STATS_SOURCE_STORE, RT_ACTOR_STORE);

    if (s_stats.config.hasNetwork)
        statsAskOne(STATS_SOURCE_NET, RT_ACTOR_ZIGBEE0);

    if (s_stats.config.hasHttp)
        statsAskOne(STATS_SOURCE_HTTP, RT_ACTOR_HTTP);

    if (s_stats.asked == 0 || Timer_Start(RT_ACTOR_STATS, s_stats.round, STATS_ACTOR_WAIT_MS) != DC_OK)
        statsFinish();
}

static void statsOnRequest(struct am_message *msg)
{
    HttpMsgRequest request;

    if (HttpMsg_GetRequest(msg, &request) != DC_OK)
        return;

    /* the page's socket: a frame each second while it is open */
    if (request.isUpgrade)
    {
        if (DcStr_Equal(request.path, DC_STR("/stats")))
            statsAnswer(request.tag, request.slot, 101, HTTP_STORE_NONE);
        else
            statsAnswer(request.tag, request.slot, 404, HTTP_STORE_NONE);

        return;
    }

    if (!DcStr_Equal(request.path, DC_STR("/stats")) || !Http_IsGet(request.method))
    {
        statsAnswer(request.tag, request.slot, 404, HTTP_STORE_NONE);
        return;
    }

    /* every slot is one request: the http actor lends no more than there are */
    if (s_stats.waitingCount == HTTP_ACTOR_SLOT_COUNT)
    {
        statsAnswer(request.tag, request.slot, 503, HTTP_STORE_NONE);
        return;
    }

    s_stats.waiting[s_stats.waitingCount].tag = request.tag;
    s_stats.waiting[s_stats.waitingCount].slot = request.slot;
    s_stats.waitingCount++;

    if (!s_stats.isCollecting)
        statsCollect();
}

/* The http actor's slot for the sockets' next frame: filled a second after the last. */
static void statsOnEventSlot(struct am_message *msg)
{
    uint64_t sinceMs;

    if (HttpMsg_GetEventReady(msg, &s_stats.eventPlace) != DC_OK)
        return;

    s_stats.hasEventPlace = 1;

    /* a round under way for a GET fills it too */
    if (s_stats.isCollecting)
        return;

    sinceMs = Pl_MonotonicMs() - s_stats.pushedMs;

    if (!s_stats.hasPushed || sinceMs >= STATS_ACTOR_PUSH_MS ||
        Timer_Start(RT_ACTOR_STATS, STATS_ACTOR_PUSH_TIMER, (uint32_t)(STATS_ACTOR_PUSH_MS - sinceMs)) != DC_OK)
        statsCollect();
}

static StatsSourceIndex statsSourceOf(am_actor_id owner)
{
    if (owner == RT_ACTOR_STORE)
        return STATS_SOURCE_STORE;

    if (owner == RT_ACTOR_ZIGBEE0)
        return STATS_SOURCE_NET;

    if (owner == RT_ACTOR_HTTP)
        return STATS_SOURCE_HTTP;

    return STATS_SOURCE_COUNT;
}

static void statsOnReport(struct am_message *msg)
{
    StatsSourceIndex index = statsSourceOf(msg->src);
    StatsReport report;
    uint16_t tag;

    if (index == STATS_SOURCE_COUNT || Stats_GetReport(msg, &tag, &report) != DC_OK)
        return;

    /* a late one is still the latest there is */
    s_stats.sources[index].report = report;
    s_stats.sources[index].hasReport = 1;

    if (!s_stats.isCollecting || tag != s_stats.round)
        return;

    s_stats.answered |= 1u << index;

    if (s_stats.answered == s_stats.asked)
        statsFinish();
}

static int statsOnMessage(struct am_message *msg)
{
    uint32_t timerId;

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_REQUEST)
    {
        statsOnRequest(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_EVENT_READY)
    {
        statsOnEventSlot(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == STATS_M_REPORT)
    {
        statsOnReport(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_TIMER && Timer_IsExpired(msg, &timerId))
    {
        if (timerId == STATS_ACTOR_PUSH_TIMER && s_stats.hasEventPlace && !s_stats.isCollecting)
            statsCollect();
        else if (s_stats.isCollecting && timerId == s_stats.round)
            statsFinish();

        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_TIMER && msg->id == TIMER_M_START_RSP)
        return AM_CB_STATUS_OK;

    return AM_CB_STATUS_UNSUPPORTED;
}

DcStatus StatsActor_Init(const StatsActorConfig *config)
{
    Dc_memset(&s_stats, 0, (uint32_t)sizeof(s_stats));
    s_stats.config = *config;
    AM_INIT_ACTOR(&s_stats.actor, RT_ACTOR_STATS, statsOnMessage);
    return Rt_RegisterActor(&s_stats.actor, RT_QUEUE_CORE);
}
