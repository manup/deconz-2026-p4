/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_digest.h"
#include "dc_mem.h"
#include "dc_text_pool.h"
#include "json_canon.h"
#include "json_parse.h"
#include "model_rest_id.h"
#include "u_sstream_ex.h"
#include "rule.h"

#define RULE_TOKENS 256                     /* a rule's conditions, or its actions */
#define RULE_TICK_S 1                       /* deCONZ v2's config/localtime tick */

/* a rule's two texts in the pool: its conditions' slot, its actions' the next */
#define RULE_SLOT_CONDITIONS 0
#define RULE_SLOT_ACTIONS 1

void Rules_Init(Rules *rules, const RuleSink *sink)
{
    Dc_memset(rules, 0, sizeof(*rules));
    rules->sink = *sink;
    DcTextPool_Init(&rules->texts, rules->pool, sizeof(rules->pool), rules->slots, RULE_MAX * 2);
}

static uint32_t ruleSlot(const Rules *rules, const Rule *rule, uint32_t which)
{
    return (uint32_t)(rule - rules->entries) * 2 + which;
}

static void ruleFree(Rules *rules, Rule *rule)
{
    DcTextPool_Free(&rules->texts, ruleSlot(rules, rule, RULE_SLOT_CONDITIONS));
    DcTextPool_Free(&rules->texts, ruleSlot(rules, rule, RULE_SLOT_ACTIONS));
    Dc_memset(rule, 0, sizeof(*rule));
}

const Rule *Rules_Find(const Rules *rules, uint16_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < RULE_MAX; i++)
    {
        if (rules->entries[i].id == id && !rules->entries[i].isDeleted)
            return &rules->entries[i];
    }

    return 0;
}

static Rule *ruleFind(Rules *rules, uint16_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < RULE_MAX; i++)
    {
        if (rules->entries[i].id == id && !rules->entries[i].isDeleted)
            return &rules->entries[i];
    }

    return 0;
}

DcStr Rules_Conditions(const Rules *rules, const Rule *rule)
{
    return DcTextPool_Text(&rules->texts, ruleSlot(rules, rule, RULE_SLOT_CONDITIONS));
}

DcStr Rules_Actions(const Rules *rules, const Rule *rule)
{
    return DcTextPool_Text(&rules->texts, ruleSlot(rules, rule, RULE_SLOT_ACTIONS));
}

/* text kept as the rule's conditions or actions; 0 when it is RULE_TEXT_MAX or longer, or the
   pool has no room for it */
static int ruleKeepText(Rules *rules, Rule *rule, uint32_t which, DcStr text)
{
    if (text.length >= RULE_TEXT_MAX)
    {
        rules->stats.tooLong++;
        return 0;
    }

    if (DcTextPool_Keep(&rules->texts, ruleSlot(rules, rule, which), text))
        return 1;

    rules->stats.full++;
    return 0;
}

/* "hh:mm:ss" after prefix, all of text: its seconds; -1 for anything else */
static int32_t ruleClock(const char *text, uint32_t length, const char *prefix)
{
    uint32_t p = Dc_strnlen(prefix, 4);

    if (length < p || Dc_memcmp(text, prefix, p) != 0)
        return -1;

    return DcTime_ClockSeconds(text + p, length - p);
}

/* an address as deCONZ v2's RuleCondition reads it: /sensors/<id>/<item>, /lights/…,
   /groups/…, /config/localtime; 0 for another */
static int ruleAddress(const char *address, uint32_t length, RuleItemRef *ref)
{
    static const uint8_t resources[] = { 0, RULE_RESOURCE_SENSOR, RULE_RESOURCE_LIGHT, RULE_RESOURCE_GROUP };
    ModelRestAddress named;

    Dc_memset(ref, 0, sizeof(*ref));

    if (length == 17 && Dc_memcmp(address, "/config/localtime", 17) == 0)
    {
        ref->resource = RULE_RESOURCE_CONFIG;
        Dc_memcpy(ref->name, "config/localtime", 17);
        return 1;
    }

    if (!ModelRestId_ParseAddress(DcStr_Make(address, length), &named) || named.item.length == 0 ||
        named.item.length >= sizeof(ref->name) || named.uniqueId.length >= sizeof(ref->uniqueId))
        return 0;

    ref->resource = resources[named.kind];
    ref->id = named.id;
    Dc_memcpy(ref->uniqueId, named.uniqueId.text, named.uniqueId.length);
    Dc_memcpy(ref->name, named.item.text, named.item.length);

    /* as deCONZ v2: an old illuminance is lux */
    if (Dc_streq(ref->name, "state/illuminance"))
        Dc_memcpy(ref->name, "state/lux", 10);

    return 1;
}

/* a condition from its object, as deCONZ v2's RuleCondition reads one; 0 for one it marks invalid */
static int ruleCondition(JsonParse *json, JsonParseRef object, RuleCondition *out)
{
    static const char *const ops[] = { "", "eq", "ne", "gt", "lt", "dx", "ddx", "stable", "in", "not in" };
    char address[96];
    char op[8];
    char value[48];
    JsonParseRef ref;
    long number;
    int flag;
    int32_t seconds;
    uint32_t length;
    uint32_t week;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    out->week = 127;

    ref = JsonParse_Member(json, object, "address");

    if (!JsonParse_IsObject(json, object) || ref == JSON_PARSE_NONE ||
        !JsonParse_String(json, ref, address, sizeof(address)) ||
        !ruleAddress(address, Dc_strnlen(address, sizeof(address)), &out->ref))
        return 0;

    ref = JsonParse_Member(json, object, "operator");

    if (ref == JSON_PARSE_NONE || !JsonParse_String(json, ref, op, sizeof(op)))
        return 0;

    for (i = 1; i < sizeof(ops) / sizeof(ops[0]); i++)
    {
        if (Dc_streq(op, ops[i]))
            out->op = (uint8_t)i;
    }

    if (out->op == RULE_OP_NONE)
        return 0;

    ref = JsonParse_Member(json, object, "value");

    if (out->op == RULE_OP_DX)
        return 1;

    if (ref == JSON_PARSE_NONE)
        return 0;

    /* a number or a bool as it is */
    if (JsonParse_Long(json, ref, &number))
    {
        out->number = number;
        return out->op <= RULE_OP_LT;
    }

    if (JsonParse_Bool(json, ref, &flag))
    {
        out->number = flag;
        return out->op <= RULE_OP_LT;
    }

    if (!JsonParse_String(json, ref, value, sizeof(value)))
        return 0;

    length = Dc_strnlen(value, sizeof(value));

    if (out->op == RULE_OP_DDX || out->op == RULE_OP_STABLE)
    {
        seconds = ruleClock(value, length, "PT");
        out->seconds = (uint32_t)seconds;
        return seconds >= 0;
    }

    /* [W<bbb>/]Thh:mm:ss/Thh:mm:ss, of config/localtime alone */
    if (out->op == RULE_OP_IN || out->op == RULE_OP_NOT_IN)
    {
        const char *at = value;

        if (out->ref.resource != RULE_RESOURCE_CONFIG)
            return 0;

        if (value[0] == 'W')
        {
            for (week = 0, i = 1; i < length && value[i] >= '0' && value[i] <= '9' && i < 4; i++)
                week = week * 10 + (uint32_t)(value[i] - '0');

            if (i == 1 || week > 127 || i >= length || value[i] != '/')
                return 0;

            out->week = (uint8_t)week;
            at = value + i + 1;
            length -= i + 1;
        }

        if (length != 19 || at[9] != '/')
            return 0;

        seconds = ruleClock(at, 9, "T");
        out->start = (uint32_t)seconds;

        if (seconds < 0)
            return 0;

        seconds = ruleClock(at + 10, 9, "T");
        out->end = (uint32_t)seconds;
        return seconds >= 0;
    }

    if (Dc_streq(value, "true") || Dc_streq(value, "false"))
    {
        out->number = Dc_streq(value, "true");
        return out->op <= RULE_OP_LT;
    }

    /* deCONZ v2's toInt: the whole string a whole number */
    number = 0;
    flag = value[0] == '-';

    for (i = (uint32_t)flag; i < length && value[i] >= '0' && value[i] <= '9'; i++)
        number = number * 10 + (value[i] - '0');

    if (i != length || length == (uint32_t)flag)
        return 0;

    if (flag)
        number = -number;

    out->number = number;
    return out->op <= RULE_OP_LT;
}

/* a condition named by a uniqueid given its REST id; 0 when no sensor or light has it */
static int ruleResolve(const Rules *rules, RuleItemRef *ref)
{
    if (ref->uniqueId[0] == '\0')
        return 1;

    if (rules->sink.idOf)
        ref->id = rules->sink.idOf(rules->sink.context, ref->resource, ref->uniqueId);

    return ref->id != 0;
}

RuleRefusal Rules_CheckConditions(const Rules *rules, JsonParse *json, JsonParseRef list, uint32_t *index)
{
    RuleCondition condition;
    RuleItem item;
    uint32_t i;

    for (i = 0; i < JsonParse_Count(json, list); i++)
    {
        *index = i;

        if (!ruleCondition(json, JsonParse_Element(json, list, i), &condition) ||
            !ruleResolve(rules, &condition.ref) ||
            (condition.ref.resource != RULE_RESOURCE_CONFIG &&
             (!rules->sink.item || !rules->sink.item(rules->sink.context, &condition.ref, &item) || !item.hasItem)))
            return RULE_REFUSED_CONDITION;
    }

    return RULE_REFUSED_NONE;
}

RuleRefusal Rules_CheckActions(JsonParse *json, JsonParseRef list, uint32_t *index)
{
    static const char *const resources[] = { "groups", "lights", "schedules", "scenes", "sensors", "rules",
                                             "alarmsystems" };
    char address[96];
    char method[16];
    JsonParseRef object;
    JsonParseRef body;
    uint32_t i;
    uint32_t r;
    uint32_t n;
    int isKnown;

    for (i = 0; i < JsonParse_Count(json, list); i++)
    {
        *index = i;
        object = JsonParse_Element(json, list, i);
        address[0] = '\0';
        method[0] = '\0';

        if (JsonParse_Member(json, object, "address") != JSON_PARSE_NONE)
            (void)JsonParse_String(json, JsonParse_Member(json, object, "address"), address, sizeof(address));

        if (JsonParse_Member(json, object, "method") != JSON_PARSE_NONE)
            (void)JsonParse_String(json, JsonParse_Member(json, object, "method"), method, sizeof(method));

        isKnown = 0;

        for (r = 0; r < sizeof(resources) / sizeof(resources[0]) && address[0] == '/'; r++)
        {
            n = Dc_strnlen(resources[r], 16);
            isKnown = isKnown || (Dc_memcmp(address + 1, resources[r], n) == 0 && address[n + 1] == '/');
        }

        if (!isKnown)
            return RULE_REFUSED_ACTION_RESOURCE;

        if (!Dc_streq(method, "PUT") && !Dc_streq(method, "POST") && !Dc_streq(method, "DELETE") &&
            !Dc_streq(method, "GET"))
            return RULE_REFUSED_ACTION_METHOD;

        body = JsonParse_Member(json, object, "body");

        if (body == JSON_PARSE_NONE || !JsonParse_IsObject(json, body))
            return RULE_REFUSED_ACTION_BODY;

        if (JsonParse_Extent(json, body).length > RULE_BODY_MAX)
            return RULE_REFUSED_ACTION_BODY_LONG;
    }

    return RULE_REFUSED_NONE;
}

/* The rule's conditions read from text as deCONZ v2's load reads them, one it marks invalid
   left out and the rule unreadable; text kept as its conditions. 0 when it is not kept. */
static int ruleReadConditions(Rules *rules, Rule *rule, DcStr text)
{
    static char copy[RULE_TEXT_MAX];
    JsonParseToken tokens[RULE_TOKENS];
    JsonParse json;
    uint32_t i;

    rule->conditionCount = 0;
    rule->isUnreadable = 0;

    if (text.length < sizeof(copy))
        Dc_memcpy(copy, text.text, text.length);

    if (text.length >= sizeof(copy) || JsonParse_Document(&json, copy, text.length, tokens, RULE_TOKENS) != DC_OK ||
        !JsonParse_IsArray(&json, 0))
    {
        rule->isUnreadable = 1;
        return ruleKeepText(rules, rule, RULE_SLOT_CONDITIONS, text);
    }

    for (i = 0; i < JsonParse_Count(&json, 0) && rule->conditionCount < RULE_CONDITIONS_MAX; i++)
    {
        if (ruleCondition(&json, JsonParse_Element(&json, 0, i), &rule->conditions[rule->conditionCount]) &&
            ruleResolve(rules, &rule->conditions[rule->conditionCount].ref))
            rule->conditionCount++;
        else
            rule->isUnreadable = 1;
    }

    rule->isUnreadable = rule->isUnreadable || i < JsonParse_Count(&json, 0);
    return ruleKeepText(rules, rule, RULE_SLOT_CONDITIONS, text);
}

static void ruleEtag(Rule *rule, int64_t nowS, uint32_t salt)
{
    uint8_t seed[16];

    Dc_memcpy(seed, &nowS, sizeof(nowS));
    Dc_memcpy(seed + 8, &salt, sizeof(salt));
    seed[12] = (uint8_t)rule->id;
    seed[13] = (uint8_t)(rule->id >> 8);
    seed[14] = (uint8_t)rule->timesTriggered;
    seed[15] = 0;
    DcFnv1a_Hex(seed, sizeof(seed), rule->etag);
}

void Rules_HoldIds(Rules *rules, const DcIdSet *ids)
{
    DcIdSet_AddAll(&rules->held, ids);
}

uint16_t Rules_Make(Rules *rules, const RuleInput *input, DcStr owner, int64_t nowS)
{
    uint16_t id = DcIdSet_FirstFree(&rules->held);
    Rule *rule = 0;
    uint32_t i;

    for (i = 0; i < RULE_MAX && !rule; i++)
    {
        if (rules->entries[i].id == 0)
            rule = &rules->entries[i];
    }

    if (!rule || id == 0)
    {
        rules->stats.full++;
        return 0;
    }

    Dc_memset(rule, 0, sizeof(*rule));
    rule->id = id;

    if (!ruleReadConditions(rules, rule, input->conditions) ||
        !ruleKeepText(rules, rule, RULE_SLOT_ACTIONS, input->actions))
    {
        ruleFree(rules, rule);
        return 0;
    }

    DcIdSet_Add(&rules->held, id);

    Dc_memcpy(rule->name, input->name, sizeof(rule->name));

    if (owner.length < sizeof(rule->owner))
        Dc_memcpy(rule->owner, owner.text, owner.length);

    DcTime_UtcText((uint64_t)nowS * 1000u, rule->created);
    rule->isEnabled = !input->hasStatus || input->isEnabled;
    rule->periodicMs = input->periodicMs;
    rule->isNew = 1;
    rule->isSaveDue = 1;
    ruleEtag(rule, nowS, rules->texts.used);
    return rule->id;
}

int Rules_Restore(Rules *rules, uint16_t id, DcStr name, DcStr created, DcStr status, int32_t periodicMs,
                  uint32_t timesTriggered, DcStr conditions, DcStr actions)
{
    Rule *rule = 0;
    uint32_t i;

    if (id == 0 || ruleFind(rules, id) || name.length > RULE_NAME_MAX * 2 || created.length > DC_TIME_TEXT_LENGTH)
        return 0;

    for (i = 0; i < RULE_MAX && !rule; i++)
    {
        if (rules->entries[i].id == 0)
            rule = &rules->entries[i];
    }

    if (!rule)
    {
        rules->stats.full++;
        return 0;
    }

    Dc_memset(rule, 0, sizeof(*rule));
    rule->id = id;

    if (!ruleReadConditions(rules, rule, conditions) || !ruleKeepText(rules, rule, RULE_SLOT_ACTIONS, actions))
    {
        ruleFree(rules, rule);
        return 0;
    }

    DcIdSet_Add(&rules->held, id);

    Dc_memcpy(rule->name, name.text, name.length);
    Dc_memcpy(rule->created, created.text, created.length);
    rule->isEnabled = !DcStr_EqualText(status, "disabled");
    rule->periodicMs = periodicMs;
    rule->timesTriggered = timesTriggered;
    ruleEtag(rule, 0, (uint32_t)id);
    return 1;
}

int Rules_Delete(Rules *rules, uint16_t id)
{
    Rule *rule = ruleFind(rules, id);

    if (!rule)
        return 0;

    rule->isDeleted = 1;
    rule->isSaveDue = 1;
    rule->isPending = 0;
    return 1;
}

int RuleItemRef_Init(RuleItemRef *ref, RuleResource resource, uint16_t id, DcStr name)
{
    Dc_memset(ref, 0, sizeof(*ref));

    if (name.length >= sizeof(ref->name))
        return 0;

    ref->resource = (uint8_t)resource;
    ref->id = id;
    Dc_memcpy(ref->name, name.text, name.length);
    return 1;
}

Rule *Rules_NextSaveDue(Rules *rules)
{
    uint32_t i;

    for (i = 0; i < RULE_MAX; i++)
    {
        if (rules->entries[i].id != 0 && rules->entries[i].isSaveDue)
            return &rules->entries[i];
    }

    return 0;
}

void Rules_Saved(Rules *rules, Rule *rule)
{
    rule->isSaveDue = 0;
    rule->isNew = 0;

    if (rule->isDeleted)
        ruleFree(rules, rule);
}

int Rules_Set(Rules *rules, uint16_t id, const RuleInput *input, int64_t nowS)
{
    Rule *rule = ruleFind(rules, id);

    if (!rule)
        return 0;

    if (input->actions.length > 0 && !ruleKeepText(rules, rule, RULE_SLOT_ACTIONS, input->actions))
        return 0;

    if (input->conditions.length > 0 && !ruleReadConditions(rules, rule, input->conditions))
        return 0;

    if (input->hasName)
        Dc_memcpy(rule->name, input->name, sizeof(rule->name));

    if (input->hasStatus)
        rule->isEnabled = input->isEnabled;

    if (input->hasPeriodic)
        rule->periodicMs = input->periodicMs;

    rule->isSaveDue = 1;
    ruleEtag(rule, nowS, rules->texts.used);
    return 1;
}

/* 1 when the rule waits on time: a ddx, or in or not in of config/localtime */
static int ruleIsTimed(const Rule *rule)
{
    uint32_t i;

    for (i = 0; i < rule->conditionCount; i++)
    {
        if (rule->conditions[i].op == RULE_OP_DDX || rule->conditions[i].op == RULE_OP_IN ||
            rule->conditions[i].op == RULE_OP_NOT_IN)
            return 1;
    }

    return 0;
}

static int ruleSameRef(const RuleItemRef *a, const RuleItemRef *b)
{
    return a->resource == b->resource && a->id == b->id && Dc_streq(a->name, b->name);
}

/* 1 when an event of ref triggers the rule, as deCONZ v2's indexRuleTriggers indexes it: a
   dx's item alone; a ddx's config/localtime alone; else any condition's item but stable's */
static int ruleIsTriggeredBy(const Rule *rule, const RuleItemRef *ref)
{
    uint32_t i;
    int isTrigger = 0;

    for (i = 0; i < rule->conditionCount; i++)
    {
        if (rule->conditions[i].op == RULE_OP_DX)
            return ruleSameRef(&rule->conditions[i].ref, ref);
    }

    for (i = 0; i < rule->conditionCount; i++)
    {
        if (rule->conditions[i].op == RULE_OP_DDX)
            return ref->resource == RULE_RESOURCE_CONFIG;
    }

    for (i = 0; i < rule->conditionCount; i++)
    {
        if (rule->conditions[i].op != RULE_OP_STABLE && ruleSameRef(&rule->conditions[i].ref, ref))
            isTrigger = 1;
    }

    return isTrigger;
}

/* local seconds of the day and weekday, Monday 1 to Sunday 7 */
static void ruleLocal(const Rules *rules, int64_t utcS, uint32_t *daySeconds, uint32_t *weekday)
{
    int64_t localS = utcS + DcTime_OffsetAt(rules->sink.offset, rules->sink.offsetContext, utcS);

    *daySeconds = (uint32_t)(localS % DC_TIME_DAY_S);
    *weekday = DcTime_Weekday(localS / DC_TIME_DAY_S);
}

/* 1 when the window holds t: start to end, or past midnight from start to end */
static int ruleInWindow(const RuleCondition *c, uint32_t t)
{
    if (c->start < c->end)
        return t >= c->start && t <= c->end;

    if (c->start > c->end)
        return t >= c->start || t <= c->end;

    return 0;
}

/* deCONZ v2's evaluateRule: every condition holds for an event of ref (its number and
   previous), at nowS, the tick before at previousS */
static int ruleHolds(Rules *rules, Rule *rule, const RuleItemRef *ref, int64_t number, int64_t previous, int64_t nowS,
                     int64_t previousS)
{
    const RuleCondition *c;
    RuleItem item;
    uint32_t t;
    uint32_t pt;
    uint32_t weekday;
    uint32_t i;
    int isEvent;

    if (rule->periodicMs < 0 || rule->isUnreadable)
        return 0;

    if (rule->periodicMs > 0 && rule->lastTriggeredS != 0 &&
        (rule->lastTriggeredS * 1000 + rule->periodicMs) > nowS * 1000)
        return 0;

    for (i = 0; i < rule->conditionCount; i++)
    {
        c = &rule->conditions[i];
        isEvent = ruleSameRef(&c->ref, ref);
        Dc_memset(&item, 0, sizeof(item));

        if (c->ref.resource == RULE_RESOURCE_CONFIG)
        {
            item.hasItem = 1;
            item.isSet = 1;
            item.setAtS = nowS;
            item.changedAtS = nowS;
        }
        else if (!rules->sink.item || !rules->sink.item(rules->sink.context, &c->ref, &item))
        {
            rule->isEnabled = 0;
            rule->isSaveDue = 1;
            return 0;
        }

        /* an item the resource has not: the condition does not hold, the rule left as it is */
        if (!item.hasItem || !item.isSet || item.isSensorOff)
            return 0;

        ruleLocal(rules, previousS, &pt, &weekday);
        ruleLocal(rules, nowS, &t, &weekday);

        switch (c->op)
        {
        case RULE_OP_EQ:
            if (item.number != c->number || (isEvent && number == previous))
                return 0;
            break;

        case RULE_OP_NE:
            if (item.number == c->number || (isEvent && number == previous))
                return 0;
            break;

        case RULE_OP_GT:
            if (item.number <= c->number || (isEvent && previous > c->number))
                return 0;
            break;

        case RULE_OP_LT:
            if (item.number >= c->number || (isEvent && previous < c->number))
                return 0;
            break;

        case RULE_OP_DX:
            /* lastupdated, lastannounced and localtime trigger at every set; another item
               only when it changed */
            if (!isEvent || (!DcStr_EndsWith(DcStr_Bounded(c->ref.name, sizeof(c->ref.name)), DC_STR("lastupdated")) &&
                             !DcStr_EndsWith(DcStr_Bounded(c->ref.name, sizeof(c->ref.name)), DC_STR("lastannounced")) &&
                             number == previous))
                return 0;
            break;

        case RULE_OP_DDX:
            if (ref->resource != RULE_RESOURCE_CONFIG || item.changedAtS == 0 ||
                item.changedAtS + c->seconds <= previousS || item.changedAtS + c->seconds > nowS)
                return 0;
            break;

        case RULE_OP_STABLE:
            if (item.setAtS == 0 || item.changedAtS + c->seconds > nowS)
                return 0;
            break;

        case RULE_OP_IN:
            /* a tick: only the window's start triggers */
            if ((ref->resource == RULE_RESOURCE_CONFIG && (c->start <= pt || c->start > t)) ||
                (c->week & (1u << (7 - weekday))) == 0 || !ruleInWindow(c, t))
                return 0;
            break;

        case RULE_OP_NOT_IN:
            if ((ref->resource == RULE_RESOURCE_CONFIG && (c->end <= pt || c->end > t)) ||
                (c->week & (1u << (7 - weekday))) == 0 || ruleInWindow(c, t))
                return 0;
            break;

        default:
            return 0;
        }
    }

    return rule->conditionCount > 0;
}

void Rules_OnItem(Rules *rules, const RuleItemRef *ref, int64_t number, int64_t previous, int64_t nowS)
{
    Rule *rule;
    uint32_t i;

    for (i = 0; i < RULE_MAX; i++)
    {
        rule = &rules->entries[i];

        if (rule->id == 0 || rule->isDeleted || !rule->isEnabled || rule->isPending || !ruleIsTriggeredBy(rule, ref))
            continue;

        if (ruleHolds(rules, rule, ref, number, previous, nowS, nowS - RULE_TICK_S))
            rule->isPending = 1;
    }
}

/* its actions run as deCONZ v2's triggerRule runs them: the owner's key put into each address;
   a GET or a DELETE, or an answer other than 200, ends the rest */
static void ruleFire(Rules *rules, Rule *rule, int64_t nowS)
{
    static char copy[RULE_TEXT_MAX];
    static char body[RULE_BODY_MAX * 2];
    char address[160];
    char path[96];
    char method[16];
    JsonParseToken tokens[RULE_TOKENS];
    JsonParseRef action;
    JsonParse json;
    JsonWrite out;
    DcStr actions;
    DcStr written;
    U_SStream ss;
    uint32_t i;
    int isTriggered = 0;

    actions = Rules_Actions(rules, rule);
    Dc_memcpy(copy, actions.text, actions.length);

    if (JsonParse_Document(&json, copy, actions.length, tokens, RULE_TOKENS) != DC_OK || !rules->sink.act)
        return;

    for (i = 0; i < JsonParse_Count(&json, 0); i++)
    {
        action = JsonParse_Element(&json, 0, i);
        path[0] = '\0';
        method[0] = '\0';
        (void)JsonParse_String(&json, JsonParse_Member(&json, action, "address"), path, sizeof(path));
        (void)JsonParse_String(&json, JsonParse_Member(&json, action, "method"), method, sizeof(method));

        if (!Dc_streq(method, "PUT") && !Dc_streq(method, "POST"))
            break;

        JsonWrite_Init(&out, body, sizeof(body));

        if (JsonCanon_Write(&json, JsonParse_Member(&json, action, "body"), 0, 0, &out) != DC_OK ||
            JsonWrite_Finish(&out, &written) != DC_OK)
            break;

        /* its key the owner's, as deCONZ v2's, a resource it makes owned by it; a kept rule's
           owner is not read, its address the action's own */
        U_sstream_init(&ss, address, sizeof(address));

        if (rule->owner[0] != '\0')
        {
            U_sstream_put_str(&ss, "/api/");
            U_sstream_put_str(&ss, rule->owner);
        }

        U_sstream_put_str(&ss, path);
        isTriggered = 1;

        if (!rules->sink.act(rules->sink.context, DcStr_Make(address, U_sstream_pos(&ss)),
                             DcStr_Bounded(method, sizeof(method)), written))
        {
            rules->stats.refused++;
            break;
        }
    }

    if (!isTriggered)
        return;

    rules->stats.fired++;
    rule->lastTriggeredS = nowS;
    rule->timesTriggered++;
    rule->isSaveDue = 1;
    ruleEtag(rule, nowS, rules->texts.used);
}

void Rules_Turn(Rules *rules, int64_t nowS)
{
    RuleItemRef localtime;
    Rule *rule;
    uint32_t i;

    /* a tick of config/localtime for the rules that wait on time */
    if (nowS > rules->tickS)
    {
        Dc_memset(&localtime, 0, sizeof(localtime));
        localtime.resource = RULE_RESOURCE_CONFIG;
        Dc_memcpy(localtime.name, "config/localtime", 17);

        for (i = 0; i < RULE_MAX; i++)
        {
            rule = &rules->entries[i];

            if (rule->id == 0 || rule->isDeleted || !rule->isEnabled || rule->isPending || !ruleIsTimed(rule) ||
                !ruleIsTriggeredBy(rule, &localtime) || rules->tickS == 0)
                continue;

            if (ruleHolds(rules, rule, &localtime, 0, 0, nowS, rules->tickS))
                rule->isPending = 1;
        }

        rules->tickS = nowS;
    }

    for (i = 0; i < RULE_MAX; i++)
    {
        rule = &rules->entries[i];

        if (rule->id == 0 || rule->isDeleted || !rule->isPending)
            continue;

        rule->isPending = 0;

        if (rule->isEnabled)
            ruleFire(rules, rule, nowS);
    }
}

int Rules_NextDeadline(const Rules *rules, int64_t nowS, int64_t *atS)
{
    uint32_t i;
    int isTimed = 0;

    for (i = 0; i < RULE_MAX; i++)
    {
        const Rule *rule = &rules->entries[i];

        if (rule->id == 0 || rule->isDeleted)
            continue;

        if (rule->isPending)
        {
            *atS = nowS;
            return 1;
        }

        isTimed = isTimed || (rule->isEnabled && ruleIsTimed(rule));
    }

    if (isTimed)
        *atS = nowS + RULE_TICK_S;

    return isTimed;
}

void Rules_ToDbRow(const Rules *rules, const Rule *rule, RuleDbRow *out)
{
    ModelDbRuleRow *row = &out->row;
    DcStr conditions = Rules_Conditions(rules, rule);
    DcStr actions = Rules_Actions(rules, rule);

    Dc_memset(out, 0, sizeof(*out));
    Dc_memcpy(out->name, rule->name, sizeof(out->name));
    Dc_memcpy(out->created, rule->created, sizeof(out->created));
    Dc_memcpy(out->etag, rule->etag, sizeof(out->etag));
    Dc_memcpy(out->owner, rule->owner, sizeof(out->owner));
    Dc_memcpy(out->conditions, conditions.text, conditions.length);
    Dc_memcpy(out->actions, actions.text, actions.length);
    Dc_memcpy(out->lastTriggered, "none", 5);

    if (rule->lastTriggeredS != 0)
        DcTime_UtcText((uint64_t)rule->lastTriggeredS * 1000u, out->lastTriggered);

    row->id = rule->id;
    row->isDeleted = rule->isDeleted;
    row->isNew = rule->isNew;
    row->name = out->name;
    row->created = out->created;
    row->etag = out->etag;
    row->lastTriggered = out->lastTriggered;
    row->owner = out->owner;
    row->status = "enabled";

    if (!rule->isEnabled)
        row->status = "disabled";

    row->timesTriggered = rule->timesTriggered;
    row->periodicMs = rule->periodicMs;
    row->actions = out->actions;
    row->conditions = out->conditions;
}

void Rules_RestoreDb(Rules *rules, const ModelDbRules *loaded)
{
    const ModelDbRule *row;
    uint32_t i;

    Rules_HoldIds(rules, &loaded->held);

    for (i = 0; i < loaded->count; i++)
    {
        row = &loaded->rows[i];
        (void)Rules_Restore(rules, row->id, DcStr_Bounded(row->name, sizeof(row->name)),
                            DcStr_Bounded(row->created, sizeof(row->created)),
                            DcStr_Bounded(row->status, sizeof(row->status)), row->periodicMs, row->timesTriggered,
                            DcStr_Make(loaded->pool + row->conditionsAt, row->conditionsLength),
                            DcStr_Make(loaded->pool + row->actionsAt, row->actionsLength));
    }
}
