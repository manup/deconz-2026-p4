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
   not; a sensor by its uniqueid found at its REST id. */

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

/* 1 when ApiState_Find finds what path names, of the GET's route */
static int testFound(const ApiState *state, const char *path)
{
    ApiStateFound found;
    ApiPath parsed;
    ApiRoute route;

    (void)ApiPath_Parse(DcStr_Bounded(path, 128), &parsed);
    ApiRoute_Of(&parsed, HTTP_METHOD_GET, &route);
    return ApiState_Find(state, &route, &found);
}

/* the REST id ApiState_Find finds for path, 0 for none */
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
          "a group and its scenes; a group there is not, and the All group while --all-group is off");
    CHECK(testFound(&state, "/groups/3/scenes/1") && !testFound(&state, "/groups/3/scenes/2") &&
              !testFound(&state, "/groups/9/scenes/1") && !testFound(&state, "/groups/3/scenes/next"),
          "a scene there; one not, one of a group not there, and next, which names one only for a recall");
    CHECK(testFound(&state, "/rules/1") && !testFound(&state, "/rules/99"), "a rule there, and one not");
    CHECK(testFound(&state, "/schedules/1") && !testFound(&state, "/schedules/2"),
          "a schedule there, and one deleted");
    CHECK(testFound(&state, "/resourcelinks") && testFound(&state, "/resourcelinks/1") &&
              !testFound(&state, "/resourcelinks/2") && !testFound(&state, "/resourcelinks/01"),
          "a resource link there; one deleted, and an id of a leading zero, which no link has");
    return Harness_Finish("unit.api_state");
}
