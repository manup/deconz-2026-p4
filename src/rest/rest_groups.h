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
#include "model.h"
#include "rest_api.h"
#include "rest_route.h"

typedef enum RestGroupsKind
{
    REST_GROUPS_NONE = 0,           /* no path of /groups served */
    REST_GROUPS_LIST = 1,           /* GET /groups */
    REST_GROUPS_GROUP = 2           /* GET /groups/<id> */
} RestGroupsKind;

typedef struct RestGroupsRoute
{
    RestGroupsKind kind;
    int isMethodKnown;              /* the path has the request's method */
    int hasId;                      /* the path's id is a group's: 0 to 65535 */
    uint16_t id;                    /* 0: legacy's All group */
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

/* A light's config.groups: the ids of the groups it lists, legacy's All group as "0". */
void RestGroups_OfLight(const Model *model, uint16_t lightId, JsonWrite *out);

#endif /* REST_GROUPS_H */
