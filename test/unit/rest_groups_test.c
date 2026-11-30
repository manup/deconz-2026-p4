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

#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_groups.h"
#include "rest_groups_api.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"

static Model s_model;
static ApiWrite s_action;    /* a call's write, its answers */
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

/* a JSON written by write into s_json: 1 when it is whole */
static int testWritten(JsonWrite *out)
{
    DcStr text;

    return JsonWrite_Finish(out, &text) == DC_OK;
}

/* GET /groups/<id>: 1 when the group is there */
static int testGroup(uint16_t id)
{
    JsonWrite out;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    return RestGroups_Group(&s_model, id, &out) && testWritten(&out);
}

/* GET /groups */
static int testList(void)
{
    JsonWrite out;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestGroups_List(&s_model, &out);
    return testWritten(&out);
}

/* the light of id's config.groups */
static int testOfLight(uint16_t id)
{
    JsonWrite out;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestGroups_OfLight(&s_model, id, &out);
    return testWritten(&out);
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

    CHECK(testGroup(5) && strncmp(s_json, before, length) == 0 && strcmp(s_json + length + 32, after) == 0,
          "GET /groups/<id>: legacy's action defaults, a room's class, its device membership, its lights, its state");
    CHECK(testGroup(0) && strstr(s_json, "\"id\":\"65520\"") && strstr(s_json, "\"lights\":[\"3\",\"4\"]") &&
              strstr(s_json, "\"name\":\"All\"") && !strstr(s_json, "\"class\""),
          "/groups/0: legacy's All group, its id its address, every light that lists it; no class of no room");
    CHECK(!testGroup(7) && !testGroup(9), "a deleted group, and an id no group has");
    CHECK(testList() && strncmp(s_json, "{\"5\":{\"action\":", 15) == 0 && !strstr(s_json, "\"65520\":") &&
              !strstr(s_json, "Gone"),
          "GET /groups: every group by its id but the All group and the deleted");
    CHECK(testOfLight(3) && strcmp(s_json, "[\"5\",\"0\"]") == 0, "a light's config.groups, the All group as 0");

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

static uint16_t testMake(DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    ModelGroup group;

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

static int testSetText(uint16_t address, ModelGroupField field, DcStr text)
{
    return ModelGroups_SetText(&s_model.groups, address, field, text);
}

static int testSetHidden(uint16_t address, int isHidden)
{
    ModelGroups_ByAddress(&s_model.groups, address)->isHidden = (uint8_t)isHidden;
    return 1;
}

static int s_isFull;                /* the writer's lights at their groups' limit */

static int testAddLight(uint16_t lightId, uint16_t address)
{
    ModelRestId *light = testLight(lightId);


    if (s_isFull || light->groupCount == MODEL_REST_GROUPS_MAX)
        return 0;

    if (!ModelRestId_HasGroup(light, address))
    {
        light->groups[light->groupCount] = address;
        light->groupCount++;
    }

    return 1;
}

static int testRemoveLight(uint16_t lightId, uint16_t address)
{
    ModelRestId *light = testLight(lightId);
    uint32_t i;


    for (i = 0; i < light->groupCount; i++)
    {
        if (light->groups[i] == address)
        {
            light->groupCount--;
            light->groups[i] = light->groups[light->groupCount];
            return 1;
        }
    }

    return 0;
}

static int s_isRemoveBusy;          /* the writer's delete refused */

static DcStatus testRemove(uint16_t address)
{

    if (s_isRemoveBusy)
        return DC_ERR_NO_SPACE;

    ModelGroups_ByAddress(&s_model.groups, address)->isDeleted = 1;
    return DC_OK;
}

/* the commands the action groupcast, as names and their first parameter */
static char s_acted[64];
static char s_actedParams[64];         /* the last command's parameters, each a number */
static uint32_t s_actedMs;

static int s_isActBusy;                 /* the groupcast refused */

/* every parameter of a command, a bool's number 1 or 0 */
static void testActedParams(const DeviceCommandIn *command)
{
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, s_actedParams, sizeof(s_actedParams));

    for (i = 0; i < command->paramCount; i++)
    {
        if (i > 0)
            U_sstream_put_char(&ss, ',');

        U_sstream_put_longlong(&ss, (long long)command->params[i].value.number);
    }
}

static DeviceRefusal testAct(uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                             uint32_t transitionMs, const ModelGroupAction *action)
{
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, s_acted, sizeof(s_acted));

    for (i = 0; i < count; i++)
    {
        if (i > 0)
            U_sstream_put_char(&ss, ' ');

        U_sstream_put_strn(&ss, commands[i].name.text, commands[i].name.length);

        if (commands[i].paramCount > 0)
        {
            U_sstream_put_char(&ss, '=');
            U_sstream_put_longlong(&ss, (long long)commands[i].params[0].value.number);
        }
    }

    if (count > 0)
        testActedParams(&commands[count - 1]);

    if (s_isActBusy)
        return DEVICE_REFUSED_FULL;

    s_actedMs = transitionMs;
    ModelGroups_ByAddress(&s_model.groups, address)->action = *action;
    return DEVICE_REFUSED_NONE;
}

/* the writer's scenes: kept in the model directly, what was asked noted */
static char s_sceneAsked[32];

static uint8_t testSceneMake(uint16_t address, uint8_t id, DcStr name)
{
    ModelScene *scene;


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

static int testSceneStore(uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    U_SStream ss;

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

static int testSceneRecall(uint16_t address, uint8_t id)
{
    U_SStream ss;

    U_sstream_init(&ss, s_sceneAsked, sizeof(s_sceneAsked));
    U_sstream_put_str(&ss, "recall ");
    U_sstream_put_ulonglong(&ss, id);
    ModelGroups_ByAddress(&s_model.groups, address)->action.hasScene = 1;
    ModelGroups_ByAddress(&s_model.groups, address)->action.scene = id;
    return 1;
}

static int testSceneName(uint16_t address, uint8_t id, DcStr name)
{
    return DC_TEXT_SET(ModelScenes_Find(&s_model.scenes, address, id)->name, name) == DC_OK;
}

static int testSceneDelete(uint16_t address, uint8_t id)
{
    ModelScenes_Find(&s_model.scenes, address, id)->isDeleted = 1;
    return 1;
}

static const ApiWriteSink s_sink = { .makeGroup = testMake,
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
static const ApiWriteInputs s_in = { .state = { .model = &s_model }, .sink = &s_sink };

static const RestReads s_reads = { .state = &s_in.state };
static HarnessRest s_rest = { .in = &s_in, .reads = &s_reads, .get = RestGroupsApi_Get, .write = &s_action };


static void testScenes(void)
{
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups", "", 200, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/5", "", 200, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/7", "", 404, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/9", "", 404, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/9/scenes", "", 404, 0),
          "GETs through the REST API's dispatch: the list and a group there; a deleted one, one not there and its "
          "scenes not available");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/0", "", 200, 0) &&
              strstr(s_rest.json, "\"id\":\"65520\"") && strstr(s_rest.json, "\"name\":\"All\""),
          "/groups/0 through the dispatch: the All group read, found and written by its address");
    CHECK(HarnessRest_Call(&s_rest, HTTP_METHOD_GET, "/groups/5/x", "", 0) == REST_CALL_NO_PATH &&
              HarnessRest_Call(&s_rest, HTTP_METHOD_POST, "/groups/5", "", 0) == REST_CALL_NO_METHOD &&
              HarnessRest_Call(&s_rest, HTTP_METHOD_GET, "/groups/9", "", 0) == REST_CALL_ANSWERED,
          "the dispatch's result: a path not there, a method not the path's, and one answered, 404 among them");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/5/scenes", "", 200, "{}"), "no scenes: {}");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/groups/5/scenes", "{\"name\": \" Evening \"}", 200,
                              "[{\"success\":{\"id\":\"1\"}}]") &&
              Dc_streq(DC_TEXT_GET(ModelScenes_Find(&s_model.scenes, 5, 1)->name).text, "Evening"),
          "POST …/scenes: made at the lowest id, its name trimmed");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/groups/5/scenes", "{\"name\": \"Evening\"}", 400,
                              "[{\"error\":{\"address\":\"/groups/5/scenes\",\"description\":\"resource, "
                              "/groups/5/scenes/Evening, already exists\",\"type\":100}}]"),
          "a name the group has: already exists");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/groups/5/scenes", "{\"id\": 10}", 200,
                              "[{\"success\":{\"id\":\"10\"}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/groups/5/scenes", "{\"id\": 2}", 200,
                                  "[{\"success\":{\"id\":\"2\"}}]"),
          "at the ids asked");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/5/scenes", "", 200, 0) &&
              strstr(s_rest.json,
                     "{\"1\":{\"lights\":[\"3\"],\"name\":\"Evening\",\"transitiontime\":10},\"10\":") == s_rest.json &&
              strstr(s_rest.json, "},\"2\":{"),
          "GET …/scenes: by id in the order of their text, as legacy's map");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/5/scenes/1", "", 200,
                              "{\"lights\":[{\"bri\":200,\"id\":\"3\",\"on\":true,\"transitiontime\":10}],"
                              "\"name\":\"Evening\",\"state\":0}"),
          "GET …/scenes/<sid>: each light's state, no colour of a light without one");
    CHECK(testGroup(5) && strstr(s_json, "\"scenes\":[{\"id\":\"1\",\"lightcount\":1,\"name\":\"Evening\","
                                           "\"transitiontime\":10},{\"id\":\"2\""),
          "the group's scenes: id, lightcount, name, transitiontime");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5/scenes/1/store", "{\"transitiontime\": 30}", 200,
                              "[{\"success\":{\"id\":\"1\"}}]") && strcmp(s_sceneAsked, "store 1 tt 30") == 0,
          "PUT …/store: stored again at its transition time");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5/scenes/next/recall", "", 200,
                              "[{\"success\":{\"id\":\"1\"}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5/scenes/next/recall", "", 200,
                                  "[{\"success\":{\"id\":\"2\"}}]") && strcmp(s_sceneAsked, "recall 2") == 0 &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5/scenes/prev/recall", "", 200,
                                  "[{\"success\":{\"id\":\"1\"}}]") && strcmp(s_sceneAsked, "recall 1") == 0 &&
              testGroup(5) && strstr(s_json, "\"scene\":\"1\""),
          "PUT …/recall next and prev: the first, then on from the last recalled; the group's action.scene");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5/scenes/1", "{\"name\": \"Night\"}", 200,
                              "[{\"success\":{\"/groups/5/scenes/1/name\":\"Night\"}}]"),
          "PUT …/scenes/<sid>: its name");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_DELETE, "/groups/5/scenes/2", "", 200,
                              "[{\"success\":{\"id\":\"2\"}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/5/scenes/2", "", 404, 0),
          "DELETE …/scenes/<sid>: gone");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5/scenes/77/recall", "", 404, 0),
          "a scene there is not: not available");
    ModelScenes_Add(&s_model.scenes, 5, 0)->isDeleted = 0;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/x", "", 404, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/05", "", 404, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/x/scenes", "", 404, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/5/scenes/next", "", 404, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/groups/5/scenes/256", "", 404, 0),
          "a GET of a group's or a scene's id that is none, scene 0 there: not available");
    ModelScenes_Find(&s_model.scenes, 5, 0)->isDeleted = 1;
}

/* a lights list of 60 of the same known light, written over 400 octets, its success the list whole
   as written; 40 unknown ones, each its error, none removed */
static void testLongLights(void)
{
    static char body[1024];
    static char expected[2048];
    const char *at;
    uint32_t errors = 0;
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, body, sizeof(body));
    U_sstream_put_str(&ss, "{\"lights\":[\"3\"");

    for (i = 1; i < 60; i++)
        U_sstream_put_str(&ss, ",      \"3\"");

    U_sstream_put_str(&ss, "]}");
    U_sstream_init(&ss, expected, sizeof(expected));
    U_sstream_put_str(&ss, "[{\"success\":{\"/groups/1/lights\":");
    U_sstream_put_strn(&ss, body + 10, (uint32_t)strlen(body) - 11);
    U_sstream_put_str(&ss, "}}]");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1", body, 200, expected),
          "a list of 60 lights over 400 octets: its success the list whole as written");

    U_sstream_init(&ss, body, sizeof(body));
    U_sstream_put_str(&ss, "{\"lights\":[\"100\"");

    for (i = 1; i < 40; i++)
    {
        U_sstream_put_str(&ss, ",\"");
        U_sstream_put_ulonglong(&ss, 100 + i);
        U_sstream_put_str(&ss, "\"");
    }

    U_sstream_put_str(&ss, "]}");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1", body, 200, 0) && !strstr(s_rest.json, "success"),
          "40 lights not known: no success");

    for (at = strstr(s_rest.json, "could not be added"); at; at = strstr(at + 1, "could not be added"))
        errors++;

    CHECK(errors == 40 && testLight(3)->groupCount > 0, "each its error, none removed");
}

/* the action's colour keys and the rest of deCONZ v2's, each its generic command to the group */
static void testColorKeys(void)
{
    const ModelGroupAction *action;

    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"hue\": 300}", 200,
                              "[{\"success\":{\"/groups/1/action/hue\":300}}]") &&
              strcmp(s_acted, "hue=300") == 0,
          "hue alone: Enhanced Move to Hue");
    action = &ModelGroups_ByAddress(&s_model.groups, 1)->action;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"hue\": 65535}", 200,
                              "[{\"success\":{\"/groups/1/action/hue\":65535}}]") &&
              strcmp(s_acted, "hue=65278") == 0 && action->hue == 65278,
          "hue past every device's 65278: sent and kept as 65278, its success the hue asked, as deCONZ v2's group");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action",
                              "{\"hue\": 65535, \"sat\": 255, \"transitiontime\": 5}", 200,
                              "[{\"success\":{\"/groups/1/action/hue\":65535}},"
                              "{\"success\":{\"/groups/1/action/sat\":255}},"
                              "{\"success\":{\"/groups/1/action/transitiontime\":5}}]") &&
              strcmp(s_acted, "hs=253") == 0 && strcmp(s_actedParams, "253,254,5") == 0,
          "hue and sat: Move to Hue and Saturation of the hue in degrees scaled to 254, sat 254, as deCONZ v2's group");
    CHECK(action->hue == 65278 && action->sat == 254 && Dc_streq(action->colormode, "hs"), "its action: hs");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"hue\": 300, \"ct\": 300}", 200,
                              "[{\"success\":{\"/groups/1/action/hue\":300}},"
                              "{\"success\":{\"/groups/1/action/ct\":300}}]") &&
              strcmp(s_acted, "ct=300") == 0,
          "hue beside ct: answered, not sent, as deCONZ v2's group");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"xy\": [0.5, 0.4, 0.1]}", 400, 0),
          "xy of three numbers: invalid value, as deCONZ v2's group takes two alone");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"xy\": [0.5, 0.4]}", 200,
                              "[{\"success\":{\"/groups/1/action/xy\":[0.5,0.4]}}]") &&
              strcmp(s_acted, "xy=32767") == 0 && Dc_streq(action->colormode, "xy") && action->y == 26214,
          "xy: Move to Color, its action xy");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"xy\": [1.5, 0.4]}", 400,
                              "[{\"error\":{\"address\":\"/groups/1/action/xy\",\"description\":\"invalid "
                              "value, [1.5,0.4], for parameter, xy\",\"type\":7}}]"),
          "xy out of 0 to 1: invalid value and nothing sent");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"ct\": 300}", 200, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"ct_inc\": 20}", 200,
                                  "[{\"success\":{\"/groups/1/action/ct\":320}}]") &&
              strcmp(s_acted, "ct/step=20") == 0,
          "ct_inc: a step, its success at ct with the colour temperature it leaves, as deCONZ v2's");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"ct_inc\": -1000}", 200,
                              "[{\"success\":{\"/groups/1/action/ct\":153}}]"),
          "the colour temperature it leaves clipped to 153 to 500, as deCONZ v2 means to");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"ct\": 300, \"ct_inc\": 5}", 400,
                              "[{\"error\":{\"address\":\"/groups/1/action/ct_inc\",\"description\":"
                              "\"parameter, ct_inc, is not modifiable. ct was specified.\",\"type\":8}}]"),
          "ct_inc beside ct: not modifiable");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"bri_inc\": -10}", 200,
                              "[{\"success\":{\"/groups/1/action/bri_inc\":-10}}]") &&
              strcmp(s_acted, "bri/step=-10") == 0,
          "bri_inc: a step, its success the step");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"bri_inc\": 0}", 200, 0) &&
              strcmp(s_acted, "bri/stop") == 0,
          "a step of 0 stops the move");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"bri\": 50, \"bri_inc\": 10}", 200,
                              "[{\"success\":{\"/groups/1/action/bri\":50}}]") &&
              strcmp(s_acted, "bri=50") == 0,
          "bri_inc beside bri: left out, as deCONZ v2");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"wrap\": 5, \"on\": true}", 200,
                              "[{\"success\":{\"/groups/1/action/on\":true}}]"),
          "wrap without bri_inc, and of no bool: ignored, as deCONZ v2's group");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"bri\": 50, \"bri_inc\": 999}", 200,
                              "[{\"success\":{\"/groups/1/action/bri\":50}}]"),
          "bri_inc beside bri: not read at all");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"ct_inc\": 0}", 200, 0) &&
              strcmp(s_acted, "ct/stop") == 0,
          "ct_inc 0 stops the move");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"alert\": \"select\"}", 200,
                              "[{\"success\":{\"/groups/1/action/alert\":\"select\"}}]") &&
              strcmp(s_acted, "identify=2") == 0 &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"alert\": \"breathe\"}", 200, 0) &&
              strcmp(s_acted, "identify/effect=1") == 0,
          "alert: an identify, or a Trigger Effect");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action",
                              "{\"effect\": \"colorloop\", \"colorloopspeed\": 20}", 200,
                              "[{\"success\":{\"/groups/1/action/effect\":\"colorloop\"}}]") &&
              strcmp(s_acted, "colorloop=20") == 0 && strcmp(s_actedParams, "20,1") == 0 && action->isColorLoop &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"effect\": \"none\"}", 200, 0) &&
              strcmp(s_acted, "colorloop=15") == 0,
          "effect: the colour loop, kept in the action, deCONZ v2's speed of a group 15 when none is given");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action",
                              "{\"effect\": \"none\", \"colorloopspeed\": 300}", 200,
                              "[{\"success\":{\"/groups/1/action/effect\":\"none\"}}]") &&
              strcmp(s_actedParams, "15,0") == 0 && !action->isColorLoop,
          "the loop stopped, a speed beside it ignored, as homebridge-deconz may merge them: active false");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action",
                              "{\"on\": true, \"xy\": [0.3, 0.3], \"bri\": 100}", 200, 0) &&
              strcmp(s_acted, "bri/on=100 xy=19660") == 0,
          "HomeKit's call of on, a colour and a brightness at once: one Move to Level with On/Off, then the colour");
}

static void testWrites(void)
{
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/groups",
                              "{\"name\": \"Living\", \"type\": \"Room\", \"class\": \"Living room\"}", 200,
                              "[{\"success\":{\"id\":\"1\"}}]") &&
              DcStr_EqualText(DC_TEXT_GET(ModelGroups_ByAddress(&s_model.groups, 1)->className), "Living room"),
          "POST /groups: a room at the lowest address no group holds, its class");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/groups", "{\"type\": \"Room\"}", 400,
                              "[{\"error\":{\"address\":\"/groups\",\"description\":\"missing parameters in body\","
                              "\"type\":5}}]"),
          "no name: missing parameters");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_POST, "/groups", "{\"name\": \"x\", \"type\": \"Zone\"}", 400,
                              "[{\"error\":{\"address\":\"/groups\",\"description\":\"invalid value, Zone, for "
                              "parameter, type\",\"type\":7}}]"),
          "a type legacy has not: invalid value");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1",
                              "{\"name\": \" Lounge \", \"hidden\": true, \"lights\": [\"3\", \"9\"]}", 200,
                              "[{\"success\":{\"/groups/1/name\":\"Lounge\"}},"
                              "{\"success\":{\"/groups/1/hidden\":true}},"
                              "{\"error\":{\"address\":\"/groups/1/lights\",\"description\":\" device, 9, could "
                              "not be added to group. Device does not exist.\",\"type\":7}}]") &&
              ModelGroups_ByAddress(&s_model.groups, 1)->isHidden && testLight(3)->groupCount == 3,
          "PUT /groups/<id>: its name, hidden; a light not known its error and no success of lights, the known one added");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1", "{\"lights\": [3]}", 400, "[]"),
          "a light not named by a text: 400, nothing told");
    s_isFull = 1;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1", "{\"lights\": [\"3\"]}", 200,
                              "[{\"error\":{\"address\":\"/groups/1/lights/3\",\"description\":\" Could not add "
                              "Desk to group. Group capacity of the device is reached.\",\"type\":302}},"
                              "{\"success\":{\"/groups/1/lights\":[\"3\"]}}]"),
          "a light at its groups' limit: 302, the success told all the same, as legacy");
    s_isFull = 0;
    testLongLights();
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1", "{\"lights\": []}", 200,
                              "[{\"success\":{\"/groups/1/lights\":[]}}]") && testLight(3)->groupCount == 2,
          "its lights none: the light it had removed");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5", "{\"name\": 5}", 400,
                              "[{\"error\":{\"address\":\"/groups/5\",\"description\":\"invalid value, 5, for "
                              "parameter, /groups/5/name\",\"type\":7}}]"),
          "a name of no text: invalid value, alone");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/5", "{\"hidden\": 1}", 400,
                              "[{\"error\":{\"address\":\"/groups/5\",\"description\":\"invalid value for "
                              "parameter, /groups/5/hidden\",\"type\":7}}]"),
          "hidden not a bool: invalid value");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action",
                              "{\"on\": true, \"bri\": 255, \"transitiontime\": 10}", 200,
                              "[{\"success\":{\"/groups/1/action/on\":true}},"
                              "{\"success\":{\"/groups/1/action/bri\":254}},"
                              "{\"success\":{\"/groups/1/action/transitiontime\":10}}]") &&
              strcmp(s_acted, "bri/on=254") == 0 && s_actedMs == 1400 &&
              ModelGroups_ByAddress(&s_model.groups, 1)->action.bri == 254 &&
              ModelGroups_ByAddress(&s_model.groups, 1)->action.on == 1,
          "PUT …/action: bri with on one Move to Level with On/Off, legacy's 255 as 254; its action kept");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"bri\": 100}", 200,
                              "[{\"success\":{\"/groups/1/action/bri\":100}}]") &&
              strcmp(s_acted, "bri=100") == 0,
          "bri alone: Move to Level, the lights not switched on, as legacy's");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"bri\": 99.6}", 200,
                              "[{\"success\":{\"/groups/1/action/bri\":100}}]") &&
              strcmp(s_acted, "bri=100") == 0,
          "a fraction rounded, as legacy's toUInt rounds a double; its success the brightness sent, as 255's is 254");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"on\": false, \"ct\": 300}", 200, 0) &&
              strcmp(s_acted, "ct=300 off") == 0 &&
              Dc_streq(ModelGroups_ByAddress(&s_model.groups, 1)->action.colormode, "ct"),
          "ct then off, in /lights' order");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"toggle\": true}", 200,
                              "[{\"success\":{\"/groups/1/action/on\":true}}]") && strcmp(s_acted, "on") == 0,
          "toggle: on, none of its lights on");
    testColorKeys();
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"scene\": \"1\"}", 400, 0) &&
              strstr(s_rest.json, "parameter, scene, not available") && strstr(s_rest.json, "\"type\":6"),
          "a key deCONZ v2 does not take: not available, nothing sent");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"bri\": 256}", 400, 0) &&
              strstr(s_rest.json, "invalid value, 256, for parameter, bri"),
          "bri past 255: invalid value");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"transitiontime\": 4}", 400,
                              "[{\"error\":{\"address\":\"/groups/1/action\",\"description\":\"missing parameter "
                              "to set group action\",\"type\":5}}]"),
          "transitiontime alone: missing parameter");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"on\": ", 400,
                              "[{\"error\":{\"address\":\"/groups/1/action\",\"description\":\"body contains "
                              "invalid JSON\",\"type\":2}}]"),
          "no JSON: invalid JSON");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"on\": 1}", 400,
                              "[{\"error\":{\"address\":\"/groups/1/action/on\",\"description\":\"invalid value, 1,"
                              " for parameter, on\",\"type\":7}}]"),
          "on of no bool: invalid value");
    s_isActBusy = 1;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/1/action", "{\"on\": true}", 503,
                              "[{\"error\":{\"address\":\"/groups/1/action\",\"description\":\"Internal error, "
                              "951\",\"type\":901}}]"),
          "the groupcast refused: 503, bridge busy");
    s_isActBusy = 0;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/0/action", "{\"on\": true}", 404,
                              "[{\"error\":{\"address\":\"/groups/0/action\",\"description\":\"resource, "
                              "/groups/0/action, not available\",\"type\":3}}]") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_PUT, "/groups/65520/action", "{\"on\": true}", 404, 0),
          "the All group not switched, by 0 nor by its address: not available");
    s_isRemoveBusy = 1;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_DELETE, "/groups/1", "", 503,
                              "[{\"error\":{\"address\":\"/groups\",\"description\":\"Internal error, 951\","
                              "\"type\":901}}]") && ModelGroups_ById(&s_model.groups, 1),
          "a delete the core refuses: p4's busy, legacy's internal error of a command not taken, the group kept");
    s_isRemoveBusy = 0;
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_DELETE, "/groups/1", "", 200, "[{\"success\":{\"id\":\"1\"}}]") &&
              !ModelGroups_ById(&s_model.groups, 1),
          "DELETE /groups/<id>: gone");
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_DELETE, "/groups/0", "", 404, 0),
          "the All group is not deleted");
}

int main(void)
{
    testModel();
    testGroups();
    testScenes();
    testWrites();
    return Harness_Finish("unit.rest_groups");
}
