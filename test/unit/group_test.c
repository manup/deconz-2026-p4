/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/group/group: a light's groups kept on the light as deCONZ v2's processGroupTasks keeps them:
   Add Group and Remove Group sent one at a time at its pace, each done by its answer, sent again
   without one and given up after its tries; a membership read of a light heard lately, its answer's
   groups learnt, one no row has made as "Group <id>", one the light lost added again; the answers
   taken. A group's members read back after its action, its scenes made, recalled and deleted, and
   its any_on and all_on, and each change of them told once. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "zcl_spec.h"
#include "group.h"

#define TEST_BULB 0x000B57FFFE265680u

static Model s_model;
static Groups s_groups;
static Apsde s_apsde;

/* An indication read as apsde reads it, given to group. */
static ZclCodecHandling testGroupIndication(const ZigbeeApsDataIndication *aps)
{
    ApsdeIndication indication;

    Apsde_ReadIndication(aps, &indication);
    return Group_OnIndication(&s_groups, &indication, ZCL_CODEC_NOT_PROCESSED);
}
static ZigbeeApsDataRequest s_sent[12];
static uint32_t s_sentCount;
static uint32_t s_changed;

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static DcStatus testSend(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;

    if (s_sentCount < 12)
    {
        s_sent[s_sentCount] = *request;
        s_sentCount++;
    }

    return DC_OK;
}

static void testChanged(void *context, uint16_t lightId)
{
    (void)context;
    (void)lightId;
    s_changed++;
}

static uint16_t s_readBack[4];
static uint32_t s_readBackCount;

static void testReadBack(void *context, uint16_t lightId)
{
    (void)context;

    if (s_readBackCount < 4)
    {
        s_readBack[s_readBackCount] = lightId;
        s_readBackCount++;
    }
}

/* the stateChanged calls since testInit: address, item, value, previous each */
static int32_t s_stateTold[4][4];
static uint32_t s_stateToldCount;

static void testStateChanged(void *context, uint16_t groupId, GroupStateItem item, int value, int previous)
{
    (void)context;

    if (s_stateToldCount < 4)
    {
        s_stateTold[s_stateToldCount][0] = groupId;
        s_stateTold[s_stateToldCount][1] = (int32_t)item;
        s_stateTold[s_stateToldCount][2] = value;
        s_stateTold[s_stateToldCount][3] = previous;
    }

    s_stateToldCount++;
}

static ModelItemDef s_stateDefs[3];

static ModelItemSpec s_ownSpecs[1];
static ModelItemSpec s_lightSpecs[3];

static const ModelItemDef *testDefine(uint32_t i, const char *name, const char *type)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(name, 40), &atom);
    ModelItem_Define(&s_stateDefs[i], atom, type);
    return Model_DefineItem(&s_model, &s_stateDefs[i]);
}

/* the device's own state/reachable, and a light's state/on, state/bri and its reachable, the device's */
static void testDefineItems(void)
{
    static const uint8_t sources[1] = { MODEL_SOURCE_REACHABLE };

    Dc_memset(s_ownSpecs, 0, sizeof(s_ownSpecs));
    Dc_memset(s_lightSpecs, 0, sizeof(s_lightSpecs));
    s_ownSpecs[0].def = testDefine(0, "state/reachable", "Bool");
    s_lightSpecs[0] = s_ownSpecs[0];
    s_lightSpecs[1].def = testDefine(1, "state/on", "Bool");
    s_lightSpecs[2].def = testDefine(2, "state/bri", "UInt8");
    s_lightSpecs[1].hasSource = 1;
    (void)Model_DefineDevice(&s_model, s_ownSpecs, sources, 1);
}

static void testInit(int isHeard, const char *groups)
{
    ModelRestIds lights;
    ModelRestIds sensors;
    ModelDevice *device;
    GroupSink sink;
    ApsdeSink apsdeSink;
    ModelSink modelSink;

    modelSink.event = testNoEvent;
    modelSink.context = 0;
    Model_Init(&s_model, &modelSink, Harness_Atoms());
    testDefineItems();
    ModelRestIds_Init(&lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Load(&lights, TEST_BULB, 1, 0, 0, 3, DC_STR("Desk"));
    ModelRestIds_SetGroupsText(&lights, 3, DcStr_Bounded(groups, 32));
    Model_RestoreRestIds(&s_model, &lights, &sensors);
    device = Model_Add(&s_model, TEST_BULB);

    if (device)
    {
        device->networkAddress = 0xef51;
        device->isHeard = isHeard;
        device->heardMs = 1500;
    }

    sink.lightGroupsChanged = testChanged;
    sink.readBack = testReadBack;
    sink.stateChanged = testStateChanged;
    s_readBackCount = 0;
    s_stateToldCount = 0;
    sink.context = 0;
    apsdeSink.dataRequest = testSend;
    apsdeSink.context = 0;
    Apsde_Init(&s_apsde, &apsdeSink);
    s_apsde.zclSequence = 0x41;
    Group_Init(&s_groups, &s_model, &s_apsde, &sink);
    s_sentCount = 0;
    s_changed = 0;
}

/* the light's answer: a Groups cluster command, server to client */
static ZclCodecHandling testAnswer(uint8_t command, const uint8_t *payload, uint32_t length)
{
    ZigbeeApsDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_IEEE;    /* as the stack gives it, the address beside */
    indication.srcAddress = 0xef51;
    indication.srcExtAddress = TEST_BULB;
    indication.srcEndpoint = 1;
    indication.dstEndpoint = 1;
    indication.profileId = ZCL_PROFILE_HA;
    indication.clusterId = ZCL_CLUSTER_GROUPS;
    indication.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT, 0, 7,
                                                       command, payload, length, indication.asdu, ZIGBEE_ASDU_MAX);
    return testGroupIndication(&indication);
}

static const ModelRestId *testLight(void)
{
    return ModelRestIds_ById(&s_model.lights, 3);
}

static void testAddRemove(void)
{
    static const uint8_t added[] = { 0x00, 0x05, 0x00 };
    static const uint8_t notFound[] = { 0x8b, 0x05, 0x00 };
    const ZigbeeApsDataRequest *sent;

    testInit(0, "");
    CHECK(Group_AddLight(&s_groups, 3, 5) && testLight()->groupCount == 1 && testLight()->groups[0] == 5 &&
              testLight()->isGroupsChanged && s_changed == 1,
          "a light added: listed at once, its row to be written");
    Group_Turn(&s_groups, 900);
    sent = &s_sent[0];
    CHECK(s_sentCount == 1 && sent->clusterId == ZCL_CLUSTER_GROUPS && sent->dstAddress == 0xef51 &&
              sent->dstEndpoint == 1 && sent->asdu[0] == ZCL_FC_CLUSTER_SPECIFIC && sent->asdu[1] == 0x42 &&
              sent->asdu[2] == 0x00 && sent->asdu[3] == 0x05 && sent->asdu[4] == 0x00 && sent->asdu[5] == 0x00 &&
              sent->asduLength == 6,
          "Add Group sent: the group, no name");
    CHECK(testAnswer(0x00, added, sizeof(added)) == ZCL_CODEC_PROCESSED && s_groups.stats.done == 1,
          "its answer SUCCESS: done, taken");
    Group_Turn(&s_groups, 900 + GROUP_RETRY_MS + GROUP_PACE_MS);
    CHECK(s_sentCount == 1, "not sent again");

    CHECK(Group_RemoveLight(&s_groups, 3, 5) && testLight()->groupCount == 0, "removed by a client: no longer listed");
    Group_Turn(&s_groups, 20000);
    CHECK(s_sentCount == 2 && s_sent[1].asdu[2] == 0x03 && s_sent[1].asduLength == 5, "Remove Group sent");
    CHECK(testAnswer(0x03, notFound, sizeof(notFound)) == ZCL_CODEC_PROCESSED && s_groups.stats.done == 2,
          "its answer NOT_FOUND: done, as the light holds it not");
    CHECK(!Group_RemoveLight(&s_groups, 3, 5), "a group it does not list: nothing to remove");
}

static void testRetries(void)
{
    uint32_t i;

    testInit(0, "");
    (void)Group_AddLight(&s_groups, 3, 7);

    for (i = 0; i < 5; i++)
        Group_Turn(&s_groups, 900 + i * (GROUP_RETRY_MS + GROUP_PACE_MS));

    CHECK(s_sentCount == GROUP_TRIES_MAX && s_groups.stats.givenUp == 1,
          "no answer: sent again after its wait, given up after its tries");
}

static void testMembership(void)
{
    static const uint8_t membership[] = { 0x10, 0x02, 0x05, 0x00, 0x09, 0x00 };
    ModelGroup groups[2];

    testInit(1, "12");
    Dc_memset(groups, 0, sizeof(groups));
    groups[0].address = 5;
    (void)DC_TEXT_SET(groups[0].name, DC_STR("Kitchen"));
    groups[1].address = 12;
    Model_RestoreGroups(&s_model, groups, 2);
    Group_Turn(&s_groups, 2000);
    CHECK(s_sentCount == 1 && s_sent[0].asdu[2] == 0x02 && s_sent[0].asdu[3] == 0x00,
          "a light heard lately: asked its membership first, of every group");
    CHECK(testAnswer(0x02, membership, sizeof(membership)) == ZCL_CODEC_PROCESSED && testLight()->groupCount == 3 &&
              s_groups.stats.learnt == 2 && ModelGroups_ByAddress(&s_model.groups, 9) &&
              ModelGroups_ByAddress(&s_model.groups, 9)->isSaveDue &&
              DcStr_EqualText(DC_TEXT_GET(ModelGroups_ByAddress(&s_model.groups, 9)->name), "Group 9"),
          "its answer: the groups it has learnt, one no row has made as deCONZ v2's Group 9");
    Group_Turn(&s_groups, 2000 + GROUP_PACE_MS);
    CHECK(s_sentCount == 2 && s_sent[1].asdu[2] == 0x00 && s_sent[1].asdu[3] == 12,
          "the group it lists and does not hold: added again");
}

/* a light not reachable: its command waits with no deadline, sent when it is heard again */
static void testUnreachable(void)
{
    ModelDevice *device;
    uint32_t atMs = 0;

    testInit(0, "");
    device = Model_ByIeee(&s_model, TEST_BULB);
    device->isUnreachable = 1;
    (void)Group_AddLight(&s_groups, 3, 7);
    Group_Turn(&s_groups, 900);
    CHECK(s_sentCount == 0 && !Group_NextDeadline(&s_groups, 900, &atMs) &&
              !Group_NextDeadline(&s_groups, 900 + GROUP_RETRY_MS, &atMs),
          "a light not reachable: nothing sent, no deadline to wake the core for");
    device->isUnreachable = 0;
    CHECK(Group_NextDeadline(&s_groups, 1000, &atMs) && atMs == 1000, "reachable again: its command due");
    Group_Turn(&s_groups, 1000);
    CHECK(s_sentCount == 1 && s_sent[0].asdu[2] == 0x00, "and sent");
}

/* a light that has no Get Group Membership: its Default Response ends the read */
static void testDefaultResponse(void)
{
    static const uint8_t unsupported[] = { 0x02, 0x81 };
    ZigbeeApsDataIndication indication;

    testInit(1, "");
    Group_Turn(&s_groups, 2000);
    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_IEEE;    /* as the stack gives it, the address beside */
    indication.srcAddress = 0xef51;
    indication.srcExtAddress = TEST_BULB;
    indication.srcEndpoint = 1;
    indication.profileId = ZCL_PROFILE_HA;
    indication.clusterId = ZCL_CLUSTER_GROUPS;
    indication.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_SERVER_TO_CLIENT, 0, 0x42, ZCL_CMD_DEFAULT_RESPONSE,
                                                       unsupported, sizeof(unsupported), indication.asdu, ZIGBEE_ASDU_MAX);
    CHECK(s_sentCount == 1 &&
              testGroupIndication(&indication) == ZCL_CODEC_NOT_PROCESSED &&
              s_groups.stats.refused == 1,
          "UNSUP_COMMAND to Get Group Membership: refused, left to zcl_server");
    Group_Turn(&s_groups, 2000 + GROUP_RETRY_MS + GROUP_PACE_MS);
    CHECK(s_sentCount == 1, "not asked again");
}

/* a lost Remove Group: sent again while the light holds the group, until a read shows it gone;
   a deleted group the light holds removed, not learnt */
static void testLostRemove(void)
{
    static const uint8_t holds[] = { 0x10, 0x02, 0x05, 0x00, 0x08, 0x00 };
    static const uint8_t none[] = { 0x10, 0x00 };
    ModelGroup groups[2];
    uint32_t i;
    uint32_t nowMs = 900;

    testInit(0, "5");
    Dc_memset(groups, 0, sizeof(groups));
    groups[0].address = 5;
    groups[1].address = 8;
    groups[1].isDeleted = 1;
    Model_RestoreGroups(&s_model, groups, 2);
    (void)Group_RemoveLight(&s_groups, 3, 5);

    for (i = 0; i < GROUP_TRIES_MAX + 1; i++, nowMs += GROUP_RETRY_MS + GROUP_PACE_MS)
        Group_Turn(&s_groups, nowMs);

    CHECK(s_sentCount == GROUP_TRIES_MAX && s_groups.stats.givenUp == 1, "Remove Group lost: given up after its tries");
    CHECK(testAnswer(0x02, holds, sizeof(holds)) == ZCL_CODEC_PROCESSED && testLight()->groupCount == 0 &&
              s_groups.stats.learnt == 0,
          "a read shows it holds the group, and a deleted one: neither learnt");
    Group_Turn(&s_groups, nowMs);
    Group_Turn(&s_groups, nowMs + GROUP_PACE_MS);
    CHECK(s_sentCount == GROUP_TRIES_MAX + 2 && s_sent[GROUP_TRIES_MAX].asdu[2] == 0x03 &&
              s_sent[GROUP_TRIES_MAX + 1].asdu[2] == 0x03,
          "both removed");
    (void)testAnswer(0x02, none, sizeof(none));
    CHECK(s_groups.removed[0].lightId == 0, "a read shows it gone: the removal forgotten");
}

/* after a group's action its members read back once its transition has passed */
static void testReadBackAfterAction(void)
{
    uint32_t atMs = 0;

    testInit(0, "5");
    Group_ReadBack(&s_groups, 5, 1400, 1000);
    Group_ReadBack(&s_groups, 6, 1400, 1000);
    Group_Turn(&s_groups, 1500);
    CHECK(s_readBackCount == 0 && Group_NextDeadline(&s_groups, 1500, &atMs) && atMs == 2401,
          "its transition not passed: none read, the deadline its end");
    Group_Turn(&s_groups, 2401);
    CHECK(s_readBackCount == 1 && s_readBack[0] == 3, "then the member read back, a light of another group not");
    Group_Turn(&s_groups, 5000);
    CHECK(s_readBackCount == 1 && !Group_NextDeadline(&s_groups, 5000, &atMs), "once");
}

/* a light's scene answer, server to client, from the stack's IEEE address mode */
static ZclCodecHandling testSceneAnswer(uint8_t command, const uint8_t *payload, uint32_t length)
{
    ZigbeeApsDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_IEEE;
    indication.srcAddress = 0xef51;
    indication.srcExtAddress = TEST_BULB;
    indication.srcEndpoint = 1;
    indication.profileId = ZCL_PROFILE_HA;
    indication.clusterId = ZCL_CLUSTER_SCENES;
    indication.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT, 0, 7,
                                                       command, payload, length, indication.asdu, ZIGBEE_ASDU_MAX);
    return testGroupIndication(&indication);
}

/* a group's scenes: made and stored as two groupcasts, recalled as one and read back, deleted
   by a Remove Scene to each member, whose answer is taken */
static void testScenes(void)
{
    static const uint8_t removed[] = { 0x00, 0x05, 0x00, 0x01 };
    ModelGroup group;
    const ModelScene *scene;
    uint8_t id;

    testInit(0, "5");
    Dc_memset(&group, 0, sizeof(group));
    group.address = 5;
    Model_RestoreGroups(&s_model, &group, 1);
    id = Group_SceneMake(&s_groups, 5, 0, DC_STR(""), 1000);
    scene = ModelScenes_FindConst(&s_model.scenes, 5, 1);
    CHECK(id == 1 && scene && Dc_streq(DC_TEXT_GET(scene->name).text, "Scene 1") && scene->tt == 10 &&
              scene->isSaveDue,
          "a scene made at the lowest id, deCONZ v2's name and transition time, its row to write");
    CHECK(s_sentCount == 2 && s_sent[0].dstAddrMode == ZIGBEE_ADDR_MODE_GROUP && s_sent[0].dstAddress == 5 &&
              s_sent[0].clusterId == ZCL_CLUSTER_SCENES && s_sent[0].asdu[2] == 0x00 && s_sent[0].asdu[3] == 5 &&
              s_sent[0].asdu[5] == 1 && s_sent[0].asdu[6] == 1 && s_sent[0].asduLength == 9 &&
              s_sent[1].asdu[2] == 0x04 && s_sent[1].asduLength == 6,
          "stored: an empty Add Scene of 1 s, then Store Scene, both groupcast");
    CHECK(Group_SceneStore(&s_groups, 5, 1, 1, 5, 2000) && scene->tt == 5 && s_sentCount == 4 &&
              s_sent[2].asdu[2] == 0x40 && s_sent[2].asdu[6] == 5,
          "stored again at half a second: Enhanced Add Scene, in tenths");
    CHECK(Group_SceneRecall(&s_groups, 5, 1, 3000) && s_sentCount == 5 && s_sent[4].asdu[2] == 0x05 &&
              ModelGroups_ByAddress(&s_model.groups, 5)->action.hasScene &&
              ModelGroups_ByAddress(&s_model.groups, 5)->action.scene == 1,
          "recalled: Recall Scene groupcast, the group's action.scene");
    Group_Turn(&s_groups, 3000 + 500 + 1000 + 1);
    CHECK(s_readBackCount == 1, "its member read back after its transition");
    CHECK(!Group_SceneRecall(&s_groups, 5, 9, 3000), "a scene there is not: not recalled");

    CHECK(Group_SceneDelete(&s_groups, 5, 1) && scene->isDeleted, "deleted");
    Group_Turn(&s_groups, 6000);
    CHECK(s_sentCount == 6 && s_sent[5].dstAddrMode == ZIGBEE_ADDR_MODE_NWK && s_sent[5].clusterId == ZCL_CLUSTER_SCENES &&
              s_sent[5].asdu[2] == 0x02 && s_sent[5].asdu[5] == 1,
          "Remove Scene to the member");
    CHECK(testSceneAnswer(0x02, removed, sizeof(removed)) == ZCL_CODEC_PROCESSED && s_groups.stats.done == 1,
          "its answer handling, done");
    CHECK(Group_SceneMake(&s_groups, 5, 0, DC_STR("Evening"), 7000) == 1, "the deleted scene's id given again");

    (void)Group_RemoveLight(&s_groups, 3, 5);
    CHECK(scene->lightCount == 0, "a light taken out of the group leaves its scenes");
}

/* any_on and all_on of its reachable lights, a light's state/reachable the device's own, as the
   cascade lists it with no source of the light's */
static void testState(void)
{
    ModelResourceSpec resource;
    ModelGroupList first;
    ModelGroup group;
    ModelDevice *device;
    ModelItem *on;
    ModelItem *bri;
    DcAtom type = 0;
    int64_t lowest = 0;
    int64_t highest = 0;
    int anyOn = 1;
    int allOn = 1;

    testInit(1, "5");
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("Color temperature light"), &type);
    Dc_memset(&resource, 0, sizeof(resource));
    resource.type = type;
    resource.isLight = 1;
    resource.endpoint = 0x01;
    resource.itemCount = 3;
    resource.items = s_lightSpecs;
    device = Model_ByIeee(&s_model, TEST_BULB);
    CHECK(device && Model_MakeResources(&s_model, device, &resource, 1, 0, 1000, &first), "a light of the group");

    if (!device)
        return;

    CHECK(!Group_State(&s_model, 5, &anyOn, &allOn) && !anyOn && !allOn, "no such group: neither");
    Dc_memset(&group, 0, sizeof(group));
    group.address = 5;
    Model_RestoreGroups(&s_model, &group, 1);
    Model_SyncDevice(&s_model, device);
    on = &s_model.items[Model_ItemOf(&s_model, device, 0, "state/on") - s_model.items];
    on->isSet = 1;
    on->number = 1;
    CHECK(Group_State(&s_model, 5, &anyOn, &allOn) && anyOn && allOn,
          "its light on and reachable by its device's item: any_on and all_on");
    Group_OnLightState(&s_groups, 3);
    CHECK(s_stateToldCount == 2 && s_stateTold[0][0] == 5 && s_stateTold[0][1] == GROUP_STATE_ANY_ON &&
              s_stateTold[0][2] == 1 && s_stateTold[0][3] == 0 && s_stateTold[1][0] == 5 &&
              s_stateTold[1][1] == GROUP_STATE_ALL_ON && s_stateTold[1][2] == 1 && s_stateTold[1][3] == 0,
          "Group_OnLightState tells group 5's any_on 1, then its all_on 1, each previous 0");
    Group_OnLightState(&s_groups, 3);
    CHECK(s_stateToldCount == 2, "again with nothing changed: told nothing");
    CHECK(!Group_BriRange(&s_model, 5, &lowest, &highest), "no brightness told: no range");
    bri = &s_model.items[Model_ItemOf(&s_model, device, 0, "state/bri") - s_model.items];
    bri->isSet = 1;
    bri->number = 40;
    CHECK(Group_BriRange(&s_model, 5, &lowest, &highest) && lowest == 40 && highest == 40,
          "its one light's brightness: lowest and highest");
    device->isUnreachable = 1;
    Model_SyncDevice(&s_model, device);
    CHECK(Group_State(&s_model, 5, &anyOn, &allOn) && !anyOn && !allOn, "the device unreachable: neither");
    Group_OnLightState(&s_groups, 3);
    CHECK(s_stateToldCount == 4 && s_stateTold[2][0] == 5 && s_stateTold[2][1] == GROUP_STATE_ANY_ON &&
              s_stateTold[2][2] == 0 && s_stateTold[2][3] == 1 && s_stateTold[3][0] == 5 &&
              s_stateTold[3][1] == GROUP_STATE_ALL_ON && s_stateTold[3][2] == 0 && s_stateTold[3][3] == 1,
          "Group_OnLightState tells group 5's any_on 0, then its all_on 0, each previous 1");
    CHECK(!Group_BriRange(&s_model, 5, &lowest, &highest), "nor a range");
    s_model.groups.allAddress = 5;
    s_stateToldCount = 0;
    device->isUnreachable = 0;
    Model_SyncDevice(&s_model, device);
    Group_OnLightState(&s_groups, 3);
    CHECK(s_stateToldCount == 2 && s_stateTold[0][0] == 0 && s_stateTold[1][0] == 0,
          "the All group's state told as group 0, the id deCONZ v2's rules name it by");
}

/* the All group and a group deleted: neither learnt nor added again */
static void testAllGroup(void)
{
    static const uint8_t membership[] = { 0x10, 0x01, 0xf0, 0xff };
    ModelGroup groups[2];

    testInit(1, "65520,8");
    Dc_memset(groups, 0, sizeof(groups));
    groups[0].address = 8;
    groups[0].isDeleted = 1;
    groups[1].address = 9;
    Model_RestoreGroups(&s_model, groups, 2);
    s_model.groups.allAddress = 0xfff0;
    Group_Turn(&s_groups, 2000);
    CHECK(testAnswer(0x02, membership, sizeof(membership)) == ZCL_CODEC_PROCESSED && s_groups.stats.learnt == 0 &&
              !ModelGroups_NextSaveDue(&s_model.groups) && !ModelGroups_ByAddress(&s_model.groups, 0xfff0),
          "the All group held: not learnt, no row made");
    Group_Turn(&s_groups, 2000 + GROUP_PACE_MS);
    CHECK(s_sentCount == 1, "the All group and a deleted group listed, not held: neither added again");
}

/* the All group left alone where only it would make a difference */
static void testAllGroupLeftAlone(void)
{
    static const uint8_t listed[] = { 0x10, 0x01, 0xf0, 0xff };
    static const uint8_t none[] = { 0x10, 0x00 };
    ModelGroup all;

    testInit(1, "8");
    s_model.groups.allAddress = 0xfff0;
    Group_Turn(&s_groups, 2000);
    CHECK(testAnswer(0x02, listed, sizeof(listed)) == ZCL_CODEC_PROCESSED && s_groups.stats.learnt == 0 &&
              !ModelGroups_NextSaveDue(&s_model.groups) &&
              testLight()->groupCount == 1 && testLight()->groups[0] == 8,
          "the All group listed by a light that does not hold it: not learnt");

    testInit(1, "65520");
    Dc_memset(&all, 0, sizeof(all));
    all.address = 0xfff0;
    Model_RestoreGroups(&s_model, &all, 1);
    s_model.groups.allAddress = 0xfff0;
    Group_Turn(&s_groups, 2000);
    CHECK(testAnswer(0x02, none, sizeof(none)) == ZCL_CODEC_PROCESSED, "a membership without the All group");
    Group_Turn(&s_groups, 2000 + GROUP_PACE_MS);
    CHECK(s_sentCount == 1, "the All group held but not listed: not added again");
}

int main(void)
{
    testAddRemove();
    testRetries();
    testMembership();
    testUnreachable();
    testAllGroup();
    testAllGroupLeftAlone();
    testDefaultResponse();
    testLostRemove();
    testReadBackAfterAction();
    testScenes();
    testState();
    return Harness_Finish("unit.group");
}
