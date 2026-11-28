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
   (model_group.h) and its lights' memberships. Pure: the model is the caller's, on the thread that
   owns it. */

#include <stdint.h>
#include "http_parse.h"
#include "json_write.h"
#include "device.h"
#include "model.h"
#include "rest_api.h"
#include "rest_route.h"

/* GET /groups/<id> as legacy's groupToMap: action, the last command's values (legacy's
   defaults before one), class of a Room, devicemembership, etag, id, lights (each light that
   lists the group), name, scenes, state (any_on and all_on of its reachable lights), type,
   uniqueid when it has one. 0 for no such group. */
int RestGroups_Group(const Model *model, uint16_t id, JsonWrite *out);
/* The same of a group RuleAction_Found found. */
void RestGroups_Write(const Model *model, const ModelGroup *group, JsonWrite *out);

/* GET /groups: every group by its id, but a deleted one and legacy's All group. */
void RestGroups_List(const Model *model, JsonWrite *out);

/* GET /groups/<id>/scenes of group as legacy's getAllScenes: each scene by its id, its name,
   lights and transitiontime; {} for none. */
void RestGroups_Scenes(const Model *model, const ModelGroup *group, JsonWrite *out);

/* GET /groups/<id>/scenes/<sid> of scene as legacy's getSceneAttributes: its name, each light's
   state, its colour of a light that has one, and state 0. */
void RestGroups_Scene(const Model *model, const ModelScene *scene, JsonWrite *out);

/* A group's changed event as legacy's handleGroupEvent tells it: {"e": "changed", "id" (its
   address, the All group's too),
   "r": "groups", "state": {"all_on", "any_on"}, "t": "event"}; 0 for no such group. */
int RestGroups_Event(const Model *model, uint16_t address, JsonWrite *out);

/* A light's config.groups: the ids of the groups it lists, legacy's All group as "0". */
void RestGroups_OfLight(const Model *model, uint16_t lightId, JsonWrite *out);

#endif /* REST_GROUPS_H */
