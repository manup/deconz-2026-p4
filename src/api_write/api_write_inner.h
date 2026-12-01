/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef API_WRITE_INNER_H
#define API_WRITE_INNER_H

/* What the files of api_write share: a write begun, its answers as legacy writes them, a
   body's keys and a command's parameters. Not for another module. */

#include "api_write.h"

#define API_WRITE_ID_TEXT_MAX 6           /* an id's decimal text, 65535 at most */
#define API_WRITE_BRI_MAX 255             /* legacy's highest bri of a body */
#define API_WRITE_BRI_LEVEL_MAX 254       /* a bri's command at most, legacy's 255 lowered to it */
#define API_WRITE_GROUP_BRI_MIN 1         /* a group's bri command at least, as legacy's */
#define API_WRITE_TT_MAX 0xfffe           /* a transitiontime at most, as legacy's */
#define API_WRITE_CT_MIN_CREDIBLE 500     /* a light's ct minimum below it is believed, as legacy's */
#define API_WRITE_XY_TEXT_MAX 48          /* [x,y], each of a few decimals */
#define API_WRITE_ITEMS_MAX 2             /* the items one key of a client sets at once: a startup xy's two */
#define API_WRITE_SAT_MAX 254             /* a sat of a command at most, deCONZ v2's 255 lowered to it */
#define API_WRITE_GROUP_UID_SHORT 11      /* legacy's two lengths of a group's uniqueid */
#define API_WRITE_GROUP_UID_LONG 14
#define API_WRITE_BUSY_TEXT "Internal error, 951"   /* legacy's text of ERR_BRIDGE_BUSY in an internal error */

/* legacy's errorToMap types */
#define API_WRITE_ERR_INVALID_JSON 2
#define API_WRITE_ERR_RESOURCE_NOT_AVAILABLE 3
#define API_WRITE_ERR_METHOD_NOT_AVAILABLE 4
#define API_WRITE_ERR_MISSING_PARAMETER 5
#define API_WRITE_ERR_PARAMETER_NOT_AVAILABLE 6
#define API_WRITE_ERR_INVALID_VALUE 7
#define API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE 8
#define API_WRITE_ERR_DEVICE_OFF 201
#define API_WRITE_ERR_DEVICE_NOT_REACHABLE 202
#define API_WRITE_ERR_TOO_MANY_ITEMS 11
#define API_WRITE_ERR_DUPLICATE 100
#define API_WRITE_ERR_GROUP_TABLE_FULL 301
#define API_WRITE_ERR_DEVICE_GROUP_TABLE_FULL 302
#define API_WRITE_ERR_NOT_ALLOWED_SENSOR_TYPE 501
#define API_WRITE_ERR_SENSOR_LIST_FULL 502
#define API_WRITE_ERR_SCHEDULES_FULL 502      /* p4's, which legacy has not: its sensor list's type */
#define API_WRITE_ERR_RULES_FULL 601
#define API_WRITE_ERR_CONDITION 607
#define API_WRITE_ERR_ACTION 608
#define API_WRITE_ERR_INTERNAL 901
#define API_WRITE_ERR_NOT_CONNECTED 950
#define API_WRITE_ERR_BRIDGE_BUSY 951

/* The write begun of in: no answer yet, status 200. */
void ApiWriteInner_Begin(ApiWrite *write, const ApiWriteInputs *in);

/* An error at address, its description of part1 to part4 in turn. */
void ApiWriteInner_Error(ApiWrite *write, uint32_t type, DcStr address, const char *part1, const char *part2,
                           const char *part3, const char *part4);

/* The write answered by one error alone, status its status. */
void ApiWriteInner_Fault(ApiWrite *write, uint16_t status, uint32_t type, DcStr address, const char *part1,
                           const char *part2, const char *part3, const char *part4);

/* A success at address, its value as JSON; isAlso, one more of the change of the success before it. */
void ApiWriteInner_Success(ApiWrite *write, DcStr address, DcStr value, int isAlso);
void ApiWriteInner_SuccessBool(ApiWrite *write, DcStr address, int value);
void ApiWriteInner_SuccessInt(ApiWrite *write, DcStr address, int64_t value);
/* a success whose value is JSON in the write or the call's body, which lives as long as the answer */
void ApiWriteInner_SuccessOf(ApiWrite *write, DcStr address, DcStr value, int isAlso);
/* a success whose value is text, written as a JSON string */
void ApiWriteInner_SuccessText(ApiWrite *write, DcStr address, DcStr text);

/* [{"success": {"id": "<id>"}}]'s entry, as legacy answers what it made or removed. */
void ApiWriteInner_SuccessId(ApiWrite *write, uint32_t id);

/* A rule's PUT that set no key, and a sensor's state of which none was taken. */
void ApiWriteInner_NoneSet(ApiWrite *write);
void ApiWriteInner_NoneTaken(ApiWrite *write);

/* legacy's refusal of a command its queue does not take, internal error (901) "Internal error, 951",
   status 503: the write answered by it alone, or the answer at index replaced by it. */
void ApiWriteInner_Busy(ApiWrite *write, DcStr address);
void ApiWriteInner_BusyAt(ApiWrite *write, uint32_t index);

/* address of prefix, id and rest ("/lights/", 5, "/state/on") into out. */
DcStr ApiWriteInner_Address(const char *prefix, uint32_t id, const char *rest, const char *key, char *out,
                              uint32_t cap);
/* The same of the object written: its id as the path writes it, an id or a uniqueid, as legacy's
   answers write req.path[3]; id when the write has no path. */
DcStr ApiWriteInner_ObjectAddress(const ApiWrite *write, const char *prefix, uint32_t id, const char *rest,
                                  const char *key, char *out, uint32_t cap);

int64_t ApiWriteInner_Clamp(int64_t value, int64_t min, int64_t max);

/* A key's number rounded as legacy's toInt or toUInt of a JSON number rounds it, Qt 6's qRound64:
   1 and it in *value when that is in min to max; 0 for any other value. */
int ApiWriteInner_Whole(const JsonKey *key, int64_t min, int64_t max, int64_t *value);

/* deCONZ v2's alert values, each an identify for a time or a Trigger Effect */
typedef struct ApiWriteAlert
{
    const char *name;
    int isEffect;
    uint8_t value;                        /* the identify's seconds, or the effect's id */
} ApiWriteAlert;

/* A key's alert, 0 when it is no string of one. */
const ApiWriteAlert *ApiWriteInner_Alert(const JsonKey *key);

typedef enum ApiWriteXy
{
    API_WRITE_XY_NONE = 0,                /* no list of two numbers */
    API_WRITE_XY_OUT = 1,                 /* one out of 0 to 1, the list's text written */
    API_WRITE_XY_GOOD = 2                 /* x and y */
} ApiWriteXy;

/* A key's xy as deCONZ v2 reads one: a light's of a list of two numbers or more, a group's, isPair,
   of two alone. */
ApiWriteXy ApiWriteInner_Xy(const JsonKey *key, int isPair, double *x, double *y, char *text, uint32_t cap);

/* A key's effect of deCONZ v2's two: "none" or "colorloop"; 0 for any other value. */
const char *ApiWriteInner_Effect(const JsonKey *key);
/* x or y as the Color cluster's CurrentX, as deCONZ v2's addTaskSetXyColor scales it, 1 to 65279 */
int64_t ApiWriteInner_XyLevel(double value);
/* [x,y] as a success writes it */
DcStr ApiWriteInner_XyText(double x, double y, char *out, uint32_t cap);

/* A command with its parameter when it has one; another parameter of the last, transitiontime
   one. DC_ERR_NO_SPACE, and the write marked full, when its pool is: the caller's handler then
   sends none of the write's commands. */
DcStatus ApiWriteInner_Command(ApiWrite *write, const char *name, const char *param, int64_t value);
DcStatus ApiWriteInner_Param(ApiWrite *write, const char *name, JsValue value);
DcStatus ApiWriteInner_Transition(ApiWrite *write, int64_t tt);

/* How the write object's items took what a client set them to. */
typedef enum ApiWriteItemVerdict
{
    API_WRITE_ITEM_SET = 0,               /* asked of the device through its DDF's write, or held as asked */
    API_WRITE_ITEM_NOT_AVAILABLE = 1,     /* no such public item */
    API_WRITE_ITEM_INVALID = 2,           /* a value it does not take */
    API_WRITE_ITEM_NOT_MODIFIABLE = 3,    /* read only, or the device's own */
    API_WRITE_ITEM_BUSY = 4,              /* no request free */
    API_WRITE_ITEM_REFUSED = 5            /* its write refused for another reason */
} ApiWriteItemVerdict;

/* The write object's items of targets set as a client asks, each name terminated: by one request
   through their DDF's write when they have one, else each held as asked, items of both kinds
   refused; a hidden item counts as none, unless isHiddenTaken; API_WRITE_ITEMS_MAX at most. */
ApiWriteItemVerdict ApiWriteInner_SetObjectItems(ApiWrite *write, const DeviceTarget *targets, uint32_t count,
                                                 int isHiddenTaken);

/* A verdict but API_WRITE_ITEM_SET as deCONZ v2 answers a key's: at at, of the key's name, its
   value's text and the parameter an invalid value names. */
void ApiWriteInner_ItemError(ApiWrite *write, ApiWriteItemVerdict verdict, DcStr at, const char *name,
                             const char *text, const char *parameter);

/* What a write of a scene does. */
typedef enum ApiWriteSceneCall
{
    API_WRITE_SCENE_NAME = 0,             /* PUT …/scenes/<sid> */
    API_WRITE_SCENE_STORE = 1,            /* PUT …/store */
    API_WRITE_SCENE_RECALL = 2,           /* PUT …/recall */
    API_WRITE_SCENE_DELETE = 3            /* DELETE …/scenes/<sid> */
} ApiWriteSceneCall;

/* The writes, each of write->in, begun by ApiWrite_Call. */

/* PUT /lights/<id>/state as legacy's setLightState: the good keys' commands in one
   request. 0 for no such light. */
int ApiWriteLight_State(ApiWrite *write, uint16_t id, DcStr body);

/* PUT /lights/<id>/state of a window covering, as deCONZ v2's setWindowCoveringState: every key
   checked, each fault listed at state, 400, nothing sent; else one of stop, lift and open, then
   tilt and alert, each its command and its success. */
void ApiWriteCovering_State(ApiWrite *write, uint16_t id, DcStr state);

/* PUT /lights/<id>/state of a warning device, as deCONZ v2's setWarningDeviceState: alert, with
   ontime its seconds, one Start Warning; none or select through the DDF's write of state/alert
   where it has one. */
void ApiWriteWarning_State(ApiWrite *write, uint16_t id, DcStr state);

/* PUT /lights/<id> as deCONZ v2's setLightAttributes takes a name, method the call's: the light
   named, its success or error; a light not known answered 404 too. */
int ApiWriteLightName_Set(ApiWrite *write, uint16_t id, HttpMethod method, DcStr body);

/* PUT /lights/<id>/config as deCONZ v2's setLightConfig: each leaf of the body an item of the
   light's, written through its DDF; a light not known answered 404 too. */
int ApiWriteLightConfig_Set(ApiWrite *write, uint16_t id, DcStr body);

/* PUT /groups/<id>/action as deCONZ v2's setGroupState: one groupcast, the group's
   action set. 0 for no such group, or the All group, which p4 does not switch. */
int ApiWriteGroup_Action(ApiWrite *write, uint16_t id, DcStr body);

/* POST /groups as legacy's createGroup: its id. */
void ApiWriteGroup_Create(ApiWrite *write, DcStr body);

/* PUT /groups/<id> as legacy's setGroupAttributes. 0 for no such group. */
int ApiWriteGroup_Set(ApiWrite *write, uint16_t id, DcStr body);

/* DELETE /groups/<id> as legacy's deleteGroup: its lights removed from it. 0 for no such group,
   legacy's All group among them. */
int ApiWriteGroup_Delete(ApiWrite *write, uint16_t id);

/* POST /groups/<id>/scenes as legacy's createScene: its id. 0 for no such group. */
int ApiWriteScene_Create(ApiWrite *write, uint16_t id, DcStr body);

/* The scene of route, its id, or for a recall next or prev, named, stored, recalled or
   deleted as legacy's. 0 for no such group or scene. */
int ApiWriteScene_Write(ApiWrite *write, const ApiRoute *route, ApiWriteSceneCall call, DcStr body);

/* POST /rules as legacy's createRule, owner the key that makes it: its id. */
void ApiWriteRule_Create(ApiWrite *write, DcStr owner, DcStr body);

/* PUT /rules/<id> as legacy's updateRule. 0 for no such rule. */
int ApiWriteRule_Set(ApiWrite *write, uint16_t id, DcStr body);

/* DELETE /rules/<id>: its id. 0 for no such rule. */
int ApiWriteRule_Delete(ApiWrite *write, uint16_t id);

/* POST /schedules as legacy's createSchedule: its id, or its refusal. */
void ApiWriteSchedule_Create(ApiWrite *write, DcStr body);

/* PUT /schedules/<id> as legacy's setScheduleAttributes. 0 for no such
   schedule. */
int ApiWriteSchedule_Set(ApiWrite *write, uint16_t id, DcStr body);

/* DELETE /schedules/<id>: legacy's success of "/schedules/<id> deleted.". 0 for no such schedule. */
int ApiWriteSchedule_Delete(ApiWrite *write, uint16_t id);

/* POST /resourcelinks as deCONZ v2's createResourcelinks, owner the key that makes it: its id. */
void ApiWriteResourceLink_Create(ApiWrite *write, DcStr owner, DcStr body);

/* PUT /resourcelinks/<id> as deCONZ v2's updateResourcelinks. 0 for no such link. */
int ApiWriteResourceLink_Set(ApiWrite *write, uint16_t id, DcStr body);

/* DELETE /resourcelinks/<id>: deCONZ v2's success of "/resourcelinks/<id> deleted.". 0 for no such
   link. */
int ApiWriteResourceLink_Delete(ApiWrite *write, uint16_t id);

/* PUT /config's permitjoin and unlock as legacy's putConfig takes them. */
void ApiWriteConfig_Put(ApiWrite *write, DcStr body);

/* PUT /sensors/<id>/config as legacy's changeSensorConfig: each key its success or
   its error. 0 for no such sensor. */
int ApiWriteSensor_Config(ApiWrite *write, uint16_t id, DcStr body);

/* PUT /sensors/<id> as legacy's changeSensor. 0 for no such sensor. */
int ApiWriteSensor_Set(ApiWrite *write, uint16_t id, DcStr body);

/* PUT /sensors/<id>/state as legacy's changeSensorState. 0 for no such sensor. */
int ApiWriteSensor_State(ApiWrite *write, uint16_t id, DcStr body);

/* POST /sensors as legacy's createSensor, a CLIP sensor made, or of a body of no key its
   searchNewSensors. */
void ApiWriteSensor_Create(ApiWrite *write, DcStr body);

/* DELETE /sensors/<id> as legacy's deleteSensor. 0 for no such sensor. */
int ApiWriteSensor_Delete(ApiWrite *write, uint16_t id, DcStr body);

/* deCONZ v2's /alarmsystems writes of system 1, each answering itself for another id, as
   rest_alarmsystems.cpp does, its code never in an answer: PUT /alarmsystems/<id> (its name), its
   config, an op of its four, a device put or deleted. Always 1. */
int ApiWriteAlarm_Set(ApiWrite *write, const ApiRoute *route, DcStr body);
int ApiWriteAlarm_Config(ApiWrite *write, const ApiRoute *route, DcStr body);
int ApiWriteAlarm_Arm(ApiWrite *write, const ApiRoute *route, DcStr body);
int ApiWriteAlarm_Device(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr body);

#endif /* API_WRITE_INNER_H */
