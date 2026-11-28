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
   answers as legacy's, a write of no resource the API has legacy's not available, a light there
   is not too. A light's state is unit.model's, on its light with its commands. */

#include <stdlib.h>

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
static uint32_t s_lightCount;
static DeviceRefusal s_groupRefusal;

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static uint32_t testLight(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                          uint32_t count)
{
    (void)ieee;
    (void)resource;
    (void)commands;
    (void)count;
    s_lightCount++;
    return 1;
}

static DeviceRefusal testGroup(uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                               uint32_t transitionMs, const ModelGroupAction *action)
{
    U_SStream ss;
    uint32_t i;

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

static int testRecall(uint16_t address, uint8_t id)
{
    s_recalled = (uint32_t)address << 8 | id;
    return 1;
}

static uint32_t s_searches;
static int64_t s_permitS = -1;
static int64_t s_unlockS = -1;
static DcStatus s_permitStatus;

static DcStatus testPermitJoin(uint8_t seconds)
{
    s_permitS = seconds;
    return s_permitStatus;
}

static void testUnlock(uint32_t seconds)
{
    s_unlockS = seconds;
}

static DcStatus testSearch(uint8_t seconds)
{
    (void)seconds;
    s_searches++;
    return DC_OK;
}

static const RuleActionSink s_sink = { .requestLight = testLight, .actGroup = testGroup, .recallScene = testRecall,
                                       .search = testSearch, .permitJoin = testPermitJoin, .unlock = testUnlock };
static const RuleActionInputs s_in = { .state = { .model = &s_model }, .sink = &s_sink };

/* method on path with body, routed and carried out as RuleAction_Write takes a write */
static int testWrite(RuleActionWrite *write, const RuleActionInputs *in, HttpMethod method, const char *path,
                     const char *body)
{
    ApiPath parsed;
    ApiRoute route;

    (void)ApiPath_Parse(DcStr_Bounded(path, 128), &parsed);
    ApiRoute_Of(&parsed, method, &route);
    return RuleAction_Write(write, in, &route, method, parsed.key, DcStr_Bounded(body, 8192));
}

/* a GET of address as a schedule's command: 1 when answered 200 */
static int testIsGot(const char *address)
{
    return RuleAction_Run(&s_write, &s_in, DcStr_Bounded(address, 64), DC_STR("GET"), DC_STR(""));
}

/* PUT /config of body: its status, and its answer at index of address, its type or its value */
static int testConfig(const char *body, uint16_t status, uint32_t index, const char *address, uint32_t type,
                      const char *text)
{
    const RuleActionAnswer *answer = &s_write.answers[index];
    DcStr value;

    s_permitS = -1;
    s_unlockS = -1;
    (void)testWrite(&s_write, &s_in, HTTP_METHOD_PUT, "/config", body);
    value = RuleAction_AnswerValue(answer);

    return s_write.status == status && index < s_write.answerCount && Dc_streq(answer->address, address) &&
           answer->type == type && DcStr_EqualText(value, text);
}

/* PUT /config's permitjoin and unlock, each checked in its turn, the first fault alone */
static void testConfigs(void)
{
    CHECK(testConfig("{\"permitjoin\": 60, \"unlock\": 600}", 200, 0, "/config/permitjoin", 0, "60") &&
              s_write.answerCount == 2 && Dc_streq(s_write.answers[1].address, "/config/unlock") &&
              s_permitS == 60 && s_unlockS == 600,
          "permitjoin and unlock: joining opened, the gateway unlocked, a success of each, permitjoin's first");
    CHECK(testConfig("{\"permitjoin\": 255, \"unlock\": 60}", 400, 0, "/config/permitjoin", 7,
                     "invalid value, 255, for parameter, permitjoin") &&
              s_write.answerCount == 1 && s_permitS == -1 && s_unlockS == -1,
          "permitjoin past 254: refused alone, nothing done");
    CHECK(testConfig("{\"unlock\": 601}", 400, 0, "/config/unlock", 7, "invalid value, 601, for parameter, unlock") &&
              s_unlockS == -1,
          "unlock past 600: refused");
    s_permitStatus = DC_ERR_STATE;
    CHECK(testConfig("{\"permitjoin\": 60}", 503, 0, "/config/permitjoin", 951, "the network is not up, or busy"),
          "joining refused by the core: 503");
    s_permitStatus = DC_OK;
    CHECK(testConfig("{\"name\": \"x\"}", 400, 0, "/config", 5, "missing parameters in body") &&
              testConfig("[1]", 400, 0, "/config", 2, "body contains invalid JSON"),
          "neither key, or no object: refused");
}

/* POST /sensors of body: 1 when it searched */
static int testSearched(const char *body)
{
    uint32_t searches = s_searches;

    (void)testWrite(&s_write, &s_in, HTTP_METHOD_POST, "/sensors", body);
    return s_searches == searches + 1 && s_write.status == 200;
}

/* a CLIP sensor's body of more values than the reader's tokens: no search, answered as it cannot
   be read */
static void testLargeBody(void)
{
    static char body[4096];
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, body, sizeof(body));
    U_sstream_put_str(&ss, "{\"name\": \"x\", \"list\": [");

    for (i = 0; i < 400; i++)
        U_sstream_put_str(&ss, "1,");

    U_sstream_put_str(&ss, "1]}");
    CHECK(!testSearched(body) && s_write.status == 400 && s_write.answers[0].type == 2,
          "a body too large to read: invalid JSON, no search");
}

/* the action of address and method: 1 when it is no write of the API's, nothing asked */
static int testIsRun(const char *address, const char *method)
{
    uint32_t lights = s_lightCount;

    s_acted[0] = '\0';
    return !RuleAction_Run(&s_write, &s_in, DcStr_Bounded(address, 64), DcStr_Bounded(method, 8),
                           DC_STR("{\"on\": true}")) &&
           s_lightCount == lights && s_acted[0] == '\0';
}

static int testAct(const char *address, const char *body)
{
    return RuleAction_Run(&s_write, &s_in, DcStr_Bounded(address, 64), DC_STR("PUT"),
                          DcStr_Bounded(body, 128));
}

/* Rules and schedules behind the sink, each one's action run through rule_action as the core runs
   it, so an action that writes rules or schedules runs while they are turned. */
#define TEST_NOW 1795764000

static Rules s_rules;
static Schedules s_schedules;
static RuleActionWrite s_turnWrite;
static const RuleActionSink s_turnSink;     /* defined below, beside its calls */
static const RuleActionInputs s_turnIn = { .state = { .model = &s_model, .rules = &s_rules },
                                           .sink = &s_turnSink };

static int testFlag(void *context, const RuleItemRef *ref, RuleItem *out)
{
    (void)context;
    Dc_memset(out, 0, sizeof(*out));

    if (ref->resource != RULE_RESOURCE_SENSOR || ref->id != 9)
        return 0;

    out->hasItem = 1;
    out->isSet = 1;
    out->number = 1;
    return 1;
}

static int testTurnAct(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    return RuleAction_Run(&s_turnWrite, &s_turnIn, address, method, body);
}


static uint16_t testMakeRule(const RuleInput *input, DcStr owner)
{
    return Rules_Make(&s_rules, input, owner, TEST_NOW);
}

static int testSetRule(uint16_t id, const RuleInput *input)
{
    return Rules_Set(&s_rules, id, input, TEST_NOW);
}

static int testDeleteRule(uint16_t id)
{
    return Rules_Delete(&s_rules, id);
}

static uint16_t testMakeSchedule(DcStr body, ScheduleFault *fault)
{
    return Schedules_Make(&s_schedules, body, TEST_NOW, fault);
}

static int testSetSchedule(uint16_t id, DcStr body, ScheduleSetResult *out)
{
    return Schedules_Set(&s_schedules, id, body, TEST_NOW, out);
}

static int testDeleteSchedule(uint16_t id)
{
    return Schedules_Delete(&s_schedules, id);
}

static const RuleActionSink s_turnSink = { .makeRule = testMakeRule,
                                           .setRule = testSetRule,
                                           .deleteRule = testDeleteRule,
                                           .makeSchedule = testMakeSchedule,
                                           .setSchedule = testSetSchedule,
                                           .deleteSchedule = testDeleteSchedule };

/* a rule on sensor 9's flag made through rule_action, its one action of method at address with body */
static uint16_t testRule(const char *name, const char *method, const char *address, const char *body)
{
    char text[512];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "{\"name\": \"");
    U_sstream_put_str(&ss, name);
    U_sstream_put_str(&ss, "\", \"conditions\": [{\"address\": \"/sensors/9/state/flag\", \"operator\": \"dx\"}], "
                           "\"actions\": [{\"address\": \"");
    U_sstream_put_str(&ss, address);
    U_sstream_put_str(&ss, "\", \"method\": \"");
    U_sstream_put_str(&ss, method);
    U_sstream_put_str(&ss, "\", \"body\": ");
    U_sstream_put_str(&ss, body);
    U_sstream_put_str(&ss, "}]}");
    text[U_sstream_pos(&ss)] = '\0';
    (void)testWrite(&s_turnWrite, &s_turnIn, HTTP_METHOD_POST, "/api/KEY/rules", text);

    if (s_turnWrite.status != 200)
        return 0;

    /* its success's id, "<id>" as text */
    return (uint16_t)strtoul(s_turnWrite.answers[0].text + 1, 0, 10);
}

/* sensor 9's flag set: the rules it triggers fired at the turn */
static void testFire(void)
{
    RuleItemRef ref;

    Dc_memset(&ref, 0, sizeof(ref));
    ref.resource = RULE_RESOURCE_SENSOR;
    ref.id = 9;
    Dc_memcpy(ref.name, "state/flag", 11);
    Rules_OnItem(&s_rules, &ref, 1, 0, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
}

static void testReentry(void)
{
    static const char timer[] = "{\"name\": \"Again\", \"command\": {\"address\": \"/api/KEY/schedules/1\", "
                                "\"method\": \"PUT\", \"body\": {\"localtime\": \"PT00:00:30\"}}, "
                                "\"localtime\": \"PT00:00:05\", \"autodelete\": false}";
    static const char gone[] = "{\"name\": \"Gone\", \"command\": {\"address\": \"/schedules/2\", \"method\": "
                               "\"DELETE\", \"body\": {}}, \"localtime\": \"PT00:00:05\"}";
    static const char maker[] = "{\"name\": \"Maker\", \"command\": {\"address\": \"/api/KEY/rules\", \"method\": "
                                "\"POST\", \"body\": {\"name\": \"Made\", \"conditions\": [{\"address\": "
                                "\"/sensors/9/state/flag\", \"operator\": \"dx\"}], \"actions\": [{\"address\": "
                                "\"/rules/1\", \"method\": \"PUT\", \"body\": {}}]}}, \"localtime\": \"PT00:00:05\"}";
    RuleSink rules;
    ScheduleSink schedules;
    ScheduleFault fault;

    Dc_memset(&rules, 0, sizeof(rules));
    rules.item = testFlag;
    rules.act = testTurnAct;
    Rules_Init(&s_rules, &rules);

    CHECK(testRule("Self", "PUT", "/rules/1", "{\"status\": \"disabled\"}") == 1 &&
              testRule("Other", "PUT", "/rules/3", "{\"status\": \"disabled\"}") == 2 &&
              testRule("Target", "PUT", "/sensors/9/state", "{\"flag\": true}") == 3,
          "three rules on one flag, made through rule_action");
    testFire();
    CHECK(!Rules_Find(&s_rules, 1)->isEnabled && Rules_Find(&s_rules, 1)->timesTriggered == 1 &&
              !Rules_Find(&s_rules, 3)->isEnabled && Rules_Find(&s_rules, 2)->isEnabled,
          "a rule's action disables the rule itself and another while the rules are turned, each counted once");

    CHECK(!testRule("Maker", "POST", "/rules", "{}"),
          "an action of /rules alone refused, as legacy's address of fewer than two parts: a rule makes none");

    Dc_memset(&schedules, 0, sizeof(schedules));
    schedules.act = testTurnAct;
    Schedules_Init(&s_schedules, &schedules);
    CHECK(Schedules_Make(&s_schedules, DC_STR(timer), TEST_NOW, &fault) == 1 &&
              Schedules_Make(&s_schedules, DC_STR(gone), TEST_NOW, &fault) == 2 &&
              Schedules_Make(&s_schedules, DC_STR(maker), TEST_NOW, &fault) == 3,
          "a timer whose command gives it a new time, one whose command deletes it, one that makes a rule");
    Schedules_Turn(&s_schedules, TEST_NOW + 5);
    CHECK(Rules_Find(&s_rules, 4) && Dc_streq(Rules_Find(&s_rules, 4)->name, "Made") &&
              Dc_streq(Rules_Find(&s_rules, 4)->owner, "KEY"),
          "a schedule's command makes a rule, its owner the key in the command's address");
    CHECK(!Schedules_Find(&s_schedules, 2) && Schedules_Find(&s_schedules, 1) &&
              !Schedules_Find(&s_schedules, 1)->isEnabled && Schedules_Find(&s_schedules, 1)->dueS == 0,
          "while turned: the one deleted by its own command gone; the other's new time ended with its run, as a "
          "timer's last run disables it");
}

/* 1 when RuleAction_Found finds what path names, of the GET's route */
static int testFound(const RuleActionState *state, const char *path)
{
    RuleActionObject found;
    ApiPath parsed;
    ApiRoute route;

    (void)ApiPath_Parse(DcStr_Bounded(path, 128), &parsed);
    ApiRoute_Of(&parsed, HTTP_METHOD_GET, &route);
    return RuleAction_Found(state, &route, &found);
}

/* the REST id RuleAction_Found finds for path, 0 for none */
static uint16_t testFoundId(const RuleActionState *state, const char *path)
{
    RuleActionObject found;
    ApiPath parsed;
    ApiRoute route;

    (void)ApiPath_Parse(DcStr_Bounded(path, 128), &parsed);
    ApiRoute_Of(&parsed, HTTP_METHOD_GET, &route);

    if (!RuleAction_Found(state, &route, &found))
        return 0;

    return found.id;
}

/* each route's kind, its object there and not; the rules and schedules testReentry left */
static void testFounds(void)
{
    const RuleActionState state = { .model = &s_model, .rules = &s_rules, .schedules = &s_schedules };
    ModelVirtualSpec spec;
    uint16_t sensor;
    char path[32];
    U_SStream ss;

    Dc_memset(&spec, 0, sizeof(spec));
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("CLIPGenericFlag"), &spec.type);
    (void)ModelVirtuals_Define(&s_model.virtuals, &spec);
    sensor = Model_AddVirtual(&s_model, spec.type, DC_STR("00:11:22:33:44:55:66:77-01"), DC_STR("Found"), DC_STR("PHDL00"),
                              DC_STR("Philips"), DC_STR("1.0"));
    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_str(&ss, "/sensors/");
    U_sstream_put_ulonglong(&ss, sensor);
    path[U_sstream_pos(&ss)] = '\0';

    CHECK(testFound(&state, "/lights") && testFound(&state, "/sensors/new") && testFound(&state, "/config") &&
              testFound(&state, "/rules") && testFound(&state, "/schedules"),
          "a list or the config: found");
    CHECK(!testFound(&state, "/lights/5") && !testFound(&state, "/lights/abc"),
          "a light there is not, and an id that is none: not found");
    CHECK(sensor != 0 && testFound(&state, path) && !testFound(&state, "/sensors/99"),
          "a sensor there, and one not");
    CHECK(testFoundId(&state, "/sensors/00:11:22:33:44:55:66:77-01") == sensor, "a sensor of its uniqueid found at its id");
    CHECK(testFound(&state, "/groups/3") && testFound(&state, "/groups/3/scenes") && !testFound(&state, "/groups/9") &&
              !testFound(&state, "/groups/9/scenes") && !testFound(&state, "/groups/0"),
          "a group and its scenes; a group there is not, and the All group while none is kept");
    CHECK(testFound(&state, "/groups/3/scenes/1") && !testFound(&state, "/groups/3/scenes/2") &&
              !testFound(&state, "/groups/9/scenes/1") && !testFound(&state, "/groups/3/scenes/next"),
          "a scene there; one not, one of a group not there, and next, which names one only for a recall");
    CHECK(testFound(&state, "/rules/1") && !testFound(&state, "/rules/99"), "a rule there, and one not");
    CHECK(testFound(&state, "/schedules/1") && !testFound(&state, "/schedules/2"),
          "a schedule there, and one deleted");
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

    CHECK(testIsRun("/lights/5/state", "PATCH") && testIsRun("/lights/5", "PUT") &&
              testIsRun("/lights/0/state", "PUT") &&
              testIsRun("/lights/05/state", "PUT") && testIsRun("/groups/01/action", "PUT") &&
              testIsRun("/lights/5/state/x", "PUT") && testIsRun("/alarmsystems/1", "PUT") &&
              testIsRun("/api/", "PUT"),
          "any other method, path or resource, or an id of a leading zero as REST's routes refuse it: legacy's not "
          "available, nothing asked");

    CHECK(testAct("/api/KEY/groups/3/action", "{\"on\": true, \"bri\": 100, \"transitiontime\": 5}") &&
              Dc_streq(s_acted, "3 bri") && s_actedMs == 900 && s_actedAction.on && s_actedAction.bri == 100,
          "a group's action: bri, on with it, groupcast; its lights read back after its transition");
    CHECK(s_write.answerCount == 3 && Dc_streq(s_write.answers[0].address, "/groups/3/action/on") &&
              Dc_streq(s_write.answers[0].text, "true") &&
              Dc_streq(s_write.answers[2].address, "/groups/3/action/transitiontime") &&
              Dc_streq(s_write.answers[2].text, "5"),
          "each key's success, in legacy's order");
    CHECK(testAct("//groups//3/action/", "{\"on\": true}") && Dc_streq(s_acted, "3 on"),
          "an address of empty parts: skipped, as legacy's request handler splits a path");
    CHECK(testAct("groups/3/action", "{\"on\": true}") && Dc_streq(s_acted, "3 on"),
          "a schedule's address of no leading slash: run, as legacy's split of it takes it");
    s_groupRefusal = DEVICE_REFUSED_FULL;
    CHECK(!testAct("/groups/3/action", "{\"on\": false}"), "the groupcast refused: not 200, the actions end");
    s_groupRefusal = DEVICE_REFUSED_NONE;
    CHECK(!testAct("/groups/3/action", "{\"hue\": 5}") && s_write.answers[0].type == 6, "a key not served: refused");
    CHECK(!testAct("/groups/9/action", "{\"on\": true}") && !testAct("/groups/0/action", "{\"on\": true}"),
          "no such group, and the All group not kept: none");

    CHECK(RuleAction_Run(&s_write, &s_in, DC_STR("/api/KEY/groups/3"), DC_STR("GET"), DC_STR("")) &&
              RuleAction_Run(&s_write, &s_in, DC_STR("/config"), DC_STR("GET"), DC_STR("")) &&
              !RuleAction_Run(&s_write, &s_in, DC_STR("/groups/9"), DC_STR("GET"), DC_STR("")) &&
              !RuleAction_Run(&s_write, &s_in, DC_STR("/lights/9"), DC_STR("GET"), DC_STR("")),
          "a GET as a schedule's command: 200 of an object there is, nothing changed; else not");
    (void)ModelScenes_Add(&s_model.scenes, 3, 1);
    CHECK(testIsGot("/sensors/new") && testIsGot("/groups/3/scenes") && testIsGot("/groups/3/scenes/1") &&
              !testIsGot("/groups/3/scenes/2") && !testIsGot("/groups/3/action") &&
              !testIsGot("/groups/3/scenes/1/recall") && !testIsGot("/lights/5/x") && !testIsGot("/rules/1/x") &&
              !testIsGot("/config/x"),
          "a GET of each path's shape as legacy's handlers answer it: a path with GET and its object there; a "
          "scene not there, a path without GET, or none, not");
    CHECK(testAct("/api/KEY/groups/3/scenes/1/recall", "{}") && s_recalled == (3u << 8 | 1u) &&
              Dc_streq(s_write.answers[0].text, "\"1\""),
          "a scene recalled through the sink, as Phoscon's switch rules recall one");
    CHECK(testAct("/groups/3/scenes/next/recall", "") && s_recalled == (3u << 8 | 1u), "next among the group's scenes");
    CHECK(!testAct("/groups/3/scenes/9/recall", ""), "a scene there is not: not 200");

    CHECK(!testAct("/lights/7/state", "{\"on\": true}") && s_lightCount == 0,
          "a light there is not: not 200, nothing asked");
    CHECK(!testAct("/api/KEY/sensors/7/state", "{\"flag\": true}"),
          "a sensor's state mapped: a sensor there is not, not 200, nothing run");
    CHECK(testSearched("") && testSearched(" \r\n") && testSearched("{}") && testSearched(" { } ") &&
              testSearched("}{") && testSearched("[1]"),
          "POST /sensors of a body that is no object of a key, JSON or not: legacy's search");
    testLargeBody();
    testConfigs();
    testReentry();
    testFounds();
    return Harness_Finish("unit.rule_action");
}
