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
#define RULE_ACTION_BRI_MAX 255             /* legacy's highest bri of a body */
#define RULE_ACTION_BRI_LEVEL_MAX 254       /* a bri's command at most, legacy's 255 as 254 */
#define RULE_ACTION_GROUP_BRI_MIN 1         /* a group's bri command at least, as legacy's */
#define RULE_ACTION_TT_MAX 0xfffe           /* a transitiontime at most, as legacy's */
#define RULE_ACTION_CT_MIN_CREDIBLE 500     /* a light's ct minimum below it is believed, as legacy's */
#define RULE_ACTION_GROUP_UID_SHORT 11      /* legacy's two lengths of a group's uniqueid */
#define RULE_ACTION_GROUP_UID_LONG 14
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

/* The write begun of in: no answer yet, status 200. */
void RuleActionInner_Begin(RuleActionWrite *write, const RuleActionInputs *in);

/* An error at address, its description of part1 to part4 in turn. */
void RuleActionInner_Error(RuleActionWrite *write, uint32_t type, DcStr address, const char *part1, const char *part2,
                           const char *part3, const char *part4);

/* The write answered by one error alone, status its status. */
void RuleActionInner_Fault(RuleActionWrite *write, uint16_t status, uint32_t type, DcStr address, const char *part1,
                           const char *part2, const char *part3, const char *part4);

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

/* A rule's PUT that set no key, and a sensor's state of which none was taken. */
void RuleActionInner_NoneSet(RuleActionWrite *write);
void RuleActionInner_NoneTaken(RuleActionWrite *write);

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

/* PUT /lights/<id>/state as legacy's setLightState: the good keys' commands in one
   request. 0 for no such light. */
int RuleActionLight_State(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* PUT /groups/<id>/action as legacy's setGroupState: one groupcast, the group's
   action set. 0 for no such group, or legacy's All group when it is not kept. */
int RuleActionGroup_Action(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* POST /groups as legacy's createGroup: its id. */
void RuleActionGroup_Create(RuleActionWrite *write, const char *body, uint32_t length);

/* PUT /groups/<id> as legacy's setGroupAttributes. 0 for no such group. */
int RuleActionGroup_Set(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* DELETE /groups/<id> as legacy's deleteGroup: its lights removed from it. 0 for no such group,
   legacy's All group among them. */
int RuleActionGroup_Delete(RuleActionWrite *write, uint16_t id);

/* POST /groups/<id>/scenes as legacy's createScene: its id. 0 for no such group. */
int RuleActionScene_Create(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* The scene of route, its id, or for a recall next or prev, named, stored, recalled or
   deleted as legacy's. 0 for no such group or scene. */
int RuleActionScene_Write(RuleActionWrite *write, const ApiRoute *route, RuleActionSceneCall call, const char *body,
                          uint32_t length);

/* POST /rules as legacy's createRule, owner the key that makes it: its id. */
void RuleActionRule_Create(RuleActionWrite *write, DcStr owner, const char *body, uint32_t length);

/* PUT /rules/<id> as legacy's updateRule. 0 for no such rule. */
int RuleActionRule_Set(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* DELETE /rules/<id>: its id. 0 for no such rule. */
int RuleActionRule_Delete(RuleActionWrite *write, uint16_t id);

/* POST /schedules as legacy's createSchedule: its id, or its refusal. */
void RuleActionSchedule_Create(RuleActionWrite *write, const char *body, uint32_t length);

/* PUT /schedules/<id> as legacy's setScheduleAttributes. 0 for no such
   schedule. */
int RuleActionSchedule_Set(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* DELETE /schedules/<id>: legacy's success of "/schedules/<id> deleted.". 0 for no such schedule. */
int RuleActionSchedule_Delete(RuleActionWrite *write, uint16_t id);

/* PUT /config's permitjoin and unlock as legacy's putConfig takes them. */
void RuleActionConfig_Put(RuleActionWrite *write, const char *body, uint32_t length);

/* PUT /sensors/<id>/config as legacy's changeSensorConfig: each key its success or
   its error. 0 for no such sensor. */
int RuleActionSensor_Config(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* PUT /sensors/<id> as legacy's changeSensor. 0 for no such sensor. */
int RuleActionSensor_Set(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* PUT /sensors/<id>/state as legacy's changeSensorState. 0 for no such sensor. */
int RuleActionSensor_State(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

/* POST /sensors as legacy's createSensor, a CLIP sensor made, or of a body of no key its
   searchNewSensors. */
void RuleActionSensor_Create(RuleActionWrite *write, const char *body, uint32_t length);

/* DELETE /sensors/<id> as legacy's deleteSensor. 0 for no such sensor. */
int RuleActionSensor_Delete(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length);

#endif /* RULE_ACTION_INNER_H */
