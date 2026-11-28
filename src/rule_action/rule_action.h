/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef RULE_ACTION_H
#define RULE_ACTION_H

/* Every write of the REST API's but /devices', as legacy makes it, for a client's call and a rule's
   or a schedule's action alike (docs/internal/rules-plan.md §6): its effects through a sink, its
   answers given back. Pure. */

#include <stdint.h>
#include "dc_str.h"
#include "device.h"
#include "api_path.h"
#include "json_keys.h"
#include "model.h"
#include "rule.h"
#include "schedule.h"

#define RULE_ACTION_ANSWERS_MAX 168    /* a write's answers: a group's lights each an error, and its other keys */
#define RULE_ACTION_ADDRESS_MAX 96     /* an answer's address */
#define RULE_ACTION_TEXT_MAX 320    /* an error's description, a success's value of a key's text escaped */
#define RULE_ACTION_COMMANDS_MAX 4     /* on, bri, ct, off */
#define RULE_ACTION_TOKENS 256         /* a body read whole: a rule's conditions and actions, a list of ids */
#define RULE_ACTION_SEARCH_S 60        /* legacy's gwNetworkOpenDuration: a search's joining */

/* What one answer of a write tells. */
typedef enum RuleActionAnswerKind
{
    RULE_ACTION_ANSWER_SUCCESS = 0,   /* a key set, its address and value; of no address, its value alone */
    RULE_ACTION_ANSWER_ALSO,          /* a key set of the same change as the success before it, which legacy
                                         tells in that one */
    RULE_ACTION_ANSWER_ERROR,         /* a key or the write refused, its type and description */
    RULE_ACTION_ANSWER_NONE_SET,      /* a rule's PUT that set no key: legacy's success of none */
    RULE_ACTION_ANSWER_NONE_TAKEN     /* a sensor's state of which no key was set: legacy's empty entry */
} RuleActionAnswerKind;

/* One answer of a write, in legacy's order. */
typedef struct RuleActionAnswer
{
    uint8_t kind;                           /* RuleActionAnswerKind */
    uint32_t type;                          /* an error's, as legacy's errorToMap names it */
    char address[RULE_ACTION_ADDRESS_MAX];  /* a success of none: its value alone */
    char text[RULE_ACTION_TEXT_MAX];        /* an error's description; a success's value as JSON */
    DcStr value;                            /* a success's value as JSON, in the write or its body, in
                                               place of text when it has one */
} RuleActionAnswer;

#define RULE_ACTION_RULE_RAW_MAX 400        /* a rule's name or status as the call wrote it */

/* A rule call's body read: the rule it gives, its lists as legacy writes them, and a PUT's name and
   status as written, of its success. */
typedef struct RuleActionRuleBody
{
    RuleInput input;
    char conditions[RULE_TEXT_MAX];
    char actions[RULE_TEXT_MAX];
    char nameRaw[RULE_ACTION_RULE_RAW_MAX];
    uint32_t nameRawLength;
    char statusRaw[RULE_ACTION_RULE_RAW_MAX];
    uint32_t statusRawLength;
} RuleActionRuleBody;

/* Where a write's effects go: the core's calls, the same for the REST API and for a rule's or a
   schedule's action. Every entry a write reaches is required. */
typedef struct RuleActionSink
{
    /* the light's commands asked in one request: its id, 0 when refused */
    uint32_t (*requestLight)(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                             uint32_t count);
    /* the commands groupcast through a member, its lights read back after transitionMs, the
       group's action set to *action; DEVICE_REFUSED_NONE when sent */
    DeviceRefusal (*actGroup)(uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                              uint32_t transitionMs, const ModelGroupAction *action);
    /* a group's: made, its address or 0; a text or hidden set; a light added (0 at its groups'
       limit) or removed; deleted with its scenes */
    uint16_t (*makeGroup)(DcStr name, DcStr type, DcStr className, DcStr uniqueId);
    int (*setGroupText)(uint16_t address, ModelGroupField field, DcStr text);
    int (*setGroupHidden)(uint16_t address, int isHidden);
    int (*addLight)(uint16_t lightId, uint16_t address);
    int (*removeLight)(uint16_t lightId, uint16_t address);
    DcStatus (*deleteGroup)(uint16_t address);
    /* a group's scenes: made, its id or 0; stored again; recalled; named; deleted */
    uint8_t (*makeScene)(uint16_t address, uint8_t id, DcStr name);
    int (*storeScene)(uint16_t address, uint8_t id, int hasTt, uint16_t tt);
    int (*recallScene)(uint16_t address, uint8_t id);
    int (*nameScene)(uint16_t address, uint8_t id, DcStr name);
    int (*deleteScene)(uint16_t address, uint8_t id);
    /* a sensor's: a request of its items, the client's set */
    uint32_t (*requestItems)(uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                             uint32_t count, DeviceRefusal *refusal);
    ModelItemResult (*setItem)(uint64_t ieee, uint32_t resource, const char *name,
                               const ModelValue *value);
    /* a virtual sensor's (model_virtual.h) */
    ModelItemResult (*setVirtual)(uint16_t id, const char *name, const ModelValue *value);
    ModelItemResult (*nameVirtual)(uint16_t id, DcStr name);
    uint16_t (*addVirtual)(DcStr type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                           DcStr swVersion);
    DcStatus (*deleteVirtual)(uint16_t id);
    /* a device's sensor deleted alone, or its whole device */
    DcStatus (*hideSensor)(uint64_t ieee, uint32_t resource);
    DcStatus (*deleteDevice)(uint64_t ieee);
    /* joining opened for seconds, 0 closing it; the gateway unlocked for seconds, keys made from any
       host until */
    DcStatus (*permitJoin)(uint32_t seconds);
    void (*unlock)(uint32_t seconds);
    /* joining opened for a search of seconds, as legacy's searchNewSensors */
    DcStatus (*search)(uint32_t seconds);
    /* the rules: made, its id or 0; set, 0 for none or no room; deleted, 0 for none */
    uint16_t (*makeRule)(const RuleInput *input, DcStr owner);
    int (*setRule)(uint16_t id, const RuleInput *input);
    int (*deleteRule)(uint16_t id);
    /* the schedules: made of a body, its id or 0 and *fault; set, 0 for none; deleted */
    uint16_t (*makeSchedule)(const char *body, uint32_t length, ScheduleFault *fault);
    int (*setSchedule)(uint16_t id, const char *body, uint32_t length, ScheduleSetResult *out);
    int (*deleteSchedule)(uint16_t id);
} RuleActionSink;

/* What a write reads and where its effects go: the core's, the same for the REST API and for a
   rule's or a schedule's action. */
typedef struct RuleActionInputs
{
    const Model *model;
    const Devices *devices;
    const Rules *rules;
    const Schedules *schedules;
    const RuleActionSink *sink;
} RuleActionInputs;

/* What a write of a scene does. */
typedef enum RuleActionSceneCall
{
    RULE_ACTION_SCENE_NAME = 0,             /* PUT …/scenes/<sid> */
    RULE_ACTION_SCENE_STORE = 1,            /* PUT …/store */
    RULE_ACTION_SCENE_RECALL = 2,           /* PUT …/recall */
    RULE_ACTION_SCENE_DELETE = 3            /* DELETE …/scenes/<sid> */
} RuleActionSceneCall;

/* One write: what it takes and makes, the caller's. */
typedef struct RuleActionWrite
{
    const RuleActionInputs *in;
    uint16_t status;                        /* legacy's answer's */
    uint32_t answerCount;
    RuleActionAnswer answers[RULE_ACTION_ANSWERS_MAX];
    JsonKeys keys;
    JsonKeys inner;                         /* an object of the body's, a sensor's config or state */
    JsonParseToken tokens[RULE_ACTION_TOKENS];  /* a body read whole, or a list of its */
    uint32_t commandCount;
    DeviceCommandIn commands[RULE_ACTION_COMMANDS_MAX];
    DeviceTarget params[RULE_ACTION_COMMANDS_MAX * 2];
    uint32_t paramCount;
    uint32_t successes[RULE_ACTION_COMMANDS_MAX];  /* each command's answer */
    const ModelDevice *device;              /* a light's or a sensor's, and its sub-device */
    uint32_t resource;
    const ModelVirtual *virtual;            /* a virtual sensor's */
    uint16_t id;                            /* the light's, sensor's or group's REST id */
    RuleActionRuleBody rule;                /* a rule call's */
    ScheduleSetResult schedule;             /* a schedule's PUT's keys */
} RuleActionWrite;

/* PUT /lights/<id>/state as legacy's setLightState (http-parity.md): the good keys' commands in one
   request. 0 for no such light. */
int RuleAction_LightState(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id, const char *body,
                          uint32_t length);

/* PUT /groups/<id>/action as legacy's setGroupState (http-parity.md): one groupcast, the group's
   action set. 0 for no such group, or legacy's All group when it is not kept. */
int RuleAction_GroupAction(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                           const char *body, uint32_t length);

/* POST /groups as legacy's createGroup (http-parity.md): its id. */
void RuleAction_GroupCreate(RuleActionWrite *write, const RuleActionInputs *in, const char *body,
                            uint32_t length);

/* PUT /groups/<id> as legacy's setGroupAttributes (http-parity.md). 0 for no such group. */
int RuleAction_GroupSet(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                        const char *body, uint32_t length);

/* DELETE /groups/<id> as legacy's deleteGroup: its lights removed from it. 0 for no such group,
   legacy's All group among them. */
int RuleAction_GroupDelete(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id);

/* POST /groups/<id>/scenes as legacy's createScene (http-parity.md): its id. 0 for no such group. */
int RuleAction_SceneCreate(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                           const char *body, uint32_t length);

/* The scene of sceneText, its id, or for a recall next or prev, named, stored, recalled or
   deleted as legacy's (http-parity.md). 0 for no such group or scene. */
int RuleAction_Scene(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                     DcStr sceneText, RuleActionSceneCall call, const char *body, uint32_t length);

/* POST /rules as legacy's createRule (http-parity.md), owner the key that makes it: its id. */
void RuleAction_RuleCreate(RuleActionWrite *write, const RuleActionInputs *in, DcStr owner,
                           const char *body, uint32_t length);

/* PUT /rules/<id> as legacy's updateRule (http-parity.md). 0 for no such rule. */
int RuleAction_RuleSet(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                       const char *body, uint32_t length);

/* DELETE /rules/<id>: its id. 0 for no such rule. */
int RuleAction_RuleDelete(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id);

/* POST /schedules as legacy's createSchedule (http-parity.md): its id, or its refusal. */
void RuleAction_ScheduleCreate(RuleActionWrite *write, const RuleActionInputs *in,
                               const char *body, uint32_t length);

/* PUT /schedules/<id> as legacy's setScheduleAttributes (http-parity.md). 0 for no such
   schedule. */
int RuleAction_ScheduleSet(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                           const char *body, uint32_t length);

/* DELETE /schedules/<id>: legacy's success of "/schedules/<id> deleted.". 0 for no such schedule. */
int RuleAction_ScheduleDelete(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id);

/* PUT /config's permitjoin and unlock as legacy's putConfig takes them (http-parity.md). */
void RuleAction_Config(RuleActionWrite *write, const RuleActionInputs *in, const char *body,
                       uint32_t length);

/* PUT /sensors/<id>/config as legacy's changeSensorConfig (http-parity.md): each key its success or
   its error. 0 for no such sensor. */
int RuleAction_SensorConfig(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                            const char *body, uint32_t length);

/* PUT /sensors/<id> as legacy's changeSensor (http-parity.md). 0 for no such sensor. */
int RuleAction_SensorSet(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                      const char *body, uint32_t length);

/* PUT /sensors/<id>/state as legacy's changeSensorState (http-parity.md). 0 for no such sensor. */
int RuleAction_SensorState(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                           const char *body, uint32_t length);

/* POST /sensors as legacy's createSensor, a CLIP sensor made, or of a body of no key its
   searchNewSensors (http-parity.md). */
void RuleAction_SensorCreate(RuleActionWrite *write, const RuleActionInputs *in,
                             const char *body, uint32_t length);

/* DELETE /sensors/<id> as legacy's deleteSensor (http-parity.md). 0 for no such sensor. */
int RuleAction_SensorDelete(RuleActionWrite *write, const RuleActionInputs *in, uint16_t id,
                            const char *body, uint32_t length);

/* The write route names for method carried out: 1, its answers and status in write; 0 for a GET, a
   method not the path's, or an object not there. key: the owner of a rule POST /rules makes. */
int RuleAction_Write(RuleActionWrite *write, const RuleActionInputs *in,
                     const ApiRoute *route, HttpMethod method, DcStr key, DcStr body);

/* 1 when route's object is there: its light, sensor, group, scene, rule or schedule; of a list or
   the config, 1. */
int RuleAction_IsThere(const RuleActionInputs *in, const ApiRoute *route);

/* A rule's or a schedule's action, its address with /api/<key> or none, routed as REST routes a
   call: 1 when legacy answers it 200, as its triggerRule asks to go on. */
int RuleAction_Run(RuleActionWrite *write, const RuleActionInputs *in,
                   DcStr address, DcStr method, DcStr body);

#endif /* RULE_ACTION_H */
