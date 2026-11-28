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
   given to the behaviour that owns it (docs/internal/layers-plan.md): PUT /lights/<id>/state
   as legacy's setLightState makes it, PUT /groups/<id>/action as its setGroupState, a client's
   call and a rule's or a schedule's action alike. Any other write is the runner's, the REST
   API's routes, until its write is mapped (docs/internal/rules-plan.md). Pure: the caller's
   workspace, the model read through the caller's pointers. */

#include <stdint.h>
#include "dc_str.h"
#include "device.h"
#include "json_keys.h"
#include "model.h"

#define RULE_ACTION_ANSWERS_MAX (JSON_KEYS_MAX + 4)   /* a write's answers: its keys' and one more */
#define RULE_ACTION_TEXT_MAX 160                       /* an answer's description */
#define RULE_ACTION_COMMANDS_MAX 4                     /* on, bri, ct, off */

typedef enum RuleActionKind
{
    RULE_ACTION_OTHER = 0,                  /* the runner's */
    RULE_ACTION_LIGHT_STATE = 1,            /* PUT /lights/<id>/state */
    RULE_ACTION_GROUP = 2                   /* PUT /groups/<id>/action */
} RuleActionKind;

/* The write of address and method, legacy's /api/<key> before its resource or none: its kind,
   *id its light's or group's id, 0 the All group's. */
RuleActionKind RuleAction_Kind(DcStr address, DcStr method, uint16_t *id);

/* One answer of a write, in legacy's order: a key's error, or the success of what it set; key 0
   the state's or the action's own. */
typedef struct RuleActionAnswer
{
    uint8_t isError;
    uint8_t isBool;                         /* a success's value a bool, else a number */
    uint32_t type;                          /* an error's, as legacy's errorToMap names it */
    const char *key;
    int64_t value;
    char description[RULE_ACTION_TEXT_MAX];
} RuleActionAnswer;

typedef enum RuleActionResult
{
    RULE_ACTION_MADE = 0,                   /* its commands, and its answers once they are sent */
    RULE_ACTION_NOT_FOUND = 1,              /* no such light or group */
    RULE_ACTION_REFUSED = 2,                /* nothing to send: its answers say why */
    RULE_ACTION_INVALID_JSON = 3
} RuleActionResult;

/* One write: what it takes and makes, the caller's. */
typedef struct RuleActionWrite
{
    const Model *model;
    const Devices *devices;
    JsonKeys keys;
    uint32_t answerCount;
    RuleActionAnswer answers[RULE_ACTION_ANSWERS_MAX];
    uint32_t commandCount;
    DeviceCommandIn commands[RULE_ACTION_COMMANDS_MAX];
    DeviceTarget params[RULE_ACTION_COMMANDS_MAX * 2];
    uint32_t paramCount;
    uint32_t successes[RULE_ACTION_COMMANDS_MAX];  /* each command's answer */
    const ModelDevice *device;              /* a light's, and its sub-device */
    uint32_t resource;
    uint16_t address;                       /* a group's */
    uint32_t transitionMs;                  /* its lights read back after it */
    ModelGroupAction action;                /* its action once sent */
} RuleActionWrite;

/* PUT /lights/<id>/state as legacy's setLightState: a light not known; one not reachable and a
   body of no keys refused as legacy's, its answer the error; else each key checked, its error in
   a QMap's order of the keys, then the light's commands of the good ones (on, bri, ct, off,
   transitiontime a parameter of bri and ct), each key's success in legacy's order. Legacy's keys
   p4 has no command for yet are not available. */
RuleActionResult RuleAction_LightState(RuleActionWrite *write, const Model *model, const Devices *devices, uint16_t id,
                                       const char *body, uint32_t length);

/* The light's request refused: each command's answer legacy's bridge busy. */
void RuleAction_LightBusy(RuleActionWrite *write);

/* PUT /groups/<id>/action as legacy's setGroupState, for the keys /lights serves (on, bri, ct,
   transitiontime) and toggle: each key checked first, the first fault alone, refused; else one
   groupcast of each command and the group's action, each key's success. Legacy's All group,
   id 0, only when it is kept (--all-group). */
RuleActionResult RuleAction_GroupAction(RuleActionWrite *write, const Model *model, uint16_t id, const char *body,
                                        uint32_t length);

/* Where a rule's or a schedule's action goes: a light's commands, a group's groupcast, and the
   runner for any other write. */
typedef struct RuleActionSink
{
    /* the light's commands asked in one request: its id, 0 when refused */
    uint32_t (*requestLight)(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                             uint32_t count);
    /* the commands groupcast through a member, its lights read back after transitionMs */
    DeviceRefusal (*actGroup)(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                              uint32_t transitionMs, const ModelGroupAction *action);
    /* any other write, as the REST API answers it: 1 when it answered 200 */
    int (*run)(void *context, DcStr address, DcStr method, DcStr body);
    void *context;
} RuleActionSink;

/* A rule's or a schedule's action run: 1 when legacy would answer it 200, as its triggerRule
   asks to go on. */
int RuleAction_Run(RuleActionWrite *write, const Model *model, const Devices *devices, const RuleActionSink *sink,
                   DcStr address, DcStr method, DcStr body);

#endif /* RULE_ACTION_H */
