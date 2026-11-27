/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_GROUPS_H
#define REST_GROUPS_H

/* /groups' answers as legacy's rest_groups.cpp writes them, from the model's groups
   (model_group.h) and its lights' memberships (docs/internal/groups-plan.md). Each row against
   legacy's in docs/internal/http-parity.md. Pure: the model is the caller's, on the thread that
   owns it. */

#include <stdint.h>
#include "http_parse.h"
#include "json_write.h"
#include "device.h"
#include "model.h"
#include "rest_api.h"
#include "rest_route.h"

typedef enum RestGroupsKind
{
    REST_GROUPS_NONE = 0,           /* no path of /groups served */
    REST_GROUPS_LIST = 1,           /* GET and POST /groups */
    REST_GROUPS_GROUP = 2,          /* GET, PUT and DELETE /groups/<id> */
    REST_GROUPS_ACTION = 3,         /* PUT /groups/<id>/action */
    REST_GROUPS_SCENES = 4,         /* GET and POST /groups/<id>/scenes */
    REST_GROUPS_SCENE = 5,          /* GET, PUT and DELETE /groups/<id>/scenes/<sid> */
    REST_GROUPS_SCENE_STORE = 6,    /* PUT …/scenes/<sid>/store */
    REST_GROUPS_SCENE_RECALL = 7    /* PUT …/scenes/<sid>/recall, <sid> next and prev too */
} RestGroupsKind;

typedef struct RestGroupsRoute
{
    RestGroupsKind kind;
    int isMethodKnown;              /* the path has the request's method */
    int hasId;                      /* the path's id is a group's: 0 to 65535 */
    uint16_t id;                    /* 0: legacy's All group */
    int hasScene;                   /* the path's scene id is one: 0 to 255 */
    uint8_t scene;
    int8_t step;                    /* a recall's next 1, prev -1 */
} RestGroupsRoute;

/* What route, a path of /groups, names for method; *out always written. */
void RestGroups_Route(const RestRoute *route, HttpMethod method, RestGroupsRoute *out);

/* The group of id: its address, 0 legacy's All group; 0 for none or a deleted one. */
const ModelGroup *RestGroups_Find(const Model *model, uint16_t id);

/* GET /groups/<id> as legacy's groupToMap: action, the last command's values (legacy's
   defaults before one), class of a Room, devicemembership, etag, id, lights (each light that
   lists the group), name, scenes, state (any_on and all_on of its reachable lights), type,
   uniqueid when it has one. 0 for no such group. */
int RestGroups_Group(const Model *model, uint16_t id, JsonWrite *out);

/* GET /groups: every group by its id, but a deleted one and legacy's All group. */
void RestGroups_List(const Model *model, JsonWrite *out);

/* How a group is written: made, its text and hidden set, its lights added and removed (the
   group behaviour, group.h), deleted; each through the core actor. */
typedef struct RestGroupsWriter
{
    uint16_t (*make)(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId);
    int (*setText)(void *context, uint16_t address, ModelGroupField field, DcStr text);
    int (*setHidden)(void *context, uint16_t address, int isHidden);
    int (*addLight)(void *context, uint16_t lightId, uint16_t address);
    int (*removeLight)(void *context, uint16_t lightId, uint16_t address);
    DcStatus (*remove)(void *context, uint16_t address);
    /* the commands groupcast through a member, its lights read back after transitionMs, the
       group's action set to *action; DEVICE_REFUSED_NONE when sent */
    DeviceRefusal (*act)(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                         uint32_t transitionMs, const ModelGroupAction *action);
    /* a group's scenes (Group_Scene*): made, its id or 0; stored again; recalled; named; deleted */
    uint8_t (*sceneMake)(void *context, uint16_t address, uint8_t id, DcStr name);
    int (*sceneStore)(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt);
    int (*sceneRecall)(void *context, uint16_t address, uint8_t id);
    int (*sceneName)(void *context, uint16_t address, uint8_t id, DcStr name);
    int (*sceneDelete)(void *context, uint16_t address, uint8_t id);
    void *context;
} RestGroupsWriter;

/* GET /groups/<id>/scenes as legacy's getAllScenes: each scene by its id, its name, lights
   and transitiontime; {} for none. 0 for no such group. */
int RestGroups_Scenes(const Model *model, uint16_t id, JsonWrite *out);

/* GET /groups/<id>/scenes/<sid> as legacy's getSceneAttributes: its name, each light's state,
   its colour of a light that has one, and state 0. 0 for no such group or scene. */
int RestGroups_Scene(const Model *model, uint16_t id, uint8_t scene, JsonWrite *out);

/* POST /groups/<id>/scenes as legacy's createScene: name (at most 32, trimmed, not one another
   scene of the group has), id (0 to 255, not one held); [{"success": {"id"}}]. 0 for no such
   group. */
int RestGroups_SceneCreate(const Model *model, uint16_t id, const char *body, uint32_t length,
                           const RestGroupsWriter *writer, RestAnswer *answer);

/* PUT /groups/<id>/scenes/<sid>: its name; PUT …/store: stored again, transitiontime;
   PUT …/recall: recalled, next and prev among the group's scenes after its last recalled;
   DELETE: deleted. Each as legacy's; 0 for no such group or scene. */
int RestGroups_SceneSet(const Model *model, const RestGroupsRoute *path, HttpMethod method, const char *body,
                        uint32_t length, const RestGroupsWriter *writer, RestAnswer *answer);

/* any_on and all_on of the group of address: of its reachable lights, as legacy's
   handleGroupEvent counts them. */
void RestGroups_State(const Model *model, uint16_t address, int *anyOn, int *allOn);

/* A group's changed event as legacy's handleGroupEvent tells it: {"e": "changed", "id" (its
   address, the All group's too),
   "r": "groups", "state": {"all_on", "any_on"}, "t": "event"}; 0 for no such group. */
int RestGroups_Event(const Model *model, uint16_t address, JsonWrite *out);

/* PUT /groups/<id>/action as legacy's setGroupState, for the keys /lights serves (on, bri,
   ct, transitiontime) and toggle: one groupcast of each command, each key's success at
   /groups/<id>/action/<key>; a key not served "not available" (6), a bad value its error;
   every key checked first, as /lights (groups-plan.md §3). 0 for no such group, legacy's All
   group among them unless it is kept (--all-group). */
int RestGroups_Act(const Model *model, uint16_t id, const char *body, uint32_t length, const RestGroupsWriter *writer,
                   RestAnswer *answer);

/* POST /groups as legacy's createGroup: a group named name (required, 5; a string of 1 to 32
   characters, else 7), of type LightGroup, Luminaire, Lightsource or Room (7 for another), a
   Room's class, a uniqueid of 11 or 14 characters (7 for another), at the lowest address no
   group holds; [{"success": {"id"}}]; the table full 301. */
void RestGroups_Create(const Model *model, const char *body, uint32_t length, const RestGroupsWriter *writer,
                       RestAnswer *answer);

/* PUT /groups/<id> as legacy's setGroupAttributes: name (at most 32 characters, trimmed),
   hidden, class (a Room's), lights (its lights after the call: those listed added, others
   removed), each key's success; a light not known its error and no success of lights, none
   removed; a light at its groups' limit 302 beside the success; a bad value the first fault
   alone, 400. 0 for no such group, a deleted one among them. */
int RestGroups_Set(const Model *model, uint16_t id, const char *body, uint32_t length,
                   const RestGroupsWriter *writer, RestAnswer *answer);

/* DELETE /groups/<id> as legacy's deleteGroup: deleted, its lights removed from it;
   [{"success": {"id"}}]. 0 for no such group, legacy's All group among them. */
int RestGroups_Delete(const Model *model, uint16_t id, const RestGroupsWriter *writer, RestAnswer *answer);

/* A light's config.groups: the ids of the groups it lists, legacy's All group as "0". */
void RestGroups_OfLight(const Model *model, uint16_t lightId, JsonWrite *out);

#endif /* REST_GROUPS_H */
