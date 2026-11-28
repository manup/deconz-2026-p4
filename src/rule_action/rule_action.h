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

/* A write as legacy has one, an address, a method and a body, made a typed action once and
   given to the behaviour that owns it through one sink (docs/internal/layers-plan.md): a
   client's call and a rule's or a schedule's action alike. Each write gives legacy's answers,
   its errors and its successes with their values, and the status legacy answers it with, which
   a rule's next action depends on; the REST API writes them out. Its writes are every write of
   the API's but /devices', listed in docs/internal/rules-plan.md §6. Pure: the caller's
   workspace, the model read through the caller's pointers. */

#include <stdint.h>
#include "dc_str.h"
#include "device.h"
#include "http_parse.h"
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
   schedule's action. */
typedef struct RuleActionSink
{
    /* the light's commands asked in one request: its id, 0 when refused */
    uint32_t (*requestLight)(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                             uint32_t count);
    /* the commands groupcast through a member, its lights read back after transitionMs, the
       group's action set to *action; DEVICE_REFUSED_NONE when sent */
    DeviceRefusal (*actGroup)(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                              uint32_t transitionMs, const ModelGroupAction *action);
    /* a group's (model_group.h, Group_*): made, its address or 0; a text or hidden set; a light added
       (0 at its groups' limit) or removed; deleted with its scenes */
    uint16_t (*makeGroup)(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId);
    int (*setGroupText)(void *context, uint16_t address, ModelGroupField field, DcStr text);
    int (*setGroupHidden)(void *context, uint16_t address, int isHidden);
    int (*addLight)(void *context, uint16_t lightId, uint16_t address);
    int (*removeLight)(void *context, uint16_t lightId, uint16_t address);
    DcStatus (*deleteGroup)(void *context, uint16_t address);
    /* a group's scenes (Group_Scene*): made, its id or 0; stored again; recalled; named; deleted */
    uint8_t (*makeScene)(void *context, uint16_t address, uint8_t id, DcStr name);
    int (*storeScene)(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt);
    int (*recallScene)(void *context, uint16_t address, uint8_t id);
    int (*nameScene)(void *context, uint16_t address, uint8_t id, DcStr name);
    int (*deleteScene)(void *context, uint16_t address, uint8_t id);
    /* a sensor's: the device layer's word on an item, a request of its items, the client's set */
    int (*isWritten)(void *context, const ModelItem *item);
    int (*isFromDevice)(void *context, const ModelItem *item);
    uint32_t (*requestItems)(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                             uint32_t count, DeviceRefusal *refusal);
    ModelItemResult (*setItem)(void *context, uint64_t ieee, uint32_t resource, const char *name,
                               const ModelValue *value);
    /* a virtual sensor's (model_virtual.h) */
    ModelItemResult (*setVirtual)(void *context, uint16_t id, const char *name, const ModelValue *value);
    ModelItemResult (*nameVirtual)(void *context, uint16_t id, DcStr name);
    uint16_t (*addVirtual)(void *context, DcStr type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                           DcStr swVersion);
    DcStatus (*deleteVirtual)(void *context, uint16_t id);
    /* a device's sensor deleted alone, or its whole device */
    DcStatus (*hideSensor)(void *context, uint64_t ieee, uint32_t resource);
    DcStatus (*deleteDevice)(void *context, uint64_t ieee);
    /* joining opened for seconds, 0 closing it; the gateway unlocked for seconds, keys made from any
       host until */
    DcStatus (*permitJoin)(void *context, uint32_t seconds);
    void (*unlock)(void *context, uint32_t seconds);
    /* joining opened for a search of seconds, as legacy's searchNewSensors */
    DcStatus (*search)(void *context, uint32_t seconds);
    /* the rules (rule.h): read; made, its id or 0; set, 0 for none or no room; deleted, 0 for none */
    const Rules *(*rules)(void *context);
    uint16_t (*makeRule)(void *context, const RuleInput *input, DcStr owner);
    int (*setRule)(void *context, uint16_t id, const RuleInput *input);
    int (*deleteRule)(void *context, uint16_t id);
    /* the schedules (schedule.h): read; made of a body, its id or 0 and *fault; set, 0 for none;
       deleted */
    const Schedules *(*schedules)(void *context);
    uint16_t (*makeSchedule)(void *context, const char *body, uint32_t length, ScheduleFault *fault);
    int (*setSchedule)(void *context, uint16_t id, const char *body, uint32_t length, ScheduleSetResult *out);
    int (*deleteSchedule)(void *context, uint16_t id);
    void *context;
} RuleActionSink;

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
    const Model *model;
    const Devices *devices;
    const RuleActionSink *sink;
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

/* PUT /lights/<id>/state as legacy's setLightState: one not reachable, a body of no JSON or of
   no keys answered as legacy's; else each key checked, its error in a QMap's order of the keys,
   then the light's commands of the good ones (on, bri, ct, off, transitiontime a parameter of
   bri and ct) asked in one request, each key's success in legacy's order, or its bridge busy
   when the request is refused. Legacy's keys p4 has no command for yet are not available. 0 for
   no such light. */
int RuleAction_LightState(RuleActionWrite *write, const Model *model, const Devices *devices,
                          const RuleActionSink *sink, uint16_t id, const char *body, uint32_t length);

/* PUT /groups/<id>/action as legacy's setGroupState, for the keys /lights serves (on, bri, ct,
   transitiontime) and toggle: each key checked first, the first fault alone, 400; else one
   groupcast of each command, the group's action set, each key's success; refused, 503. 0 for no
   such group, legacy's All group at 0 among them unless it is kept (--all-group). */
int RuleAction_GroupAction(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length);

/* POST /groups as legacy's createGroup: a group named name (required, 5; a string of 1 to 32
   characters, else 7), of type LightGroup, Luminaire, Lightsource or Room (7 for another), a
   Room's class, a uniqueid of 11 or 14 characters (7 for another), at the lowest address no group
   holds; its id; the table full 301. */
void RuleAction_GroupCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, const char *body,
                            uint32_t length);

/* PUT /groups/<id> as legacy's setGroupAttributes: name (at most 32, trimmed), hidden, class (a
   Room's), lights (its lights after the call: those listed added, others removed), Phoscon's
   lists, each key's success; a light not known its error and no success of lights, none removed;
   a light at its groups' limit 302 beside the success; a bad value the first fault alone, 400. 0
   for no such group, a deleted one among them. */
int RuleAction_GroupSet(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                        const char *body, uint32_t length);

/* DELETE /groups/<id> as legacy's deleteGroup: deleted, its lights removed from it. 0 for no such
   group, legacy's All group among them. */
int RuleAction_GroupDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id);

/* POST /groups/<id>/scenes as legacy's createScene: a scene of its lights, named (at most 32, not
   another's of the group), at id or the lowest free; its id. 0 for no such group. */
int RuleAction_SceneCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length);

/* A scene of the group of id, of sceneText, its id, or for a recall next or prev among its scenes
   after the last recalled: named, stored again (transitiontime), recalled or deleted, each as
   legacy's. 0 for no such group or scene. */
int RuleAction_Scene(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                     DcStr sceneText, RuleActionSceneCall call, const char *body, uint32_t length);

/* POST /rules as legacy's createRule: name (1 to 64), 1 to 8 conditions and actions (5, 11),
   status, periodic; actions of a resource legacy takes (608), a method of PUT, POST, DELETE or
   GET (7), a body of JSON (2), no webhook (608); conditions of an item there is (607); owner the
   key that makes it; each error legacy's first in its order; its id, the engine full 601. */
void RuleAction_RuleCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, DcStr owner,
                           const char *body, uint32_t length);

/* PUT /rules/<id> as legacy's updateRule: a key it has not (6), then POST's checks of each key
   given; status enabled without it, as legacy's; one success holding each key's value as given,
   periodic none. 0 for no such rule. */
int RuleAction_RuleSet(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                       const char *body, uint32_t length);

/* DELETE /rules/<id>: its row to be deleted, its id. 0 for no such rule. */
int RuleAction_RuleDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id);

/* POST /schedules as legacy's createSchedule (Schedules_Make): its id, or its refusal as legacy's
   errorToMap names it: invalid JSON (2), a command or time missing (5), a bad command or time (7);
   p4's list full, which legacy has not, 502. */
void RuleAction_ScheduleCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                               const char *body, uint32_t length);

/* PUT /schedules/<id> as legacy's setScheduleAttributes (Schedules_Set): each key's success at
   /schedules/<id>/<key>, its value as given, or its error (7), 400 with one; a time refused last,
   at /schedules; 503 when the schedule had no room. 0 for no such schedule. */
int RuleAction_ScheduleSet(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length);

/* DELETE /schedules/<id>: its row to be deleted; legacy's success of "/schedules/<id> deleted.". 0
   for no such schedule. */
int RuleAction_ScheduleDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id);

/* PUT /config as legacy's putConfig takes permitjoin (0 to 254) and unlock (0 to 600): each
   checked in its turn, the first fault answered alone; joining refused, 503; else a success of
   each, permitjoin's first. */
void RuleAction_Config(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, const char *body,
                       uint32_t length);

/* PUT /sensors/<id>/config as legacy's changeSensorConfig: each key in a QMap's order its success
   or its error, 200 all the same: config/<key> not on the sensor not available; a key the
   device's DDF writes asked of the device; one the device reports, or read only, not
   modifiable; any other set as the client's. A virtual sensor's every config item set. 0 for no
   such sensor. */
int RuleAction_SensorConfig(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                            const char *body, uint32_t length);

/* PUT /sensors/<id> as legacy's changeSensor: name (1 to 32), config's keys as PUT …/config's;
   any other key refused alone, 400, mode and a key the sensor has not modifiable. 0 for no such
   sensor. */
int RuleAction_SensorSet(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                      const char *body, uint32_t length);

/* PUT /sensors/<id>/state as legacy's changeSensorState: a virtual sensor's every state item, a
   device's buttonevent; a key not taken refused alone, 400; else one success of each key set. 0
   for no such sensor. */
int RuleAction_SensorState(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length);

/* POST /sensors as legacy's createSensor and, of no body, its searchNewSensors: a CLIP sensor
   made of its keys, its state and config checked first and set, or joining opened for a search. */
void RuleAction_SensorCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                             const char *body, uint32_t length);

/* DELETE /sensors/<id> as legacy's deleteSensor: a virtual sensor deleted, a device's hidden
   alone, or with reset its whole device. 0 for no such sensor. */
int RuleAction_SensorDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                            const char *body, uint32_t length);

/* What a path of legacy's API names, lights, sensors, groups and their scenes, rules, schedules and
   the config, in the one table of its paths a client's call and a rule's action are routed by, as
   legacy's rule actions are requests to the same handlers. */
typedef enum RuleActionRouteKind
{
    RULE_ACTION_ROUTE_NONE = 0,         /* no path of these */
    RULE_ACTION_ROUTE_LIGHTS,           /* GET /lights */
    RULE_ACTION_ROUTE_LIGHT,            /* GET /lights/<id> */
    RULE_ACTION_ROUTE_LIGHT_STATE,      /* PUT /lights/<id>/state */
    RULE_ACTION_ROUTE_SENSORS,          /* GET and POST /sensors */
    RULE_ACTION_ROUTE_SENSORS_NEW,      /* GET /sensors/new */
    RULE_ACTION_ROUTE_SENSOR,           /* GET, PUT and DELETE /sensors/<id> */
    RULE_ACTION_ROUTE_SENSOR_STATE,     /* PUT /sensors/<id>/state */
    RULE_ACTION_ROUTE_SENSOR_CONFIG,    /* PUT /sensors/<id>/config */
    RULE_ACTION_ROUTE_GROUPS,           /* GET and POST /groups */
    RULE_ACTION_ROUTE_GROUP,            /* GET, PUT and DELETE /groups/<id> */
    RULE_ACTION_ROUTE_GROUP_ACTION,     /* PUT /groups/<id>/action */
    RULE_ACTION_ROUTE_SCENES,           /* GET and POST /groups/<id>/scenes */
    RULE_ACTION_ROUTE_SCENE,            /* GET, PUT and DELETE …/scenes/<sid> */
    RULE_ACTION_ROUTE_SCENE_STORE,      /* PUT …/scenes/<sid>/store */
    RULE_ACTION_ROUTE_SCENE_RECALL,     /* PUT …/scenes/<sid>/recall, <sid> next and prev too */
    RULE_ACTION_ROUTE_RULES,            /* GET and POST /rules */
    RULE_ACTION_ROUTE_RULE,             /* GET, PUT and DELETE /rules/<id> */
    RULE_ACTION_ROUTE_SCHEDULES,        /* GET and POST /schedules */
    RULE_ACTION_ROUTE_SCHEDULE,         /* GET, PUT and DELETE /schedules/<id> */
    RULE_ACTION_ROUTE_CONFIG            /* GET and PUT /config */
} RuleActionRouteKind;

/* A path routed: what it names, whether the method is the path's (PATCH as PUT where legacy takes
   it), and its ids as written and read. */
typedef struct RuleActionRoute
{
    RuleActionRouteKind kind;
    int isMethodKnown;
    DcStr idText;                       /* the path's id as written; a sensor's, its id or uniqueid */
    int hasId;                          /* idText an id, 0 to 65535 */
    uint16_t id;                        /* 0 for none: legacy's All group */
    DcStr sceneText;                    /* the path's scene as written: an id, next or prev */
    int hasScene;                       /* sceneText a scene's id, 0 to 255 */
    uint8_t scene;
} RuleActionRoute;

/* What the path of resource and the count parts after it names for method; *out always written. */
void RuleAction_Route(DcStr resource, const DcStr *parts, uint32_t count, HttpMethod method, RuleActionRoute *out);

/* The write route names for method carried out: 1, write its answers and status; 0 for a GET, a
   method not the path's, or an object not there, legacy's not available. key: the owner of a rule
   POST /rules makes. */
int RuleAction_Write(RuleActionWrite *write, const Model *model, const Devices *devices, const RuleActionSink *sink,
                     const RuleActionRoute *route, HttpMethod method, DcStr key, DcStr body);

/* A rule's or a schedule's action, its address legacy's /api/<key> before its resource or none:
   run as the REST API runs the write, a GET answered as its handlers answer one; 1 when legacy
   answers it 200, as its triggerRule asks to go on. A write of no resource the API has, or not of
   its method, is legacy's 404 or 405: 0. */
int RuleAction_Run(RuleActionWrite *write, const Model *model, const Devices *devices, const RuleActionSink *sink,
                   DcStr address, DcStr method, DcStr body);

#endif /* RULE_ACTION_H */
