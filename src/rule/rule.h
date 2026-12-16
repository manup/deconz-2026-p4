/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef RULE_H
#define RULE_H

/* Rules as deCONZ v2 keeps and runs them: conditions on items, each an address, an operator
   and a value, and actions, each a REST call, run in order when every condition holds and
   the item an event is of triggers the rule. The sink reads an item and runs an action; a
   rule's actions run after the event, at the next turn, never within it. A tick each second
   while a rule waits on time, none otherwise. Each rule's conditions and actions are kept as
   the JSON deCONZ v2 writes in its rules table. Pure: the time is the caller's, seconds
   since 1970. */

#include <stdint.h>
#include "dc_digest.h"
#include "dc_id_set.h"
#include "dc_status.h"
#include "dc_sizes.h"
#include "dc_str.h"
#include "dc_text_pool.h"
#include "dc_time.h"
#include "json_parse.h"
#include "model_db.h"

#define RULE_MAX DC_SIZES_RULES
#define RULE_CONDITIONS_MAX 8
#define RULE_ACTIONS_MAX 8
#define RULE_POOL_BYTES DC_SIZES_RULE_TEXT_BYTES  /* every rule's conditions and actions as JSON */
#define RULE_TEXT_MAX DC_SIZES_RULE_TEXT_MAX
#define RULE_BODY_MAX 512u                  /* an action's body as it is written */
#define RULE_NAME_MAX 64                    /* deCONZ v2's MAX_RULE_NAME_LENGTH */
#define RULE_OWNER_MAX 40                   /* the key that made it */
#define RULE_ITEM_NAME_MAX 40               /* "state/buttonevent" and its like */
#define RULE_UNIQUEID_MAX 40                /* "00:15:8d:00:01:0f:fd:66-01-0402" */

typedef enum RuleOp
{
    RULE_OP_NONE = 0,
    RULE_OP_EQ = 1,
    RULE_OP_NE = 2,
    RULE_OP_GT = 3,
    RULE_OP_LT = 4,
    RULE_OP_DX = 5,
    RULE_OP_DDX = 6,
    RULE_OP_STABLE = 7,
    RULE_OP_IN = 8,
    RULE_OP_NOT_IN = 9
} RuleOp;

typedef enum RuleResource
{
    RULE_RESOURCE_SENSOR = 1,
    RULE_RESOURCE_LIGHT = 2,
    RULE_RESOURCE_GROUP = 3,
    RULE_RESOURCE_CONFIG = 4
} RuleResource;

/* An item a condition names, or an event is of. */
typedef struct RuleItemRef
{
    uint8_t resource;                       /* RuleResource */
    uint16_t id;                            /* the sensor's, light's or group's REST id; 0: by uniqueId */
    char name[RULE_ITEM_NAME_MAX];
    char uniqueId[RULE_UNIQUEID_MAX];       /* a sensor or light named by its uniqueid */
} RuleItemRef;

/* 0 when name does not fit. */
int RuleItemRef_Init(RuleItemRef *ref, RuleResource resource, uint16_t id, DcStr name);

/* What the sink tells of an item. */
typedef struct RuleItem
{
    uint8_t hasItem;                        /* the resource has the item: else its condition does not hold */
    uint8_t isSet;
    int64_t number;                         /* a bool 0 or 1 */
    int64_t setAtS;                         /* its last set, deCONZ v2's lastSet */
    int64_t changedAtS;
    uint8_t isSensorOff;                    /* a sensor's config/on false: its conditions do not hold */
} RuleItem;

typedef struct RuleCondition
{
    uint8_t op;                             /* RuleOp */
    uint8_t week;                           /* in and not in: their weekdays, 127 all */
    RuleItemRef ref;
    int64_t number;                         /* eq, ne, gt, lt */
    uint32_t seconds;                       /* ddx and stable */
    uint32_t start;                         /* in and not in: the window's seconds of the day */
    uint32_t end;
} RuleCondition;

typedef struct Rule
{
    uint16_t id;                            /* 0: a free entry */
    uint8_t isEnabled;
    uint8_t isDeleted;                      /* its row to delete, then the entry freed */
    uint8_t isSaveDue;
    uint8_t isNew;                          /* its row not written yet: its owner with it */
    uint8_t isPending;                      /* to fire at the next turn */
    uint8_t isUnreadable;                   /* a kept condition p4 cannot read: never fired */
    uint8_t conditionCount;
    RuleCondition conditions[RULE_CONDITIONS_MAX];
    int32_t periodicMs;
    uint32_t timesTriggered;
    int64_t lastTriggeredS;                 /* 0: none */
    char name[RULE_NAME_MAX * 2 + 1];
    char owner[RULE_OWNER_MAX];             /* this run's: a kept row's is never read */
    char created[DC_TIME_TEXT_LENGTH + 1];
    char etag[DC_FNV1A_HEX_LENGTH + 1];
} Rule;

/* A rule as a call gives it, each key the call has: its conditions and actions as deCONZ v2's
   Json::serialize writes them, each condition and action checked (Rules_CheckConditions,
   Rules_CheckActions). */
typedef struct RuleInput
{
    uint8_t hasName;
    char name[RULE_NAME_MAX * 2 + 1];
    uint8_t hasStatus;
    uint8_t isEnabled;
    uint8_t hasPeriodic;
    int32_t periodicMs;
    DcStr conditions;                       /* none: length 0 */
    DcStr actions;
} RuleInput;

/* Why a condition or an action was refused. */
typedef enum RuleRefusal
{
    RULE_REFUSED_NONE = 0,
    RULE_REFUSED_CONDITION = 1,             /* one deCONZ v2 marks invalid, or of a resource or item there is not */
    RULE_REFUSED_ACTION_RESOURCE = 2,       /* of a resource deCONZ v2 takes not, a webhook's among them */
    RULE_REFUSED_ACTION_METHOD = 3,         /* neither PUT, POST, DELETE nor GET */
    RULE_REFUSED_ACTION_BODY = 4,           /* no object */
    RULE_REFUSED_ACTION_BODY_LONG = 5       /* longer than RULE_BODY_MAX */
} RuleRefusal;

typedef struct RuleSink
{
    /* the item ref names: 0 when its resource is not there, else 1 and *out, its hasItem 0 for an
       item the resource has not */
    int (*item)(void *context, const RuleItemRef *ref, RuleItem *out);
    /* the REST id of the sensor or light of a uniqueid; 0 for none */
    uint16_t (*idOf)(void *context, uint8_t resource, const char *uniqueId);
    /* an action run: its whole address with the owner's key, its method and body; 1 when it
       was answered 200 */
    int (*act)(void *context, DcStr address, DcStr method, DcStr body);
    DcTimeUtcOffset offset;                 /* the local zone, of config/localtime */
    void *offsetContext;
    void *context;
} RuleSink;

typedef struct RuleStats
{
    uint32_t fired;
    uint32_t refused;                       /* an action not answered 200 */
    uint32_t full;                          /* no entry or no room in the pool */
    uint32_t tooLong;                       /* a text of RULE_TEXT_MAX or longer, not kept */
} RuleStats;

typedef struct Rules
{
    Rule entries[RULE_MAX];
    char pool[RULE_POOL_BYTES];
    DcTextSlot slots[RULE_MAX * 2];         /* each rule's conditions and actions as JSON, by its entry */
    DcTextPool texts;
    int64_t tickS;                          /* the last tick's, of ddx, in and not in */
    RuleSink sink;
    RuleStats stats;
    DcIdSet held;                           /* ids given or read in this run */
} Rules;

void Rules_Init(Rules *rules, const RuleSink *sink);

const Rule *Rules_Find(const Rules *rules, uint16_t id);
DcStr Rules_Conditions(const Rules *rules, const Rule *rule);
DcStr Rules_Actions(const Rules *rules, const Rule *rule);

/* A call's list of conditions checked as deCONZ v2's createRule checks them: each one it reads
   as a RuleCondition, of a resource there is with its item. RULE_REFUSED_NONE, or the refusal
   and *index the condition's. */
RuleRefusal Rules_CheckConditions(const Rules *rules, JsonParse *json, JsonParseRef list, uint32_t *index);

/* A call's list of actions checked as deCONZ v2's createRule checks them: each of a resource it
   takes but a webhook, a method of PUT, POST, DELETE or GET, and a body of an object.
   RULE_REFUSED_NONE, or the refusal and *index the action's. */
RuleRefusal Rules_CheckActions(JsonParse *json, JsonParseRef list, uint32_t *index);

/* A rule made of input, which has every key but status and periodic, its id the lowest from 1
   not given or read in this run; owner the key that made it. Its id, or 0 when there is no entry, no id or no
   room for its texts. */
uint16_t Rules_Make(Rules *rules, const RuleInput *input, DcStr owner, int64_t nowS);

/* The rule's keys input has set. 0 for no such rule, or no room for its texts. */
int Rules_Set(Rules *rules, uint16_t id, const RuleInput *input, int64_t nowS);

/* DELETE /rules/<id>: its row to be deleted. 0 for none. */
int Rules_Delete(Rules *rules, uint16_t id);

Rule *Rules_NextSaveDue(Rules *rules);
/* The rule's row with the store: none due; a deleted one's entry free. */
void Rules_Saved(Rules *rules, Rule *rule);

/* A rule's row in zll.db's rules table as deCONZ v2 writes it, its texts copied out of the rules'
   pool into the row's own. */
typedef struct RuleDbRow
{
    ModelDbRuleRow row;
    char name[RULE_NAME_MAX * 2 + 1];
    char created[DC_TIME_TEXT_LENGTH + 1];
    char etag[DC_FNV1A_HEX_LENGTH + 1];
    char lastTriggered[DC_TIME_TEXT_LENGTH + 1];
    char owner[RULE_OWNER_MAX];
    char conditions[RULE_TEXT_MAX + 1];
    char actions[RULE_TEXT_MAX + 1];
} RuleDbRow;

void Rules_ToDbRow(const Rules *rules, const Rule *rule, RuleDbRow *out);

/* A row of deCONZ v2's rules table taken back: its columns but the owner, which is never read. */
int Rules_Restore(Rules *rules, uint16_t id, DcStr name, DcStr created, DcStr status, int32_t periodicMs,
                  uint32_t timesTriggered, DcStr conditions, DcStr actions);

/* The ids rows hold not given in this run, whether their rows are taken back or not. */
void Rules_HoldIds(Rules *rules, const DcIdSet *ids);

/* Every rules row zll.db kept, after the REST ids, which conditions by uniqueid look up. */
void Rules_RestoreDb(Rules *rules, const ModelDbRules *loaded);

/* An item set: the rules it triggers whose conditions hold, to fire at the next turn. */
void Rules_OnItem(Rules *rules, const RuleItemRef *ref, int64_t number, int64_t previous, int64_t nowS);

/* The rules due fired, their actions run; a tick of config/localtime for the rules that wait
   on time. */
void Rules_Turn(Rules *rules, int64_t nowS);

/* 1 and *atS when a rule waits: one pending now, or the next tick. */
int Rules_NextDeadline(const Rules *rules, int64_t nowS, int64_t *atS);

#endif /* RULE_H */
