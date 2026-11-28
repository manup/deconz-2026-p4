/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rule_action/rule_action: a write as legacy has one made a typed action: its address read
   with or without legacy's /api/<key>, PUT /groups/<id>/action groupcast through the sink, its
   answers as legacy's, any write not mapped given to the runner, a light there is not answered
   as legacy's 404. A light's state is unit.model's, on its light with its commands. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "rule_action.h"

static Model s_model;
static RuleActionWrite s_write;
static char s_acted[64];
static uint32_t s_actedMs;
static ModelGroupAction s_actedAction;
static uint32_t s_runCount;
static uint32_t s_lightCount;
static DeviceRefusal s_groupRefusal;

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static uint32_t testLight(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                          uint32_t count)
{
    (void)context;
    (void)ieee;
    (void)resource;
    (void)commands;
    (void)count;
    s_lightCount++;
    return 1;
}

static DeviceRefusal testGroup(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                               uint32_t transitionMs, const ModelGroupAction *action)
{
    U_SStream ss;
    uint32_t i;

    (void)context;
    s_actedAction = *action;
    U_sstream_init(&ss, s_acted, sizeof(s_acted));
    U_sstream_put_ulonglong(&ss, address);

    for (i = 0; i < count; i++)
    {
        U_sstream_put_char(&ss, ' ');
        U_sstream_put_str(&ss, commands[i].name);
    }

    s_actedMs = transitionMs;
    return s_groupRefusal;
}

static uint32_t s_recalled;

static int testRecall(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    s_recalled = (uint32_t)address << 8 | id;
    return 1;
}

static int testRun(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    (void)address;
    (void)method;
    (void)body;
    s_runCount++;
    return 1;
}

static const RuleActionSink s_sink = { .requestLight = testLight,
                                       .actGroup = testGroup,
                                       .sceneRecall = testRecall,
                                       .run = testRun };

/* the action of address and method: 1 when the runner took it */
static int testIsRun(const char *address, const char *method)
{
    uint32_t before = s_runCount;

    (void)RuleAction_Run(&s_write, &s_model, 0, &s_sink, DcStr_Bounded(address, 64), DcStr_Bounded(method, 8),
                         DC_STR("{\"on\": true}"));
    return s_runCount == before + 1;
}

static int testAct(const char *address, const char *body)
{
    return RuleAction_Run(&s_write, &s_model, 0, &s_sink, DcStr_Bounded(address, 64), DC_STR("PUT"),
                          DcStr_Bounded(body, 128));
}

int main(void)
{
    ModelSink sink;
    ModelGroup group;

    sink.event = testNoEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    Dc_memset(&group, 0, sizeof(group));
    group.address = 3;
    Model_RestoreGroups(&s_model, &group, 1);

    CHECK(!testIsRun("/lights/5/state", "PUT") && !testIsRun("/api/1234567890/lights/5/state", "PUT") &&
              !testIsRun("/api/rule/groups/3/action", "PUT") && !testIsRun("/groups/0/action", "PUT"),
          "a light's state and a group's action, with legacy's /api/<key> or without: mapped");
    CHECK(testIsRun("/lights/5/state", "PATCH") && testIsRun("/lights/5", "PUT") &&
              testIsRun("/lights/0/state", "PUT") &&
              testIsRun("/lights/05/state", "PUT") && testIsRun("/groups/01/action", "PUT") &&
              testIsRun("/lights/5/state/x", "PUT") && testIsRun("/schedules/7", "PUT") &&
              testIsRun("/api/", "PUT"),
          "any other method, path or resource, or an id of a leading zero as REST's routes refuse it: the runner's");
    s_runCount = 0;

    CHECK(testAct("/api/KEY/groups/3/action", "{\"on\": true, \"bri\": 100, \"transitiontime\": 5}") &&
              Dc_streq(s_acted, "3 bri") && s_actedMs == 900 && s_actedAction.on && s_actedAction.bri == 100,
          "a group's action: bri, on with it, groupcast; its lights read back after its transition");
    CHECK(s_write.answerCount == 3 && Dc_streq(s_write.answers[0].address, "/groups/3/action/on") &&
              Dc_streq(s_write.answers[0].text, "true") &&
              Dc_streq(s_write.answers[2].address, "/groups/3/action/transitiontime") &&
              Dc_streq(s_write.answers[2].text, "5"),
          "each key's success, in legacy's order");
    s_groupRefusal = DEVICE_REFUSED_FULL;
    CHECK(!testAct("/groups/3/action", "{\"on\": false}"), "the groupcast refused: not 200, the actions end");
    s_groupRefusal = DEVICE_REFUSED_NONE;
    CHECK(!testAct("/groups/3/action", "{\"hue\": 5}") && s_write.answers[0].type == 6, "a key not served: refused");
    CHECK(!testAct("/groups/9/action", "{\"on\": true}") && !testAct("/groups/0/action", "{\"on\": true}"),
          "no such group, and the All group not kept: none");

    (void)ModelScenes_Add(&s_model.scenes, 3, 1);
    CHECK(testAct("/api/KEY/groups/3/scenes/1/recall", "{}") && s_recalled == (3u << 8 | 1u) &&
              Dc_streq(s_write.answers[0].text, "\"1\""),
          "a scene recalled through the sink, as Phoscon's switch rules recall one");
    CHECK(testAct("/groups/3/scenes/next/recall", "") && s_recalled == (3u << 8 | 1u), "next among the group's scenes");
    CHECK(!testAct("/groups/3/scenes/9/recall", "") && s_runCount == 0, "a scene there is not: not 200");

    CHECK(!testAct("/lights/7/state", "{\"on\": true}") && s_lightCount == 0 && s_runCount == 0,
          "a light there is not: not 200, nothing asked");
    CHECK(!testAct("/api/KEY/sensors/7/state", "{\"flag\": true}") && s_runCount == 0,
          "a sensor's state mapped: a sensor there is not, not 200, nothing run");
    return Harness_Finish("unit.rule_action");
}
