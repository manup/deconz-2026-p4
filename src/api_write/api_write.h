/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef API_WRITE_H
#define API_WRITE_H

/* What a call of the REST API does, for a client and for a rule's or a schedule's action alike:
   every write but /devices', as deCONZ v2 makes it, its effects through a sink and its answers given
   back. Pure. */

#include <stdint.h>
#include "dc_sizes.h"
#include "dc_str.h"
#include "device.h"
#include "api_path.h"
#include "api_state.h"
#include "json_keys.h"
#include "model.h"
#include "rule.h"
#include "schedule.h"
#include "alarm.h"

#define API_WRITE_ANSWERS_MAX (DC_SIZES_DEVICES * 2 + 40)  /* a write's answers: a group's lights each an error, and its other keys */
#define API_WRITE_ADDRESS_MAX 96
#define API_WRITE_TEXT_MAX 320       /* an error's description, a success's value of a key's text escaped */
#define API_WRITE_COMMANDS_MAX 8     /* on, bri, a loop stopped, a colour, a loop, an alert, a loop stopped, off */
#define API_WRITE_PARAMS_MAX (API_WRITE_COMMANDS_MAX * 2)   /* their parameters: xy's three the most */
#define API_WRITE_TOKENS 256         /* a body read whole: a rule's conditions and actions, a list of ids */
#define API_WRITE_NUMBER_MAX 352     /* a double in fixed notation, its longest */
#define API_WRITE_SEARCH_S 60        /* deCONZ v2's gwNetworkOpenDuration: a search's joining */

typedef enum ApiWriteAnswerKind
{
    API_WRITE_ANSWER_SUCCESS = 0,   /* a key set, its address and value; of no address, its value alone */
    API_WRITE_ANSWER_ALSO,          /* a key set of the same change as the success before it, which
                                       deCONZ v2 tells in that one */
    API_WRITE_ANSWER_ERROR,         /* a key or the write refused, its type and description */
    API_WRITE_ANSWER_NONE_SET,      /* a rule's PUT that set no key: deCONZ v2's success of none */
    API_WRITE_ANSWER_NONE_TAKEN     /* a sensor's state of which no key was set: deCONZ v2's empty entry */
} ApiWriteAnswerKind;

typedef struct ApiWriteAnswer
{
    uint8_t kind;                           /* ApiWriteAnswerKind */
    uint32_t type;                          /* an error's, as deCONZ v2's errorToMap names it */
    char address[API_WRITE_ADDRESS_MAX];  /* empty for a success of its value alone */
    char text[API_WRITE_TEXT_MAX];        /* an error's description; a success's value as JSON */
    DcStr valueView;                        /* a success's value held in the write or the body, in
                                               place of text */
} ApiWriteAnswer;

#define API_WRITE_RULE_RAW_MAX 400        /* a rule's name or status as the call wrote it */

/* A rule call's body read: the rule it gives, its lists as deCONZ v2 writes them, and a PUT's name and
   status as written, of its success. */
typedef struct ApiWriteRuleBody
{
    RuleInput input;
    char conditions[RULE_TEXT_MAX];
    char actions[RULE_TEXT_MAX];
    char nameRaw[API_WRITE_RULE_RAW_MAX];
    uint32_t nameRawLength;
    char statusRaw[API_WRITE_RULE_RAW_MAX];
    uint32_t statusRawLength;
} ApiWriteRuleBody;

/* A resource link call's values as deCONZ v2 writes them: a name, a description and recycle views
   into the body, classid and links written again here. */
typedef struct ApiWriteResourceLinkBody
{
    ModelResourceLinkInput input;
    char classid[API_WRITE_NUMBER_MAX];
    char links[MODEL_RESOURCELINK_TEXT_MAX];
} ApiWriteResourceLinkBody;

/* Where a write's effects go: the core's calls, the same for the REST API and for a rule's or a
   schedule's action, each given context as its first argument. Every entry a write reaches is
   required. */
typedef struct ApiWriteSink
{
    /* a sub-device's commands in one request: the request's id, or 0, *refusal and the index of the
       command refused */
    uint32_t (*requestCommands)(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                                uint32_t count, DeviceRefusal *refusal, uint32_t *refused);
    DcStatus (*cancelRequest)(void *context, uint32_t requestId);
    /* the commands groupcast through a member, its lights read back after transitionMs, the
       group's action set to *action; DEVICE_REFUSED_NONE when sent */
    DeviceRefusal (*actGroup)(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                              uint32_t transitionMs, const ModelGroupAction *action);
    /* a group made: its address, 0 when the table is full */
    uint16_t (*makeGroup)(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId);
    int (*setGroupText)(void *context, uint16_t address, ModelGroupField field, DcStr text);
    int (*setGroupHidden)(void *context, uint16_t address, int isHidden);
    /* 0 at the light's groups' limit */
    int (*addLight)(void *context, uint16_t lightId, uint16_t address);
    int (*removeLight)(void *context, uint16_t lightId, uint16_t address);
    /* the group deleted, its scenes with it */
    DcStatus (*deleteGroup)(void *context, uint16_t address);
    /* a group's scene made: its id, 0 when refused */
    uint8_t (*makeScene)(void *context, uint16_t address, uint8_t id, DcStr name);
    int (*storeScene)(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt);
    int (*recallScene)(void *context, uint16_t address, uint8_t id);
    int (*nameScene)(void *context, uint16_t address, uint8_t id, DcStr name);
    int (*deleteScene)(void *context, uint16_t address, uint8_t id);
    /* a sensor's items asked of its device: the request's id, or 0 and *refusal */
    uint32_t (*requestItems)(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                             uint32_t count, DeviceRefusal *refusal);
    /* a sensor's item set as the client's */
    ModelItemResult (*setItem)(void *context, uint64_t ieee, uint32_t resource, const char *name,
                               const ModelValue *value);
    ModelItemResult (*setVirtual)(void *context, uint16_t id, const char *name, const ModelValue *value);
    ModelItemResult (*nameVirtual)(void *context, uint16_t id, DcStr name);
    /* a virtual sensor made: its id, 0 when none fits */
    uint16_t (*addVirtual)(void *context, DcStr type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                           DcStr swVersion);
    DcStatus (*deleteVirtual)(void *context, uint16_t id);
    /* a device's sensor deleted alone */
    DcStatus (*hideSensor)(void *context, uint64_t ieee, uint32_t resource);
    DcStatus (*deleteDevice)(void *context, uint64_t ieee);
    /* a device's or the coordinator's place on the map; DC_ERR_INVALID beyond MODEL_DB_PIN_MAX */
    DcStatus (*pin)(void *context, uint64_t ieee, int isPinned, int32_t x, int32_t y);
    /* joining opened for seconds, 0 closing it */
    DcStatus (*permitJoin)(void *context, uint8_t seconds);
    /* keys made from any host for seconds */
    void (*unlock)(void *context, uint32_t seconds);
    /* joining opened for a search of seconds, as deCONZ v2's searchNewSensors */
    DcStatus (*search)(void *context, uint8_t seconds);
    /* a rule made: its id, 0 when refused */
    uint16_t (*makeRule)(void *context, const RuleInput *input, DcStr owner);
    /* 0 for no such rule, or no room */
    int (*setRule)(void *context, uint16_t id, const RuleInput *input);
    int (*deleteRule)(void *context, uint16_t id);
    /* a schedule made of a body: its id, or 0 and *fault */
    uint16_t (*makeSchedule)(void *context, DcStr body, ScheduleFault *fault);
    int (*setSchedule)(void *context, uint16_t id, DcStr body, ScheduleSetResult *out);
    int (*deleteSchedule)(void *context, uint16_t id);
    /* a resource link made: its id, or 0 and *refusal */
    uint16_t (*makeResourceLink)(void *context, const ModelResourceLinkInput *input, DcStr owner,
                                 ModelResourceLinkRefusal *refusal);
    ModelResourceLinkRefusal (*setResourceLink)(void *context, uint16_t id, const ModelResourceLinkInput *input);
    int (*deleteResourceLink)(void *context, uint16_t id);
    /* the alarm system's calls: its name, 0 when refused; a delay; its code; a mode by its code; a
       device put or removed by its IEEE address, 0 for none */
    int (*setAlarmName)(void *context, DcStr name);
    void (*setAlarmDelay)(void *context, AlarmDelay delay, uint8_t seconds);
    AlarmRefusal (*setAlarmCode)(void *context, DcStr code);
    AlarmRefusal (*armAlarm)(void *context, AlarmMode mode, DcStr code);
    AlarmRefusal (*putAlarmDevice)(void *context, DcStr uniqueId, uint64_t ieee, uint32_t flags);
    int (*removeAlarmDevice)(void *context, uint64_t ieee);
    void *context;
} ApiWriteSink;

typedef struct ApiWriteInputs
{
    ApiState state;
    const ApiWriteSink *sink;
} ApiWriteInputs;

/* One write: what it takes and makes, the caller's. */
typedef struct ApiWrite
{
    const ApiWriteInputs *in;
    uint16_t status;                        /* the HTTP status deCONZ v2 answers */
    uint32_t answerCount;
    ApiWriteAnswer answers[API_WRITE_ANSWERS_MAX];   /* in deCONZ v2's order */
    JsonKeys keys;
    JsonKeys inner;                         /* an object of the body's, a sensor's config or state */
    JsonParseToken tokens[MODEL_RESOURCELINK_TOKENS];   /* a body read whole, or a list of its: a resource
                                                           link's body may take them all, any other write's
                                                           API_WRITE_TOKENS */
    uint32_t commandCount;
    DeviceCommandIn commands[API_WRITE_COMMANDS_MAX];
    DeviceTarget params[API_WRITE_PARAMS_MAX];
    uint32_t paramCount;
    uint32_t successes[API_WRITE_COMMANDS_MAX];  /* each command's success, its index in answers */
    uint8_t isFull;                         /* an answer, a command or a parameter found its pool full: the
                                               commands are not sent */
    ModelRestObject object;                 /* the light or the sensor written */
    uint16_t id;                            /* the light's, sensor's or group's REST id */
    DcStr pathId;                           /* the object's id as the path writes it, its id or its
                                               uniqueid: a light's or a sensor's answers name it so */
    ApiWriteRuleBody rule;
    ScheduleSetResult schedule;             /* a schedule's PUT's keys */
    ApiWriteResourceLinkBody resourceLink;
} ApiWrite;

/* The write of route by method carried out: 1, its answers and status in write. 0, nothing done,
   for a GET, a method the path does not take, or an object not there but a light or an alarm
   system, whose writes answer their own error. key: the owner of what a POST of /rules or
   /resourcelinks makes. */
int ApiWrite_Call(ApiWrite *write, const ApiWriteInputs *in,
                     const ApiRoute *route, HttpMethod method, DcStr key, DcStr body);

/* An answer's value as JSON, or an error's description: its view when it has one, else its text. */
DcStr ApiWrite_AnswerValue(const ApiWriteAnswer *answer);

/* A rule's or a schedule's action, its address with /api/<key> or none, routed as REST routes a
   call: 1 when deCONZ v2 answers it 200, as its triggerRule asks to go on. */
int ApiWrite_Action(ApiWrite *write, const ApiWriteInputs *in,
                   DcStr address, DcStr method, DcStr body);

#endif /* API_WRITE_H */
