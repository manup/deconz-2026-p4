/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_groups: /groups as legacy's groupToMap writes it, for a room and legacy's All
   group kept: its action at legacy's defaults, a room's class, its lights by the groups they
   list, its state, its etag; every group by its id but the All group, which is /groups/0; a
   light's config.groups, the All group as "0"; the paths of /groups. */

#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "rest_groups.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"

static Model s_model;
static RuleActionWrite s_action;    /* a call's write, its answers */
static char s_json[8192];

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static void testModel(void)
{
    ModelRestIds lights;
    ModelRestIds sensors;
    ModelGroup group;
    ModelSink sink;

    sink.event = testNoEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    Dc_memset(&group, 0, sizeof(group));
    group.address = 5;
    (void)DC_TEXT_SET(group.name, DC_STR("Kitchen"));
    (void)DC_TEXT_SET(group.type, DC_STR("Room"));
    (void)DC_TEXT_SET(group.className, DC_STR("Kitchen"));
    (void)DC_TEXT_SET(group.deviceMembership, DC_STR("12,14"));
    Model_RestoreGroups(&s_model, &group, 1);
    Dc_memset(&group, 0, sizeof(group));
    group.address = 0xfff0;
    (void)DC_TEXT_SET(group.name, DC_STR("All"));
    (void)DC_TEXT_SET(group.type, DC_STR("LightGroup"));
    Model_RestoreGroups(&s_model, &group, 1);
    Dc_memset(&group, 0, sizeof(group));
    group.address = 7;
    group.isDeleted = 1;
    (void)DC_TEXT_SET(group.name, DC_STR("Gone"));
    Model_RestoreGroups(&s_model, &group, 1);
    s_model.groups.allAddress = 0xfff0;

    ModelRestIds_Init(&lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    (void)ModelRestIds_Keep(&lights, 0x000B57FFFE265680u, 1, 0, 0, 3, DC_STR("Desk"));
    ModelRestIds_SetGroupsText(&lights, 3, DC_STR("5,65520"));
    (void)ModelRestIds_Keep(&lights, 0x000B57FFFE265681u, 1, 0, 0, 4, DC_STR("Hall"));
    ModelRestIds_SetGroupsText(&lights, 4, DC_STR("65520"));
    Model_RestoreRestIds(&s_model, &lights, &sensors);
}

static int testWrite(int which, uint16_t id)
{
    JsonWrite out;
    DcStr text;
    int isFound = 1;

    JsonWrite_Init(&out, s_json, sizeof(s_json));

    if (which == 0)
        isFound = RestGroups_Group(&s_model, id, &out);
    else if (which == 1)
        RestGroups_List(&s_model, &out);
    else
        RestGroups_OfLight(&s_model, id, &out);

    return isFound && JsonWrite_Finish(&out, &text) == DC_OK;
}

static RestAnswer s_answer;

static void testGroups(void)
{
    DcStr text;
    static const char before[] =
        "{\"action\":{\"alert\":\"none\",\"bri\":127,\"colormode\":\"hs\",\"ct\":0,\"effect\":\"none\",\"hue\":0,"
        "\"on\":false,\"sat\":127,\"scene\":\"\",\"xy\":[0,0]},\"class\":\"Kitchen\",\"devicemembership\":[\"12\","
        "\"14\"],\"etag\":\"";
    static const char after[] =
        "\",\"id\":\"5\",\"lights\":[\"3\"],\"name\":\"Kitchen\",\"scenes\":[],\"state\":{\"all_on\":false,"
        "\"any_on\":false},\"type\":\"Room\"}";
    size_t length = sizeof(before) - 1;

    CHECK(testWrite(0, 5) && strncmp(s_json, before, length) == 0 && strcmp(s_json + length + 32, after) == 0,
          "GET /groups/<id>: legacy's action defaults, a room's class, its device membership, its lights, its state");
    CHECK(testWrite(0, 0) && strstr(s_json, "\"id\":\"65520\"") && strstr(s_json, "\"lights\":[\"3\",\"4\"]") &&
              strstr(s_json, "\"name\":\"All\"") && !strstr(s_json, "\"class\""),
          "/groups/0: legacy's All group, its id its address, every light that lists it; no class of no room");
    CHECK(!testWrite(0, 7) && !testWrite(0, 9), "a deleted group, and an id no group has");
    CHECK(testWrite(1, 0) && strncmp(s_json, "{\"5\":{\"action\":", 15) == 0 && !strstr(s_json, "\"65520\":") &&
              !strstr(s_json, "Gone"),
          "GET /groups: every group by its id but the All group and the deleted");
    CHECK(testWrite(2, 3) && strcmp(s_json, "[\"5\",\"0\"]") == 0, "a light's config.groups, the All group as 0");

    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    CHECK(RestGroups_Event(&s_model, 5, &s_answer.json) && JsonWrite_Finish(&s_answer.json, &text) == DC_OK &&
              strcmp(s_json, "{\"e\":\"changed\",\"id\":\"5\",\"r\":\"groups\",\"state\":{\"all_on\":false,"
                             "\"any_on\":false},\"t\":\"event\"}") == 0,
          "a group's changed event: its state, any_on and all_on");
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    CHECK(!RestGroups_Event(&s_model, 7, &s_answer.json), "none of a deleted group");
}

/* the writer: the model's groups set directly, a light's groups its entry's */
static ModelRestId *testLight(uint16_t id)
{
    uint32_t i;

    for (i = 0; i < s_model.lights.count; i++)
    {
        if (s_model.lights.entries[i].id == id)
            return &s_model.lights.entries[i];
    }

    return 0;
}

static uint16_t testMake(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    ModelGroup group;

    (void)context;
    Dc_memset(&group, 0, sizeof(group));
    group.address = ModelGroups_FreeAddress(&s_model.groups);
    (void)DC_TEXT_SET(group.name, name);
    (void)DC_TEXT_SET(group.type, type);
    (void)DC_TEXT_SET(group.className, className);
    (void)DC_TEXT_SET(group.uniqueId, uniqueId);
    if (!ModelGroups_Add(&s_model.groups, &group))
        return 0;

    return group.address;
}

static int testSetText(void *context, uint16_t address, ModelGroupField field, DcStr text)
{
    (void)context;
    return ModelGroups_SetText(&s_model.groups, address, field, text);
}

static int testSetHidden(void *context, uint16_t address, int isHidden)
{
    (void)context;
    ModelGroups_ByAddress(&s_model.groups, address)->isHidden = (uint8_t)isHidden;
    return 1;
}

static int s_isFull;                /* the writer's lights at their groups' limit */

static int testAddLight(void *context, uint16_t lightId, uint16_t address)
{
    ModelRestId *light = testLight(lightId);

    (void)context;

    if (s_isFull || light->groupCount == MODEL_REST_GROUPS_MAX)
        return 0;

    if (!ModelRestId_HasGroup(light, address))
        light->groups[light->groupCount++] = address;

    return 1;
}

static int testRemoveLight(void *context, uint16_t lightId, uint16_t address)
{
    ModelRestId *light = testLight(lightId);
    uint32_t i;

    (void)context;

    for (i = 0; i < light->groupCount; i++)
    {
        if (light->groups[i] == address)
        {
            light->groups[i] = light->groups[--light->groupCount];
            return 1;
        }
    }

    return 0;
}

static int s_isRemoveBusy;          /* the writer's delete refused */

static DcStatus testRemove(void *context, uint16_t address)
{
    (void)context;

    if (s_isRemoveBusy)
        return DC_ERR_NO_SPACE;

    ModelGroups_ByAddress(&s_model.groups, address)->isDeleted = 1;
    return DC_OK;
}

/* the commands the action groupcast, as names and their first parameter */
static char s_acted[64];
static uint32_t s_actedMs;

static int s_isActBusy;                 /* the groupcast refused */

static DeviceRefusal testAct(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                             uint32_t transitionMs, const ModelGroupAction *action)
{
    U_SStream ss;
    uint32_t i;

    (void)context;
    U_sstream_init(&ss, s_acted, sizeof(s_acted));

    for (i = 0; i < count; i++)
    {
        if (i > 0)
            U_sstream_put_char(&ss, ' ');

        U_sstream_put_str(&ss, commands[i].name);

        if (commands[i].paramCount > 0)
        {
            U_sstream_put_char(&ss, '=');
            U_sstream_put_longlong(&ss, (long long)commands[i].params[0].value.number);
        }
    }

    if (s_isActBusy)
        return DEVICE_REFUSED_FULL;

    s_actedMs = transitionMs;
    ModelGroups_ByAddress(&s_model.groups, address)->action = *action;
    return DEVICE_REFUSED_NONE;
}

/* the writer's scenes: kept in the model directly, what was asked noted */
static char s_sceneAsked[32];

static uint8_t testSceneMake(void *context, uint16_t address, uint8_t id, DcStr name)
{
    ModelScene *scene;

    (void)context;

    if (id == 0)
        id = ModelScenes_FreeId(&s_model.scenes, address);

    scene = ModelScenes_Add(&s_model.scenes, address, id);

    if (!scene)
        return 0;

    if (name.length == 0)
        name = DC_STR("Scene");

    (void)DC_TEXT_SET(scene->name, name);
    scene->lightCount = 1;
    scene->lights[0].lightId = 3;
    scene->lights[0].on = 1;
    scene->lights[0].bri = 200;
    Dc_memcpy(scene->lights[0].colormode, "ct", 3);
    scene->lights[0].ct = 300;
    scene->lights[0].tt = 10;
    return id;
}

static int testSceneStore(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    U_SStream ss;

    (void)context;
    (void)address;
    U_sstream_init(&ss, s_sceneAsked, sizeof(s_sceneAsked));
    U_sstream_put_str(&ss, "store ");
    U_sstream_put_ulonglong(&ss, id);

    if (hasTt)
    {
        U_sstream_put_str(&ss, " tt ");
        U_sstream_put_ulonglong(&ss, tt);
    }

    return 1;
}

static int testSceneRecall(void *context, uint16_t address, uint8_t id)
{
    U_SStream ss;

    (void)context;
    U_sstream_init(&ss, s_sceneAsked, sizeof(s_sceneAsked));
    U_sstream_put_str(&ss, "recall ");
    U_sstream_put_ulonglong(&ss, id);
    ModelGroups_ByAddress(&s_model.groups, address)->action.hasScene = 1;
    ModelGroups_ByAddress(&s_model.groups, address)->action.scene = id;
    return 1;
}

static int testSceneName(void *context, uint16_t address, uint8_t id, DcStr name)
{
    (void)context;
    return DC_TEXT_SET(ModelScenes_Find(&s_model.scenes, address, id)->name, name) == DC_OK;
}

static int testSceneDelete(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    ModelScenes_Find(&s_model.scenes, address, id)->isDeleted = 1;
    return 1;
}

static const RuleActionSink s_writer = { .makeGroup = testMake,
                                         .setGroupText = testSetText,
                                         .setGroupHidden = testSetHidden,
                                         .addLight = testAddLight,
                                         .removeLight = testRemoveLight,
                                         .deleteGroup = testRemove,
                                         .actGroup = testAct,
                                         .makeScene = testSceneMake,
                                         .storeScene = testSceneStore,
                                         .recallScene = testSceneRecall,
                                         .nameScene = testSceneName,
                                         .deleteScene = testSceneDelete };

/* a scene call on group 5: 0 the list, 1 one, 2 make, 3 set (path), as the router names it */
static int testScene(int which, const char *path, HttpMethod method, const char *body, uint16_t status,
                     const char *expected)
{
    RestGroupsRoute route;
    RestRoute parsed;
    DcStr text;
    int isFound = 1;

    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));
    RestRoute_Parse(DcStr_Bounded(path, 128), method, &parsed);
    RestGroups_Route(&parsed, method, &route);

    if (which == 0)
        isFound = RestGroups_Scenes(&s_model, route.id, &s_answer.json);
    else if (which == 1)
        isFound = RestGroups_Scene(&s_model, route.id, route.scene, &s_answer.json);
    else if (which == 2)
        isFound = RestGroups_SceneCreate(&s_action, &s_model, route.id, body, (uint32_t)strlen(body), &s_writer,
                                         &s_answer);
    else
        isFound = RestGroups_SceneSet(&s_action, &s_model, &route, method, body, (uint32_t)strlen(body), &s_writer,
                                      &s_answer);

    if (which < 2)
        s_answer.status = 200;

    return isFound && s_answer.status == status && JsonWrite_Finish(&s_answer.json, &text) == DC_OK &&
           (!expected || strcmp(s_json, expected) == 0);
}

static void testScenes(void)
{
    CHECK(testScene(0, "/api/KEY/groups/5/scenes", HTTP_METHOD_GET, "", 200, "{}"), "no scenes: {}");
    CHECK(testScene(2, "/api/KEY/groups/5/scenes", HTTP_METHOD_POST, "{\"name\": \" Evening \"}", 200,
                    "[{\"success\":{\"id\":\"1\"}}]") &&
              Dc_streq(DC_TEXT_GET(ModelScenes_Find(&s_model.scenes, 5, 1)->name).text, "Evening"),
          "POST …/scenes: made at the lowest id, its name trimmed");
    CHECK(testScene(2, "/api/KEY/groups/5/scenes", HTTP_METHOD_POST, "{\"name\": \"Evening\"}", 400,
                    "[{\"error\":{\"address\":\"/groups/5/scenes\",\"description\":\"resource, "
                    "/groups/5/scenes/Evening, already exists\",\"type\":100}}]"),
          "a name the group has: already exists");
    CHECK(testScene(2, "/api/KEY/groups/5/scenes", HTTP_METHOD_POST, "{\"id\": 10}", 200,
                    "[{\"success\":{\"id\":\"10\"}}]") &&
              testScene(2, "/api/KEY/groups/5/scenes", HTTP_METHOD_POST, "{\"id\": 2}", 200,
                        "[{\"success\":{\"id\":\"2\"}}]"),
          "at the ids asked");
    CHECK(testScene(0, "/api/KEY/groups/5/scenes", HTTP_METHOD_GET, "", 200, 0) &&
              strstr(s_json, "{\"1\":{\"lights\":[\"3\"],\"name\":\"Evening\",\"transitiontime\":10},\"10\":") ==
                  s_json &&
              strstr(s_json, "},\"2\":{"),
          "GET …/scenes: by id in the order of their text, as legacy's map");
    CHECK(testScene(1, "/api/KEY/groups/5/scenes/1", HTTP_METHOD_GET, "", 200,
                    "{\"lights\":[{\"bri\":200,\"id\":\"3\",\"on\":true,\"transitiontime\":10}],\"name\":"
                    "\"Evening\",\"state\":0}"),
          "GET …/scenes/<sid>: each light's state, no colour of a light without one");
    CHECK(testWrite(0, 5) && strstr(s_json, "\"scenes\":[{\"id\":\"1\",\"lightcount\":1,\"name\":\"Evening\","
                                           "\"transitiontime\":10},{\"id\":\"2\""),
          "the group's scenes: id, lightcount, name, transitiontime");
    CHECK(testScene(3, "/api/KEY/groups/5/scenes/1/store", HTTP_METHOD_PUT, "{\"transitiontime\": 30}", 200,
                    "[{\"success\":{\"id\":\"1\"}}]") &&
              strcmp(s_sceneAsked, "store 1 tt 30") == 0,
          "PUT …/store: stored again at its transition time");
    CHECK(testScene(3, "/api/KEY/groups/5/scenes/next/recall", HTTP_METHOD_PUT, "", 200,
                    "[{\"success\":{\"id\":\"1\"}}]") &&
              testScene(3, "/api/KEY/groups/5/scenes/next/recall", HTTP_METHOD_PUT, "", 200,
                        "[{\"success\":{\"id\":\"2\"}}]") &&
              strcmp(s_sceneAsked, "recall 2") == 0 &&
              testScene(3, "/api/KEY/groups/5/scenes/prev/recall", HTTP_METHOD_PUT, "", 200,
                        "[{\"success\":{\"id\":\"1\"}}]") &&
              strcmp(s_sceneAsked, "recall 1") == 0 && testWrite(0, 5) && strstr(s_json, "\"scene\":\"1\""),
          "PUT …/recall next and prev: the first, then on from the last recalled; the group's action.scene");
    CHECK(testScene(3, "/api/KEY/groups/5/scenes/1", HTTP_METHOD_PUT, "{\"name\": \"Night\"}", 200,
                    "[{\"success\":{\"/groups/5/scenes/1/name\":\"Night\"}}]"),
          "PUT …/scenes/<sid>: its name");
    CHECK(testScene(3, "/api/KEY/groups/5/scenes/2", HTTP_METHOD_DELETE, "", 200,
                    "[{\"success\":{\"id\":\"2\"}}]") &&
              !testScene(1, "/api/KEY/groups/5/scenes/2", HTTP_METHOD_GET, "", 200, 0),
          "DELETE …/scenes/<sid>: gone");
    CHECK(!testScene(3, "/api/KEY/groups/5/scenes/77/recall", HTTP_METHOD_PUT, "", 200, 0),
          "a scene there is not: not available");
}

static int testCall(int which, uint16_t id, const char *body, uint16_t status, const char *expected)
{
    DcStr text;
    int isFound = 1;

    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_json, sizeof(s_json));

    if (which == 0)
        RestGroups_Create(&s_action, &s_model, body, (uint32_t)strlen(body), &s_writer, &s_answer);
    else if (which == 1)
        isFound = RestGroups_Set(&s_action, &s_model, id, body, (uint32_t)strlen(body), &s_writer, &s_answer);
    else if (which == 2)
        isFound = RestGroups_Delete(&s_action, &s_model, id, &s_writer, &s_answer);
    else
        isFound = RestGroups_Act(&s_action, &s_model, id, body, (uint32_t)strlen(body), &s_writer, &s_answer);

    return isFound && s_answer.status == status && JsonWrite_Finish(&s_answer.json, &text) == DC_OK &&
           (!expected || strcmp(s_json, expected) == 0);
}

/* a lights list of 60 of the same known light, written over 400 octets, its success the list whole
   as written; 40 unknown ones, each its error, none removed */
static void testLongLights(void)
{
    static char body[1024];
    static char expected[2048];
    static char list[1024];
    uint32_t used = 0;
    uint32_t i;
    const char *at;
    uint32_t errors = 0;

    used = (uint32_t)snprintf(list, sizeof(list), "\"3\"");

    for (i = 1; i < 60; i++)
        used += (uint32_t)snprintf(list + used, sizeof(list) - used, ",      \"3\"");

    snprintf(body, sizeof(body), "{\"lights\":[%s]}", list);
    snprintf(expected, sizeof(expected), "[{\"success\":{\"/groups/1/lights\":[%s]}}]", list);
    CHECK(testCall(1, 1, body, 200, expected), "a list of 60 lights over 400 octets: its success the list whole as written");

    used = (uint32_t)snprintf(list, sizeof(list), "\"100\"");

    for (i = 1; i < 40; i++)
        used += (uint32_t)snprintf(list + used, sizeof(list) - used, ",\"%u\"", 100 + i);

    snprintf(body, sizeof(body), "{\"lights\":[%s]}", list);
    CHECK(testCall(1, 1, body, 200, 0) && !strstr(s_json, "success"), "40 lights not known: no success");

    for (at = strstr(s_json, "could not be added"); at; at = strstr(at + 1, "could not be added"))
        errors++;

    CHECK(errors == 40 && testLight(3)->groupCount > 0, "each its error, none removed");
}

static void testWrites(void)
{
    CHECK(testCall(0, 0, "{\"name\": \"Living\", \"type\": \"Room\", \"class\": \"Living room\"}", 200,
                   "[{\"success\":{\"id\":\"1\"}}]") &&
              DcStr_EqualText(DC_TEXT_GET(ModelGroups_ByAddress(&s_model.groups, 1)->className), "Living room"),
          "POST /groups: a room at the lowest address no group holds, its class");
    CHECK(testCall(0, 0, "{\"type\": \"Room\"}", 400, "[{\"error\":{\"address\":\"/groups\",\"description\":"
                                                      "\"missing parameters in body\",\"type\":5}}]"),
          "no name: missing parameters");
    CHECK(testCall(0, 0, "{\"name\": \"x\", \"type\": \"Zone\"}", 400,
                   "[{\"error\":{\"address\":\"/groups\",\"description\":\"invalid value, Zone, for parameter, "
                   "type\",\"type\":7}}]"),
          "a type legacy has not: invalid value");
    CHECK(testCall(1, 1, "{\"name\": \" Lounge \", \"hidden\": true, \"lights\": [\"3\", \"9\"]}", 200,
                   "[{\"success\":{\"/groups/1/name\":\"Lounge\"}},{\"success\":{\"/groups/1/hidden\":true}},"
                   "{\"error\":{\"address\":\"/groups/1/lights\",\"description\":\" device, 9, could not be added "
                   "to group. Device does not exist.\",\"type\":7}}]") &&
              ModelGroups_ByAddress(&s_model.groups, 1)->isHidden && testLight(3)->groupCount == 3,
          "PUT /groups/<id>: its name, hidden; a light not known its error and no success of lights, the known one added");
    CHECK(testCall(1, 1, "{\"lights\": [3]}", 400, "[]"), "a light not named by a text: 400, nothing told");
    s_isFull = 1;
    CHECK(testCall(1, 1, "{\"lights\": [\"3\"]}", 200,
                   "[{\"error\":{\"address\":\"/groups/1/lights/3\",\"description\":\" Could not add Desk to "
                   "group. Group capacity of the device is reached.\",\"type\":302}},{\"success\":{"
                   "\"/groups/1/lights\":[\"3\"]}}]"),
          "a light at its groups' limit: 302, the success told all the same, as legacy");
    s_isFull = 0;
    testLongLights();
    CHECK(testCall(1, 1, "{\"lights\": []}", 200, "[{\"success\":{\"/groups/1/lights\":[]}}]") &&
              testLight(3)->groupCount == 2,
          "its lights none: the light it had removed");
    CHECK(testCall(1, 5, "{\"name\": 5}", 400,
                   "[{\"error\":{\"address\":\"/groups/5\",\"description\":\"invalid value, 5, for parameter, "
                   "/groups/5/name\",\"type\":7}}]"),
          "a name of no text: invalid value, alone");
    CHECK(testCall(1, 5, "{\"hidden\": 1}", 400,
                   "[{\"error\":{\"address\":\"/groups/5\",\"description\":\"invalid value for parameter, "
                   "/groups/5/hidden\",\"type\":7}}]"),
          "hidden not a bool: invalid value");
    CHECK(testCall(3, 1, "{\"on\": true, \"bri\": 255, \"transitiontime\": 10}", 200,
                   "[{\"success\":{\"/groups/1/action/on\":true}},{\"success\":{\"/groups/1/action/bri\":254}},"
                   "{\"success\":{\"/groups/1/action/transitiontime\":10}}]") &&
              strcmp(s_acted, "bri=254") == 0 && s_actedMs == 1400 &&
              ModelGroups_ByAddress(&s_model.groups, 1)->action.bri == 254 &&
              ModelGroups_ByAddress(&s_model.groups, 1)->action.on == 1,
          "PUT …/action: bri with on one Move to Level with On/Off, legacy's 255 as 254; its action kept");
    CHECK(testCall(3, 1, "{\"on\": false, \"ct\": 300}", 200, 0) && strcmp(s_acted, "ct=300 off") == 0 &&
              Dc_streq(ModelGroups_ByAddress(&s_model.groups, 1)->action.colormode, "ct"),
          "ct then off, in /lights' order");
    CHECK(testCall(3, 1, "{\"toggle\": true}", 200, "[{\"success\":{\"/groups/1/action/on\":true}}]") &&
              strcmp(s_acted, "on") == 0,
          "toggle: on, none of its lights on");
    CHECK(testCall(3, 1, "{\"hue\": 300}", 400, 0) && strstr(s_json, "parameter, hue, not available") &&
              strstr(s_json, "\"type\":6"),
          "a key not served: not available, nothing sent");
    CHECK(testCall(3, 1, "{\"bri\": 256}", 400, 0) && strstr(s_json, "invalid value, 256, for parameter, bri"),
          "bri past 255: invalid value");
    CHECK(testCall(3, 1, "{\"transitiontime\": 4}", 400,
                   "[{\"error\":{\"address\":\"/groups/1/action\",\"description\":\"missing parameter to set "
                   "group action\",\"type\":5}}]"),
          "transitiontime alone: missing parameter");
    CHECK(testCall(3, 1, "{\"on\": ", 400,
                   "[{\"error\":{\"address\":\"/groups/1/action\",\"description\":\"body contains invalid "
                   "JSON\",\"type\":2}}]"),
          "no JSON: invalid JSON");
    CHECK(testCall(3, 1, "{\"on\": 1}", 400,
                   "[{\"error\":{\"address\":\"/groups/1/action/on\",\"description\":\"invalid value, 1, for "
                   "parameter, on\",\"type\":7}}]"),
          "on of no bool: invalid value");
    s_isActBusy = 1;
    CHECK(testCall(3, 1, "{\"on\": true}", 503,
                   "[{\"error\":{\"address\":\"/groups/1/action\",\"description\":\"Internal error, 951\","
                   "\"type\":901}}]"),
          "the groupcast refused: 503, bridge busy");
    s_isActBusy = 0;
    CHECK(!RestGroups_Act(&s_action, &s_model, 0, "{\"on\": true}", 12, &s_writer, &s_answer),
          "legacy's All group: not switched unless it is kept");
    s_model.groups.isAllKept = 1;
    CHECK(testCall(3, 0, "{\"on\": true}", 200, "[{\"success\":{\"/groups/0/action/on\":true}}]"),
          "kept (--all-group): /groups/0 switched");
    s_model.groups.isAllKept = 0;
    s_isRemoveBusy = 1;
    CHECK(testCall(2, 1, 0, 503, "[{\"error\":{\"address\":\"/groups\",\"description\":\"Internal error, 951\","
                                 "\"type\":901}}]") && ModelGroups_ById(&s_model.groups, 1),
          "a delete the core refuses: p4's busy, legacy's internal error of a command not taken, the group kept");
    s_isRemoveBusy = 0;
    CHECK(testCall(2, 1, 0, 200, "[{\"success\":{\"id\":\"1\"}}]") && !ModelGroups_ById(&s_model.groups, 1),
          "DELETE /groups/<id>: gone");
    CHECK(!RestGroups_Delete(&s_action, &s_model, 0, &s_writer, &s_answer), "legacy's All group is not deleted");
}

static void testRoute(const char *path, HttpMethod method, RestGroupsKind kind, int hasId, uint16_t id,
                      int isMethodKnown)
{
    RestRoute route;
    RestGroupsRoute groups;

    RestRoute_Parse(DcStr_Bounded(path, 64), method, &route);
    RestGroups_Route(&route, method, &groups);
    CHECK(groups.kind == kind && groups.hasId == hasId && groups.id == id && groups.isMethodKnown == isMethodKnown,
          path);
}

static void testRoutes(void)
{
    testRoute("/api/KEY/groups", HTTP_METHOD_GET, REST_GROUPS_LIST, 0, 0, 1);
    testRoute("/api/KEY/groups/5", HTTP_METHOD_GET, REST_GROUPS_GROUP, 1, 5, 1);
    testRoute("/api/KEY/groups/0", HTTP_METHOD_GET, REST_GROUPS_GROUP, 1, 0, 1);
    testRoute("/api/KEY/groups/05", HTTP_METHOD_GET, REST_GROUPS_GROUP, 0, 0, 1);
    testRoute("/api/KEY/groups", HTTP_METHOD_POST, REST_GROUPS_LIST, 0, 0, 1);
    testRoute("/api/KEY/groups/5", HTTP_METHOD_DELETE, REST_GROUPS_GROUP, 1, 5, 1);
    testRoute("/api/KEY/groups/5/action", HTTP_METHOD_PUT, REST_GROUPS_ACTION, 1, 5, 1);
    testRoute("/api/KEY/groups/5/action", HTTP_METHOD_GET, REST_GROUPS_ACTION, 1, 5, 0);
}

int main(void)
{
    testModel();
    testGroups();
    testScenes();
    testWrites();
    testRoutes();
    return Harness_Finish("unit.rest_groups");
}
