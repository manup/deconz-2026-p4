/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef RULE_ACTION_INNER_H
#define RULE_ACTION_INNER_H

/* What the files of rule_action share: a write begun, its answers as legacy writes them, a
   body's keys and a command's parameters. Not for another module. */

#include "rule_action.h"

#define RULE_ACTION_ID_TEXT_MAX 6           /* an id's decimal text, 65535 at most */
#define RULE_ACTION_BUSY_TEXT "Internal error, 951"   /* legacy's text of ERR_BRIDGE_BUSY in an internal error */

/* legacy's errorToMap types */
#define RULE_ACTION_ERR_INVALID_JSON 2
#define RULE_ACTION_ERR_RESOURCE_NOT_AVAILABLE 3
#define RULE_ACTION_ERR_MISSING_PARAMETER 5
#define RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE 6
#define RULE_ACTION_ERR_INVALID_VALUE 7
#define RULE_ACTION_ERR_PARAMETER_NOT_MODIFIABLE 8
#define RULE_ACTION_ERR_DEVICE_OFF 201
#define RULE_ACTION_ERR_DEVICE_NOT_REACHABLE 202
#define RULE_ACTION_ERR_TOO_MANY_ITEMS 11
#define RULE_ACTION_ERR_DUPLICATE 100
#define RULE_ACTION_ERR_GROUP_TABLE_FULL 301
#define RULE_ACTION_ERR_DEVICE_GROUP_TABLE_FULL 302
#define RULE_ACTION_ERR_NOT_ALLOWED_SENSOR_TYPE 501
#define RULE_ACTION_ERR_SENSOR_LIST_FULL 502
#define RULE_ACTION_ERR_SCHEDULES_FULL 502      /* p4's, which legacy has not: its sensor list's type */
#define RULE_ACTION_ERR_RULES_FULL 601
#define RULE_ACTION_ERR_CONDITION 607
#define RULE_ACTION_ERR_ACTION 608
#define RULE_ACTION_ERR_INTERNAL 901
#define RULE_ACTION_ERR_NOT_CONNECTED 950
#define RULE_ACTION_ERR_BRIDGE_BUSY 951

/* The write begun: no answer, status 200. */
void RuleActionInner_Begin(RuleActionWrite *write, const RuleActionInputs *in);

/* An error at address, its description of the parts a, b, c and d. */
void RuleActionInner_Error(RuleActionWrite *write, uint32_t type, DcStr address, const char *a, const char *b,
                           const char *c, const char *d);

/* The write answered by one error alone, status its status. */
void RuleActionInner_Fault(RuleActionWrite *write, uint16_t status, uint32_t type, DcStr address, const char *a,
                           const char *b, const char *c, const char *d);

/* A success at address, its value as JSON; isAlso, one more of the change of the success before it. */
void RuleActionInner_Success(RuleActionWrite *write, DcStr address, DcStr value, int isAlso);
void RuleActionInner_SuccessBool(RuleActionWrite *write, DcStr address, int value);
void RuleActionInner_SuccessInt(RuleActionWrite *write, DcStr address, int64_t value);
/* a success whose value is JSON in the write or the call's body, which lives as long as the answer */
void RuleActionInner_SuccessOf(RuleActionWrite *write, DcStr address, DcStr value, int isAlso);
/* a success whose value is text, written as a JSON string */
void RuleActionInner_SuccessText(RuleActionWrite *write, DcStr address, DcStr text);

/* [{"success": {"id": "<id>"}}]'s entry, as legacy answers what it made or removed. */
void RuleActionInner_SuccessId(RuleActionWrite *write, uint32_t id);

/* The answer of a write that set no key: RULE_ACTION_ANSWER_NONE_SET or _NONE_TAKEN. */
void RuleActionInner_NoneSet(RuleActionWrite *write, RuleActionAnswerKind kind);

/* legacy's refusal of a command its queue does not take, internal error (901) "Internal error, 951",
   status 503: the write answered by it alone, or the answer at index replaced by it. */
void RuleActionInner_Busy(RuleActionWrite *write, DcStr address);
void RuleActionInner_BusyAt(RuleActionWrite *write, uint32_t index);

/* address of prefix, id and rest ("/lights/", 5, "/state/on") into out. */
DcStr RuleActionInner_Address(const char *prefix, uint32_t id, const char *rest, const char *key, char *out,
                              uint32_t cap);

int64_t RuleActionInner_Clamp(int64_t value, int64_t min, int64_t max);

/* A command with its parameter when it has one; transitiontime, a parameter of the last. */
void RuleActionInner_Command(RuleActionWrite *write, const char *name, const char *param, int64_t value);
void RuleActionInner_Transition(RuleActionWrite *write, int64_t tt);

/* What a write of a scene does. */
typedef enum RuleActionSceneCall
{
    RULE_ACTION_SCENE_NAME = 0,             /* PUT …/scenes/<sid> */
    RULE_ACTION_SCENE_STORE = 1,            /* PUT …/store */
    RULE_ACTION_SCENE_RECALL = 2,           /* PUT …/recall */
    RULE_ACTION_SCENE_DELETE = 3            /* DELETE …/scenes/<sid> */
} RuleActionSceneCall;

/* The writes, each of write->in, begun by RuleAction_Write. */

/* PUT /lights/<id>/state as legacy's setLightState (http-parity.md): the good keys' commands in one
   request. 0 for no such light. */
int RuleActionInner_LightState(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* PUT /groups/<id>/action as legacy's setGroupState (http-parity.md): one groupcast, the group's
   action set. 0 for no such group, or legacy's All group when it is not kept. */
int RuleActionInner_GroupAction(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* POST /groups as legacy's createGroup (http-parity.md): its id. */
void RuleActionInner_GroupCreate(RuleActionWrite *write, const char *body, uint32_t length);

/* PUT /groups/<id> as legacy's setGroupAttributes (http-parity.md). 0 for no such group. */
int RuleActionInner_GroupSet(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* DELETE /groups/<id> as legacy's deleteGroup: its lights removed from it. 0 for no such group,
   legacy's All group among them. */
int RuleActionInner_GroupDelete(RuleActionWrite *write, uint16_t id);

/* POST /groups/<id>/scenes as legacy's createScene (http-parity.md): its id. 0 for no such group. */
int RuleActionInner_SceneCreate(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* The scene of sceneText, its id, or for a recall next or prev, named, stored, recalled or
   deleted as legacy's (http-parity.md). 0 for no such group or scene. */
int RuleActionInner_Scene(RuleActionWrite *write, uint16_t id, DcStr sceneText, RuleActionSceneCall call,
                          const char *body, uint32_t length);

/* POST /rules as legacy's createRule (http-parity.md), owner the key that makes it: its id. */
void RuleActionInner_RuleCreate(RuleActionWrite *write, DcStr owner, const char *body, uint32_t length);

/* PUT /rules/<id> as legacy's updateRule (http-parity.md). 0 for no such rule. */
int RuleActionInner_RuleSet(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* DELETE /rules/<id>: its id. 0 for no such rule. */
int RuleActionInner_RuleDelete(RuleActionWrite *write, uint16_t id);

/* POST /schedules as legacy's createSchedule (http-parity.md): its id, or its refusal. */
void RuleActionInner_ScheduleCreate(RuleActionWrite *write, const char *body, uint32_t length);

/* PUT /schedules/<id> as legacy's setScheduleAttributes (http-parity.md). 0 for no such
   schedule. */
int RuleActionInner_ScheduleSet(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* DELETE /schedules/<id>: legacy's success of "/schedules/<id> deleted.". 0 for no such schedule. */
int RuleActionInner_ScheduleDelete(RuleActionWrite *write, uint16_t id);

/* PUT /config's permitjoin and unlock as legacy's putConfig takes them (http-parity.md). */
void RuleActionInner_Config(RuleActionWrite *write, const char *body, uint32_t length);

/* PUT /sensors/<id>/config as legacy's changeSensorConfig (http-parity.md): each key its success or
   its error. 0 for no such sensor. */
int RuleActionInner_SensorConfig(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* PUT /sensors/<id> as legacy's changeSensor (http-parity.md). 0 for no such sensor. */
int RuleActionInner_SensorSet(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* PUT /sensors/<id>/state as legacy's changeSensorState (http-parity.md). 0 for no such sensor. */
int RuleActionInner_SensorState(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* POST /sensors as legacy's createSensor, a CLIP sensor made, or of a body of no key its
   searchNewSensors (http-parity.md). */
void RuleActionInner_SensorCreate(RuleActionWrite *write, const char *body, uint32_t length);

/* DELETE /sensors/<id> as legacy's deleteSensor (http-parity.md). 0 for no such sensor. */
int RuleActionInner_SensorDelete(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

#endif /* RULE_ACTION_INNER_H */
