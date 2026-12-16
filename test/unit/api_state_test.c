/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/api_state/api_state: the object a GET's route names found, of each route's kind, there and
   not; a sensor by its uniqueid found at its REST id; a rule condition's items and ids. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "api_state.h"

#define TEST_NOW 1795764000

static Model s_model;
static Rules s_rules;
static Schedules s_schedules;

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static int testFound(const ApiState *state, const char *path)
{
    ApiStateFound found;
    ApiPath parsed;
    ApiRoute route;

    (void)ApiPath_Parse(DcStr_Bounded(path, 128), &parsed);
    ApiRoute_Of(&parsed, HTTP_METHOD_GET, &route);
    return ApiState_Find(state, &route, &found);
}

static uint16_t testFoundId(const ApiState *state, const char *path)
{
    ApiStateFound found;
    ApiPath parsed;
    ApiRoute route;

    (void)ApiPath_Parse(DcStr_Bounded(path, 128), &parsed);
    ApiRoute_Of(&parsed, HTTP_METHOD_GET, &route);

    if (!ApiState_Find(state, &route, &found))
        return 0;

    return found.id;
}

/* group 3 and its scene 1, rule 1, schedule 1 and schedule 2 deleted, resource link 1 and link 2
   deleted */
static void testInit(void)
{
    static const char conditions[] = "[{\"address\":\"/sensors/7/state/flag\",\"operator\":\"dx\"}]";
    static const char actions[] = "[{\"address\":\"/lights/1/state\",\"body\":{\"on\":true},\"method\":\"PUT\"}]";
    static const char timer[] = "{\"name\": \"Timer\", \"command\": {\"address\": \"/groups/3/action\", \"method\": "
                                "\"PUT\", \"body\": {\"on\": true}}, \"localtime\": \"PT00:00:05\"}";
    ModelSink sink;
    ModelGroup group;
    RuleSink rules;
    ScheduleSink schedules;
    ScheduleFault fault;
    ModelResourceLinkInput link;
    ModelResourceLinkRefusal refusal;

    sink.event = testNoEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    Dc_memset(&group, 0, sizeof(group));
    group.address = 3;
    Model_RestoreGroups(&s_model, &group, 1);
    (void)ModelScenes_Add(&s_model.scenes, 3, 1);

    Dc_memset(&rules, 0, sizeof(rules));
    Rules_Init(&s_rules, &rules);
    (void)Rules_Restore(&s_rules, 1, DC_STR("Kept"), DC_STR(""), DC_STR("enabled"), 0, 0,
                        DcStr_Bounded(conditions, sizeof(conditions)), DcStr_Bounded(actions, sizeof(actions)));

    Dc_memset(&schedules, 0, sizeof(schedules));
    Schedules_Init(&s_schedules, &schedules);
    (void)Schedules_Make(&s_schedules, DC_STR(timer), TEST_NOW, &fault);
    (void)Schedules_Make(&s_schedules, DC_STR(timer), TEST_NOW, &fault);
    (void)Schedules_Delete(&s_schedules, 2);

    Dc_memset(&link, 0, sizeof(link));
    link.name = DC_STR("\"n\"");
    (void)ModelResourceLinks_Make(&s_model.resourceLinks, &link, DC_STR("KEY"), &refusal);
    (void)ModelResourceLinks_Make(&s_model.resourceLinks, &link, DC_STR("KEY"), &refusal);
    (void)ModelResourceLinks_Delete(&s_model.resourceLinks, 2);
}

/* A rule condition's items and ids: of a virtual sensor, a device's sensor of its uniqueid, a
   group's state. */
static void testRuleLookups(const ApiState *state, uint16_t sensor)
{
    RuleItemRef ref;
    RuleItem item;

    CHECK(ApiState_RuleIdOf(state, RULE_RESOURCE_SENSOR, "00:11:22:33:44:55:66:77-01") == sensor,
          "a virtual sensor's uniqueid gives its id");
    (void)ModelRestIds_Load(&s_model.sensors, 0x00158D00010FFD66u, 1, 1, 0x0402, 7, DC_STR("Temperature"));
    CHECK(ApiState_RuleIdOf(state, RULE_RESOURCE_SENSOR, "00:15:8d:00:01:0f:fd:66-01-0402") == 7,
          "a device sensor's uniqueid gives its id from the sensors id table");
    CHECK(ApiState_RuleIdOf(state, RULE_RESOURCE_LIGHT, "00:15:8d:00:01:0f:fd:66-01-0402") == 0,
          "the same uniqueid gives no light");

    Dc_memset(&ref, 0, sizeof(ref));
    ref.resource = RULE_RESOURCE_SENSOR;
    ref.id = sensor;
    Dc_memcpy(ref.name, "state/flag", 11);
    CHECK(ApiState_RuleItem(state, &ref, &item) == 1 && !item.hasItem,
          "a virtual sensor without the item: found, hasItem 0");
    ref.id = 99;
    CHECK(ApiState_RuleItem(state, &ref, &item) == 0, "a sensor id no sensor has: 0");
    Dc_memset(&ref, 0, sizeof(ref));
    ref.resource = RULE_RESOURCE_GROUP;
    ref.id = 3;
    Dc_memcpy(ref.name, "state/any_on", 13);
    CHECK(ApiState_RuleItem(state, &ref, &item) == 1 && item.hasItem && item.isSet && item.number == 0,
          "group 3's state/any_on, 0 without lights");
    Dc_memcpy(ref.name, "state/all_on", 13);
    CHECK(ApiState_RuleItem(state, &ref, &item) == 1 && item.hasItem && item.number == 0,
          "group 3's state/all_on, 0 without lights");
    s_model.groups.allAddress = 3;
    ref.id = 0;
    CHECK(ApiState_RuleItem(state, &ref, &item) == 1 && item.hasItem, "group id 0 reads the All group, here address 3");
    s_model.groups.allAddress = 0;
    ref.id = 9;
    CHECK(ApiState_RuleItem(state, &ref, &item) == 0, "a group address no group has: 0");
}

/* a sensor whose config/on is false holds no condition, but one on config/on itself */
static void testSensorOff(const ApiState *state)
{
    static ModelItemDef defs[2];
    ModelVirtualSpec spec;
    ModelValue off;
    RuleItemRef ref;
    RuleItem item;
    uint16_t sensor;

    Dc_memset(&spec, 0, sizeof(spec));
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("CLIPOpenClose"), &spec.type);
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("state/flag"), &defs[0].name);
    ModelItem_Define(&defs[0], defs[0].name, "Bool");
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("config/on"), &defs[1].name);
    ModelItem_Define(&defs[1], defs[1].name, "Bool");
    spec.itemCount = 2;
    spec.items[0].def = Model_DefineItem(&s_model, &defs[0]);
    spec.items[1].def = Model_DefineItem(&s_model, &defs[1]);
    (void)ModelVirtuals_Define(&s_model.virtuals, &spec);
    sensor = Model_AddVirtual(&s_model, spec.type, DC_STR("door-1"), DC_STR("Door"), DC_STR("PHDL00"),
                              DC_STR("Philips"), DC_STR("1.0"));
    Dc_memset(&off, 0, sizeof(off));
    off.kind = MODEL_VALUE_BOOL;
    (void)Model_SetVirtualItem(&s_model, sensor, defs[1].name, &off);
    Dc_memset(&ref, 0, sizeof(ref));
    ref.resource = RULE_RESOURCE_SENSOR;
    ref.id = sensor;
    Dc_memcpy(ref.name, "state/flag", sizeof("state/flag"));
    CHECK(sensor != 0 && ApiState_RuleItem(state, &ref, &item) == 1 && item.hasItem && item.isSensorOff,
          "a CLIP sensor whose config/on is false: its state/flag marked isSensorOff");
    Dc_memset(ref.name, 0, sizeof(ref.name));
    Dc_memcpy(ref.name, "config/on", sizeof("config/on"));
    CHECK(ApiState_RuleItem(state, &ref, &item) == 1 && item.hasItem && !item.isSensorOff,
          "a condition on config/on itself is not marked isSensorOff");
}

int main(void)
{
    const ApiState state = { .model = &s_model, .rules = &s_rules, .schedules = &s_schedules };
    ModelVirtualSpec spec;
    uint16_t sensor;
    char path[32];
    U_SStream ss;

    testInit();
    Dc_memset(&spec, 0, sizeof(spec));
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("CLIPGenericFlag"), &spec.type);
    (void)ModelVirtuals_Define(&s_model.virtuals, &spec);
    sensor = Model_AddVirtual(&s_model, spec.type, DC_STR("00:11:22:33:44:55:66:77-01"), DC_STR("Found"), DC_STR("PHDL00"),
                              DC_STR("Philips"), DC_STR("1.0"));
    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_str(&ss, "/sensors/");
    U_sstream_put_ulonglong(&ss, sensor);
    path[U_sstream_pos(&ss)] = '\0';

    CHECK(Rules_Find(&s_rules, 1) && Schedules_Find(&s_schedules, 1) && !Schedules_Find(&s_schedules, 2),
          "the rule and the schedules made");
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
          "a group and its scenes; a group there is not, and /groups/0 with no All group");
    CHECK(testFound(&state, "/groups/3/scenes/1") && !testFound(&state, "/groups/3/scenes/2") &&
              !testFound(&state, "/groups/9/scenes/1") && !testFound(&state, "/groups/3/scenes/next"),
          "a scene there; one not, one of a group not there, and next, which names one only for a recall");
    CHECK(testFound(&state, "/rules/1") && !testFound(&state, "/rules/99"), "a rule there, and one not");
    CHECK(testFound(&state, "/schedules/1") && !testFound(&state, "/schedules/2"),
          "a schedule there, and one deleted");
    CHECK(testFound(&state, "/resourcelinks") && testFound(&state, "/resourcelinks/1") &&
              !testFound(&state, "/resourcelinks/2") && !testFound(&state, "/resourcelinks/01"),
          "a resource link there; one deleted, and an id of a leading zero, which no link has");
    testRuleLookups(&state, sensor);
    testSensorOff(&state);
    return Harness_Finish("unit.api_state");
}
