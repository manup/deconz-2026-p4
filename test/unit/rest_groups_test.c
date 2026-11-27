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
#include "rest_groups.h"
#include "dc_mem.h"

static Model s_model;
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

static void testGroups(void)
{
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
}

int main(void)
{
    testModel();
    testGroups();
    testRoutes();
    return Harness_Finish("unit.rest_groups");
}
