/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The core actor on the core queue, as a supervisor component, with the suite in
   network 0's place: a scripted actor under RT_ACTOR_ZIGBEE0 that confirms the model's
   requests and answers them as the LEDVANCE plug does, and refuses every request to a
   second device. The network's state comes first, naming the coordinator; then two
   devices announce; one is interviewed to the end through the actor's messages, the
   other fails once its attempts are spent. The store keeps the first in deCONZ v2's tables
   (model_db.h): its row and descriptors, and no names, as the suite gives the model no
   DDF and so it has no sub-device to hold them. In a second run on the same file the
   actor loads it before the network starts, and, as deCONZ v2 does without the names, its
   announcement has it interviewed again. In the first run the coordinator is put on the map
   by an actor of the suite's on the core queue, as the REST API's actor puts it; the file
   keeps its place in a devices row of its own, and the second run reads it back. Every entry of
   the sink the core gives api_write is set. */

#include <stdio.h>
#include <string.h>
#include "u_threads.h"
#include "harness.h"
#include "pl.h"
#include "dc_mem.h"
#include "dc_log.h"
#include "lifecycle.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "supervisor.h"
#include "core_actor.h"
#include "model_db.h"
#include "zigbee_msg.h"
#include "store.h"
#include "harness_atoms.h"

#define TEST_NET_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_PLUG_IEEE 0x10BDA3FFFEAFDF4Cu
#define TEST_PLUG_ADDRESS 0x6409
#define TEST_QUIET_IEEE 0x00212EFFFF0D0E0Fu
#define TEST_QUIET_ADDRESS 0x1234
#define TEST_COORDINATOR_IEEE 0x00212EFFFF0E212Eu
#define TEST_PINNER RT_ACTOR_TEST_FIRST   /* on the core queue: puts the coordinator on the map */
#define TEST_JOINER (RT_ACTOR_TEST_FIRST + 1)   /* on the core queue: opens joining, reads what is left */
#define TEST_JOIN_ASK 1
#define TEST_JOIN_READ_OPEN 2
#define TEST_JOIN_READ_CLOSED 3
#define TEST_PIN_X 300
#define TEST_PIN_Y (-150)

typedef struct Test
{
    struct am_actor net;
    struct am_actor pinner;
    struct am_actor joiner;
    U_Semaphore started;
    U_Semaphore answered;
    U_Semaphore done;
    uint32_t plugRequests;
    uint32_t quietRequests;
    int isPlugDone;
    int isQuietDone;
    int hasPosted;
    int hasFailed;
    DcStatus pinned;                /* the pin's answer on the core queue */
    uint32_t permitAsked;           /* ZIGBEE_M_PERMIT_JOIN heard, never answered */
    DcStatus joinAsked;             /* the sink's permitJoin's answer */
    uint32_t leftAsked;             /* CoreActor_JoiningSecondsLeft: once asked, before the network told */
    uint32_t leftOpen;              /* once told open for TEST_JOIN_SECONDS */
    uint32_t leftClosed;            /* once told closed */
} Test;

#define TEST_JOIN_SECONDS 60

static Test s_test;

/* the scripted network last, as the real one starts after the model has loaded what it keeps */
static const SupervisorComponent s_components[3] = {
    { "store", RT_ACTOR_STORE, 2000, 2000 },
    { "core", RT_ACTOR_CORE, 5000, 5000 },     /* its load through the store, slow on an SD card */
    { "zigbee0", RT_ACTOR_ZIGBEE0, 1000, 1000 }
};

static const uint8_t s_nodeDesc[] = { 0x01, 0x40, 0x8e, 0x89, 0x11, 0x4a, 0x94, 0x01, 0x00, 0x2a, 0x94, 0x01, 0x00 };
static const uint8_t s_simple[] = {
    0x01, 0x04, 0x01, 0x0a, 0x01, 0x01, 0x0a, 0x00, 0x00, 0x03, 0x00, 0x04, 0x00, 0x05, 0x00, 0x06, 0x00,
    0x05, 0x0b, 0x04, 0x0b, 0x02, 0x07, 0x10, 0xfc, 0x07, 0xfc, 0x04, 0x19, 0x00, 0x00, 0x04, 0x01, 0x04,
    0x06, 0x04
};
static const uint8_t s_basic[] = {
    0x04, 0x00, 0x00, 0x42, 0x08, 'L', 'E', 'D', 'V', 'A', 'N', 'C', 'E',
    0x05, 0x00, 0x00, 0x42, 0x0c, 'P', 'L', 'U', 'G', ' ', 'E', 'U', ' ', 'E', 'M', ' ', 'T'
};

static void testSendToModel(struct am_message *msg)
{
    if (msg)
        Rt_Send(msg);
}

static void testConfirm(const ZigbeeApsDataRequest *request, ZigbeeConfirmStatus status)
{
    ZigbeeApsDataConfirm confirm;
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_ZIGBEE0, RT_ACTOR_CORE, ZIGBEE_M_APS_DATA_CONFIRM);

    memset(&confirm, 0, sizeof(confirm));
    confirm.tag = request->tag;
    confirm.status = (uint8_t)status;
    confirm.dstAddrMode = request->dstAddrMode;
    confirm.dstAddress = request->dstAddress;

    if (msg)
        ZigbeeMsg_PutApsDataConfirm(msg, &confirm);

    testSendToModel(msg);
}

/* What the plug answers to request, as an indication from it. */
static void testAnswer(const ZigbeeApsDataRequest *request)
{
    ZigbeeApsDataIndication answer;
    struct am_message *msg;
    uint8_t *out = answer.asdu;

    memset(&answer, 0, sizeof(answer));
    answer.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    answer.srcAddress = TEST_PLUG_ADDRESS;
    answer.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    answer.clusterId = (uint16_t)(request->clusterId | 0x8000);
    out[0] = request->asdu[0];
    out[1] = 0x00;
    out[2] = (uint8_t)TEST_PLUG_ADDRESS;
    out[3] = (uint8_t)(TEST_PLUG_ADDRESS >> 8);

    if (request->clusterId == 0x0002)
    {
        memcpy(out + 4, s_nodeDesc, sizeof(s_nodeDesc));
        answer.asduLength = (uint16_t)(4 + sizeof(s_nodeDesc));
    }
    else if (request->clusterId == 0x0005)
    {
        out[4] = 1;
        out[5] = 0x01;
        answer.asduLength = 6;
    }
    else if (request->clusterId == 0x0004)
    {
        out[4] = sizeof(s_simple);
        memcpy(out + 5, s_simple, sizeof(s_simple));
        answer.asduLength = (uint16_t)(5 + sizeof(s_simple));
    }
    else
    {
        answer.profileId = 0x0104;
        answer.clusterId = 0x0000;
        answer.srcEndpoint = request->dstEndpoint;
        answer.dstEndpoint = request->srcEndpoint;
        out[0] = 0x18;
        out[1] = request->asdu[1];
        out[2] = 0x01;
        memcpy(out + 3, s_basic, sizeof(s_basic));
        answer.asduLength = (uint16_t)(3 + sizeof(s_basic));
        s_test.isPlugDone = 1;
    }

    msg = Rt_NewMessage(RT_ACTOR_ZIGBEE0, RT_ACTOR_CORE, ZIGBEE_M_APS_DATA_INDICATION);

    if (msg)
        ZigbeeMsg_PutApsDataIndication(msg, &answer);

    testSendToModel(msg);
}

static int testOnMessage(struct am_message *msg)
{
    ZigbeeApsDataRequest request;
    uint16_t tag;

    if (msg->src == RT_ACTOR_SUPERVISOR && Lifecycle_ReadCommand(msg, &tag) == DC_OK)
    {
        if (msg->id == LIFECYCLE_M_START)
        {
            Lifecycle_Report(RT_ACTOR_ZIGBEE0, tag, LIFECYCLE_STARTED);
            U_thread_semaphore_post(&s_test.started);
            return AM_CB_STATUS_OK;
        }

        Lifecycle_Report(RT_ACTOR_ZIGBEE0, tag, LIFECYCLE_STOPPED);
        return AM_CB_STATUS_OK;
    }

    /* as a network whose stack refuses: joining stays as it was, and nothing is told */
    if (msg->src == RT_ACTOR_CORE && msg->id == ZIGBEE_M_PERMIT_JOIN)
    {
        s_test.permitAsked++;
        return AM_CB_STATUS_OK;
    }

    if (msg->src != RT_ACTOR_CORE || msg->id != ZIGBEE_M_APS_DATA_REQUEST)
        return AM_CB_STATUS_UNSUPPORTED;

    if (ZigbeeMsg_GetApsDataRequest(msg, &request) != DC_OK)
        return AM_CB_STATUS_INVALID;

    if (request.dstAddress == TEST_QUIET_ADDRESS)
    {
        s_test.quietRequests++;
        testConfirm(&request, ZIGBEE_CONFIRM_FAILED);

        if (s_test.quietRequests == 3)
            s_test.isQuietDone = 1;
    }
    else
    {
        s_test.plugRequests++;
        testConfirm(&request, ZIGBEE_CONFIRM_SUCCESS);
        testAnswer(&request);
    }

    if (s_test.isPlugDone && s_test.isQuietDone && !s_test.hasPosted)
    {
        s_test.hasPosted = 1;
        U_thread_semaphore_post(&s_test.answered);
    }

    return AM_CB_STATUS_OK;
}

static void testOnDone(int hasFailed)
{
    s_test.hasFailed = hasFailed;
    U_thread_semaphore_post(&s_test.done);
    U_thread_semaphore_post(&s_test.answered);  /* a start that failed answers nothing: not waited for */
}

static void testAnnounce(uint64_t ieee, uint16_t networkAddress)
{
    ZigbeeDeviceAnnce joined;
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_ZIGBEE0, RT_ACTOR_CORE, ZIGBEE_M_DEVICE_ANNCE);

    joined.ieee = ieee;
    joined.networkAddress = networkAddress;
    joined.capability = 0x8e;

    if (msg)
        ZigbeeMsg_PutDeviceAnnce(msg, &joined);

    testSendToModel(msg);
}

/* On the core queue, as the REST API's actor: the coordinator put on the map. */
static int testOnPin(struct am_message *msg)
{
    const ApiWriteSink *sink = CoreActor_ApiWriteInputs()->sink;

    (void)msg;
    CoreActor_ReadClock();
    s_test.pinned = sink->pin(sink->context, TEST_COORDINATOR_IEEE, 1, TEST_PIN_X, TEST_PIN_Y);
    CoreActor_ArmTimerAndSaveNext();
    return AM_CB_STATUS_OK;
}

/* The pinner asked to put the coordinator on the map; a message holds a tag at least. */
static void testPin(void)
{
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_ZIGBEE0, TEST_PINNER, 1);

    if (msg)
    {
        Rt_Api()->msg_put_u16(msg, 0);
        Rt_Api()->msg_put_u8(msg, 0);
    }

    testSendToModel(msg);
}

/* On the core queue, as the REST API's actor: joining asked for, and what is left read. */
static int testOnJoiner(struct am_message *msg)
{
    const ApiWriteSink *sink = CoreActor_ApiWriteInputs()->sink;

    if (msg->id == TEST_JOIN_ASK)
    {
        CoreActor_ReadClock();
        s_test.joinAsked = sink->permitJoin(sink->context, 30);
        CoreActor_ArmTimerAndSaveNext();
        s_test.leftAsked = CoreActor_JoiningSecondsLeft();
    }
    else if (msg->id == TEST_JOIN_READ_OPEN)
    {
        s_test.leftOpen = CoreActor_JoiningSecondsLeft();
    }
    else
    {
        s_test.leftClosed = CoreActor_JoiningSecondsLeft();
    }

    return AM_CB_STATUS_OK;
}

static void testJoiner(am_msg_id id)
{
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_ZIGBEE0, TEST_JOINER, id);

    if (msg)
    {
        Rt_Api()->msg_put_u16(msg, 0);
        Rt_Api()->msg_put_u8(msg, 0);
    }

    testSendToModel(msg);
}

/* How long joining stays open, as the zigbee actor tells its client. */
static void testJoining(uint8_t seconds)
{
    ZigbeePermitJoining joining;
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_ZIGBEE0, RT_ACTOR_CORE, ZIGBEE_M_PERMIT_JOINING);

    joining.seconds = seconds;

    if (msg)
        ZigbeeMsg_PutPermitJoining(msg, &joining);

    testSendToModel(msg);
}

/* The network up, as the zigbee actor tells its client: the model learns the coordinator from it. */
static void testState(void)
{
    ZigbeeInfo info;
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_ZIGBEE0, RT_ACTOR_CORE, ZIGBEE_M_STATE);

    memset(&info, 0, sizeof(info));
    info.state = ZIGBEE_STATE_UP;
    info.ieee = TEST_COORDINATOR_IEEE;
    info.channel = 15;

    if (msg)
        ZigbeeMsg_PutState(msg, &info);

    testSendToModel(msg);
}

/* the core's sink read as the function pointers it is made of, so an entry added later is checked
   without naming it here */
typedef void (*TestSinkEntry)(void);

static int testSinkIsWhole(void)
{
    const ApiWriteSink *sink = CoreActor_ApiWriteInputs()->sink;
    const char *bytes = (const char *)(const void *)sink;
    TestSinkEntry entry;
    uint32_t i;

    if (sizeof(*sink) % sizeof(entry) != 0)
        return 0;

    for (i = 0; i < sizeof(*sink) / sizeof(entry); i++)
    {
        Dc_memcpy(&entry, bytes + i * sizeof(entry), sizeof(entry));

        if (!entry)
            return 0;
    }

    return 1;
}

static int testStart(const char *path)
{
    CoreSetup setup = { .atoms = Harness_Atoms() };
    struct am_message_queue *core;
    struct am_message_queue *net;

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    net = Rt_CreateQueue(TEST_NET_QUEUE, 32);

    if (!core || !net || Timer_Init() != DC_OK || Store_Init(path) != DC_OK || CoreActor_Init(&setup) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.net, RT_ACTOR_ZIGBEE0, testOnMessage);
    AM_INIT_ACTOR(&s_test.pinner, TEST_PINNER, testOnPin);
    AM_INIT_ACTOR(&s_test.joiner, TEST_JOINER, testOnJoiner);

    if (Rt_RegisterActor(&s_test.net, TEST_NET_QUEUE) != DC_OK || Rt_RegisterActor(&s_test.pinner, RT_QUEUE_CORE) != DC_OK ||
        Rt_RegisterActor(&s_test.joiner, RT_QUEUE_CORE) != DC_OK || Supervisor_Init(s_components, 3, testOnDone) != DC_OK)
        return 0;

    if (Rt_StartQueueThread("core", core) != DC_OK || Rt_StartQueueThread("zigbee", net) != DC_OK)
        return 0;

    return Supervisor_RequestStart() == DC_OK;
}

/* What the file keeps after the run: the plug, interviewed, without names; the quiet device never was. */
static void testKept(const char *path)
{
    static ModelDbLoaded kept;
    SqlDb *db = 0;

    /* the network's own address, which the real network keeps in the file and the scripted one does not */
    CHECK(Sql_Open(path, &db) == DC_OK &&
              Sql_Exec(db, "CREATE TABLE IF NOT EXISTS net_network (net INTEGER, name TEXT, value INTEGER, data BLOB, "
                           "PRIMARY KEY(net, name)); INSERT OR REPLACE INTO net_network (net, name, value) VALUES "
                           "(0, 'ieee', 9340351262105902)") == DC_OK &&
              ModelDb_Read(db, &kept) == DC_OK,
          "the file is read after the run");
    CHECK(kept.count == 1 && kept.devices[0].ieee == TEST_PLUG_IEEE &&
          kept.devices[0].networkAddress == TEST_PLUG_ADDRESS && kept.devices[0].hasNodeDesc &&
          kept.devices[0].simpleCount == 1 && kept.devices[0].simple[0].deviceId == 0x010a &&
          DC_TEXT_GET(kept.devices[0].model).length == 0,
          "it keeps the plug's descriptors as its interview found them, no names without a sub-device; the device "
          "that never answered is not kept");
    CHECK(kept.pinnedCoordinator == TEST_COORDINATOR_IEEE && kept.coordinatorPinX == TEST_PIN_X &&
              kept.coordinatorPinY == TEST_PIN_Y,
          "and the coordinator's place, in a devices row of its own, which is no device's");

    if (db)
        Sql_Close(db);
}

int main(int argc, char **argv)
{
    const ModelDevice *plug;
    const ModelDevice *quiet;
    const Model *model;
    RtStats stats;
    int isSecond;

    if (argc != 3)
        return 2;

    isSecond = strcmp(argv[1], "second") == 0;

    if (!isSecond)
        (void)Pl_FileRemove(argv[2]);

    U_thread_semaphore_init(&s_test.started, 0);
    U_thread_semaphore_init(&s_test.answered, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    CHECK(testStart(argv[2]), "the runtime, the store, the model and the scripted network start");
    CHECK(testSinkIsWhole(), "every entry of the core's sink is set");
    U_thread_semaphore_wait(&s_test.started);
    testState();

    /* after the state on the same queue: the coordinator is known when it is put */
    s_test.pinned = DC_ERR_NOT_FOUND;
    if (!isSecond)
        testPin();

    /* all on the core queue, after the state: handled in this order */
    testJoiner(TEST_JOIN_ASK);
    testJoining(TEST_JOIN_SECONDS);
    testJoiner(TEST_JOIN_READ_OPEN);
    testJoining(0);
    testJoiner(TEST_JOIN_READ_CLOSED);

    testAnnounce(TEST_PLUG_IEEE, TEST_PLUG_ADDRESS);
    testAnnounce(TEST_QUIET_IEEE, TEST_QUIET_ADDRESS);
    U_thread_semaphore_wait(&s_test.answered);
    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_GetStats(&stats);
    Rt_Shutdown();
    DcLog_Shutdown();

    model = CoreActor_State()->model;
    plug = Model_DeviceOf(model, TEST_PLUG_IEEE);
    quiet = Model_DeviceOf(model, TEST_QUIET_IEEE);
    CHECK(!s_test.hasFailed, "the model starts and stops as a component");
    CHECK(plug && Device_StateOf((Devices *)CoreActor_State()->devices, plug)->interview.state == INTERVIEW_DONE, "the plug is interviewed through the actor's messages");
    CHECK(plug && strcmp(DcAtoms_Text(model->atoms, plug->manufacturer).text, "LEDVANCE") == 0 &&
          strcmp(DcAtoms_Text(model->atoms, plug->model).text, "PLUG EU EM T") == 0 &&
          plug->basicEndpoint == 0x01, "and the model knows what it is");

    CHECK(s_test.plugRequests == 4, "with four questions: one endpoint, so one simple descriptor");

    if (isSecond)
        CHECK(model->stats.devicesRestored == 1 && model->stats.devicesRestoredPart == 1 && plug && !plug->isKept,
              "in the second run it was known before it announced, without the names a match needs, so interviewed");

    CHECK(quiet && Device_StateOf((Devices *)CoreActor_State()->devices, quiet)->interview.state == INTERVIEW_FAILED && s_test.quietRequests == INTERVIEW_ATTEMPTS,
          "a device whose every request fails is given up after its attempts");
    CHECK(CoreActor_State()->devices->running == 0, "no interview is left running");
    CHECK(model->coordinator == TEST_COORDINATOR_IEEE,
          "the network's state message gives the model the coordinator's address, which every binding names");
    CHECK(stats.sendsFailed == 0 && stats.messagesRefused == 0, "and no message was lost on the way");
    CHECK(s_test.joinAsked == DC_OK && s_test.permitAsked == 1 && s_test.leftAsked == 0,
          "joining asked of the network, and not open before the network tells it so");
    CHECK(s_test.leftOpen > TEST_JOIN_SECONDS - 5 && s_test.leftOpen <= TEST_JOIN_SECONDS,
          "open for the seconds the network told, not the 30 asked");
    CHECK(s_test.leftClosed == 0, "and closed when the network tells it closed");

    if (isSecond)
        CHECK(model->coordinatorPin.isPinned && model->coordinatorPin.ieee == TEST_COORDINATOR_IEEE &&
                  model->coordinatorPin.x == TEST_PIN_X && model->coordinatorPin.y == TEST_PIN_Y,
              "the coordinator's place, kept by the first run, read back");
    else
        CHECK(s_test.pinned == DC_OK && model->coordinatorPin.isPinned &&
                  model->coordinatorPin.ieee == TEST_COORDINATOR_IEEE,
              "the coordinator, no device of the model, put on the map by its address");

    testKept(argv[2]);
    return Harness_Finish("integration.core_actor");
}
