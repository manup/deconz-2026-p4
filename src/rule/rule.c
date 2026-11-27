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
#include "json_canon.h"
#include "json_parse.h"
#include "u_sstream_ex.h"
#include "rule.h"

#define RULE_TOKENS 256                     /* a body's conditions and actions */
#define RULE_DAY_S 86400
#define RULE_TICK_S 1                       /* legacy's config/localtime tick */

void Rules_Init(Rules *rules, const RuleSink *sink)
{
    Dc_memset(rules, 0, sizeof(*rules));
    rules->sink = *sink;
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
    return DcStr_Make(rules->pool + rule->conditionsAt, rule->conditionsLength);
}

DcStr Rules_Actions(const Rules *rules, const Rule *rule)
{
    return DcStr_Make(rules->pool + rule->actionsAt, rule->actionsLength);
}

static void ruleFault(RuleFault *fault, uint16_t status, uint32_t type, const char *address, const char *a,
                      const char *b, const char *c)
{
    U_SStream ss;

    fault->status = status;
    fault->type = type;
    U_sstream_init(&ss, fault->address, sizeof(fault->address));
    U_sstream_put_str(&ss, address);
    U_sstream_init(&ss, fault->description, sizeof(fault->description));
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    U_sstream_put_str(&ss, c);
}

/* The pool's live texts moved together, each rule's two in place. */
static void rulePoolCompact(Rules *rules)
{
    uint32_t *next;
    uint32_t *lengthOf;
    uint32_t at = 0;
    uint32_t i;

    for (;;)
    {
        next = 0;
        lengthOf = 0;

        for (i = 0; i < RULE_MAX; i++)
        {
            Rule *rule = &rules->entries[i];

            if (rule->id == 0)
                continue;

            if (rule->conditionsAt >= at && (!next || rule->conditionsAt < *next))
            {
                next = &rule->conditionsAt;
                lengthOf = &rule->conditionsLength;
            }

            if (rule->actionsAt >= at && (!next || rule->actionsAt < *next))
            {
                next = &rule->actionsAt;
                lengthOf = &rule->actionsLength;
            }
        }

        if (!next)
            break;

        Dc_memmove(rules->pool + at, rules->pool + *next, *lengthOf);
        *next = at;
        at += *lengthOf;

        if (*lengthOf == 0)
            at++;
    }

    rules->poolUsed = at;
}

/* text kept in the pool at *at; 0 when it has no room */
static int ruleKeepText(Rules *rules, DcStr text, uint32_t *at, uint32_t *length)
{
    if (rules->poolUsed + text.length > RULE_POOL_BYTES)
    {
        *length = 0;
        rulePoolCompact(rules);
    }

    if (rules->poolUsed + text.length > RULE_POOL_BYTES)
    {
        rules->stats.full++;
        return 0;
    }

    Dc_memcpy(rules->pool + rules->poolUsed, text.text, text.length);
    *at = rules->poolUsed;
    *length = text.length;
    rules->poolUsed += text.length;
    return 1;
}

/* "hh:mm:ss" after prefix, all of text: its seconds; -1 for anything else */
static int32_t ruleClock(const char *text, uint32_t length, const char *prefix)
{
    uint32_t p = Dc_strnlen(prefix, 4);
    uint32_t i;

    if (length != p + 8 || Dc_memcmp(text, prefix, p) != 0 || text[p + 2] != ':' || text[p + 5] != ':')
        return -1;

    for (i = p; i < p + 8; i++)
    {
        if (i != p + 2 && i != p + 5 && (text[i] < '0' || text[i] > '9'))
            return -1;
    }

    return ((text[p] - '0') * 10 + (text[p + 1] - '0')) * 3600 + ((text[p + 3] - '0') * 10 + (text[p + 4] - '0')) * 60 +
           (text[p + 6] - '0') * 10 + (text[p + 7] - '0');
}

/* an address as legacy's RuleCondition reads it: /sensors/<id>/<item>, /lights/…, /groups/…,
   /config/localtime; 0 for another */
static int ruleAddress(const char *address, uint32_t length, RuleItemRef *ref)
{
    static const char *const prefixes[] = { "/sensors/", "/lights/", "/groups/" };
    uint32_t p;
    uint32_t at;
    uint32_t id = 0;
    uint32_t i;
    uint32_t n;

    Dc_memset(ref, 0, sizeof(*ref));

    if (length == 17 && Dc_memcmp(address, "/config/localtime", 17) == 0)
    {
        ref->resource = RULE_RESOURCE_CONFIG;
        Dc_memcpy(ref->name, "config/localtime", 17);
        return 1;
    }

    for (i = 0; i < 3; i++)
    {
        p = Dc_strnlen(prefixes[i], 16);

        if (length <= p || Dc_memcmp(address, prefixes[i], p) != 0)
            continue;

        for (at = p; at < length && address[at] >= '0' && address[at] <= '9'; at++)
            id = id * 10 + (uint32_t)(address[at] - '0');

        /* a uniqueid in place of the id, as legacy's getSensorNodeForId takes one */
        if ((at == p || at >= length || address[at] != '/') && i < 2)
        {
            for (at = p; at < length && address[at] != '/'; at++)
            {
            }

            if (at == p || at - p >= sizeof(ref->uniqueId))
                return 0;

            Dc_memcpy(ref->uniqueId, address + p, at - p);
            id = 0xffffffffu;
        }

        n = length - at - 1;

        if (at == p || id == 0 || (id > 0xffff && ref->uniqueId[0] == '\0') || at >= length || address[at] != '/' ||
            n == 0 || n >= sizeof(ref->name))
            return 0;

        if (ref->uniqueId[0] != '\0')
            id = 0;


        ref->resource = (uint8_t)(i + 1);
        ref->id = (uint16_t)id;
        Dc_memcpy(ref->name, address + at + 1, n);

        /* legacy's: an old illuminance is lux */
        if (Dc_streq(ref->name, "state/illuminance"))
            Dc_memcpy(ref->name, "state/lux", 10);

        return 1;
    }

    return 0;
}

/* a condition from its object, as legacy's RuleCondition reads one; 0 for one it marks invalid */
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

    /* legacy's toInt: the whole string a whole number */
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
static int ruleResolve(Rules *rules, RuleItemRef *ref)
{
    if (ref->uniqueId[0] == '\0')
        return 1;

    if (rules->sink.idOf)
        ref->id = rules->sink.idOf(rules->sink.context, ref->resource, ref->uniqueId);

    return ref->id != 0;
}

/* conditions and actions checked as legacy's createRule checks them, into out; the canonical
   JSON of each kept by the caller. 1 when good, else 0 and *fault */
static int ruleConditions(Rules *rules, JsonParse *json, JsonParseRef list, RuleCondition *out, uint8_t *count,
                          RuleFault *fault)
{
    char address[96];
    RuleItem item;
    uint32_t i;

    *count = 0;

    for (i = 0; i < JsonParse_Count(json, list); i++)
    {
        JsonParseRef object = JsonParse_Element(json, list, i);
        JsonParseRef ref = JsonParse_Member(json, object, "address");

        address[0] = '\0';

        if (ref != JSON_PARSE_NONE)
            (void)JsonParse_String(json, ref, address, sizeof(address));

        /* a resource there is, of its item: legacy's checkConditions */
        if (!ruleCondition(json, object, &out[i]) || !ruleResolve(rules, &out[i].ref) ||
            (out[i].ref.resource != RULE_RESOURCE_CONFIG &&
             (!rules->sink.item || !rules->sink.item(rules->sink.context, &out[i].ref, &item) || !item.hasItem)))
        {
            ruleFault(fault, 400, 607, address, "Condition error", "", "");
            return 0;
        }

        (*count)++;
    }

    return 1;
}

static int ruleActions(JsonParse *json, JsonParseRef list, RuleFault *fault)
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
        object = JsonParse_Element(json, list, i);
        address[0] = '\0';
        method[0] = '\0';

        if (JsonParse_Member(json, object, "address") != JSON_PARSE_NONE)
            (void)JsonParse_String(json, JsonParse_Member(json, object, "address"), address, sizeof(address));

        if (JsonParse_Member(json, object, "method") != JSON_PARSE_NONE)
            (void)JsonParse_String(json, JsonParse_Member(json, object, "method"), method, sizeof(method));

        /* a webhook needs http_client, which is not built (rules-plan.md §4.3) */
        isKnown = 0;

        for (r = 0; r < sizeof(resources) / sizeof(resources[0]) && address[0] == '/'; r++)
        {
            n = Dc_strnlen(resources[r], 16);
            isKnown = isKnown || (Dc_memcmp(address + 1, resources[r], n) == 0 && address[n + 1] == '/');
        }

        if (!isKnown)
        {
            ruleFault(fault, 400, 608, address, "Rule actions contain errors or an action on a unsupported resource", "",
                      "");
            return 0;
        }

        if (!Dc_streq(method, "PUT") && !Dc_streq(method, "POST") && !Dc_streq(method, "DELETE") &&
            !Dc_streq(method, "GET"))
        {
            ruleFault(fault, 400, 7, "rules/method", "invalid value, ", method, ", for parameter, method");
            return 0;
        }

        body = JsonParse_Member(json, object, "body");

        if (body == JSON_PARSE_NONE || !JsonParse_IsObject(json, body))
        {
            ruleFault(fault, 400, 2, "/rules/", "body contains invalid JSON", "", "");
            return 0;
        }

        if (JsonParse_Extent(json, body).length > RULE_BODY_MAX)
        {
            ruleFault(fault, 400, 7, "/rules/actions", "invalid value, body, for parameter, actions", "", "");
            return 0;
        }
    }

    return 1;
}

/* a list's JSON as legacy writes it, kept at *at */
static int ruleKeepList(Rules *rules, JsonParse *json, JsonParseRef list, uint32_t *at, uint32_t *length)
{
    static char text[RULE_TEXT_MAX];
    JsonWrite out;
    DcStr written;

    JsonWrite_Init(&out, text, sizeof(text));

    if (JsonCanon_Write(json, list, 0, 0, &out) != DC_OK || JsonWrite_Finish(&out, &written) != DC_OK)
        return 0;

    return ruleKeepText(rules, written, at, length);
}

static void ruleEtag(Rule *rule, int64_t nowS, uint32_t salt)
{
    uint8_t seed[16];
    uint64_t a;
    uint64_t b;
    U_SStream ss;

    Dc_memcpy(seed, &nowS, sizeof(nowS));
    Dc_memcpy(seed + 8, &salt, sizeof(salt));
    seed[12] = (uint8_t)rule->id;
    seed[13] = (uint8_t)(rule->id >> 8);
    seed[14] = (uint8_t)rule->timesTriggered;
    seed[15] = 0;
    a = DcFnv1a_64(DC_FNV1A_64_OFFSET, (const char *)seed, sizeof(seed));
    b = DcFnv1a_64(a, (const char *)seed, sizeof(seed));
    U_sstream_init(&ss, rule->etag, sizeof(rule->etag));
    U_sstream_put_hex_u64(&ss, a, 16, 0);
    U_sstream_put_hex_u64(&ss, b, 16, 0);
}

uint16_t Rules_Make(Rules *rules, const char *body, uint32_t length, DcStr owner, int64_t nowS, RuleFault *fault)
{
    JsonParseToken tokens[RULE_TOKENS];
    RuleCondition conditions[RULE_CONDITIONS_MAX];
    char status[12];
    char name[RULE_NAME_MAX * 2 + 1];
    JsonParseRef conditionList;
    JsonParseRef actionList;
    JsonParseRef ref;
    JsonParse json;
    Rule *rule = 0;
    uint8_t count;
    uint32_t id;
    uint32_t i;
    long periodic = 0;
    int isTaken;

    Dc_memset(fault, 0, sizeof(*fault));

    if (JsonParse_Document(&json, body, length, tokens, RULE_TOKENS) != DC_OK || !JsonParse_IsObject(&json, 0))
    {
        ruleFault(fault, 400, 2, "/rules", "body contains invalid JSON", "", "");
        return 0;
    }

    conditionList = JsonParse_Member(&json, 0, "conditions");
    actionList = JsonParse_Member(&json, 0, "actions");

    /* legacy's first errors, the first of them here */
    if (JsonParse_Member(&json, 0, "name") == JSON_PARSE_NONE)
        ruleFault(fault, 400, 5, "/rules/name", "invalid/missing parameters in body", "", "");
    else if (conditionList == JSON_PARSE_NONE || !JsonParse_IsArray(&json, conditionList) ||
             JsonParse_Count(&json, conditionList) < 1)
        ruleFault(fault, 400, 5, "/rules/conditions", "invalid/missing parameters in body", "", "");
    else if (actionList == JSON_PARSE_NONE || !JsonParse_IsArray(&json, actionList) ||
             JsonParse_Count(&json, actionList) < 1)
        ruleFault(fault, 400, 5, "/rules/actions", "invalid/missing parameters in body", "", "");
    else if (JsonParse_Count(&json, conditionList) > RULE_CONDITIONS_MAX)
        ruleFault(fault, 400, 11, "/rules/conditions", "too many items in list", "", "");
    else if (JsonParse_Count(&json, actionList) > RULE_ACTIONS_MAX)
        ruleFault(fault, 400, 11, "/rules/actions", "too many items in list", "", "");

    if (fault->type != 0)
        return 0;

    status[0] = '\0';
    ref = JsonParse_Member(&json, 0, "status");

    if (ref != JSON_PARSE_NONE && (!JsonParse_String(&json, ref, status, sizeof(status)) ||
                                   (!Dc_streq(status, "enabled") && !Dc_streq(status, "disabled"))))
    {
        ruleFault(fault, 400, 7, "/rules/status", "invalid value, ", status, ", for parameter, status");
        return 0;
    }

    ref = JsonParse_Member(&json, 0, "periodic");

    if (ref != JSON_PARSE_NONE && !JsonParse_Long(&json, ref, &periodic))
    {
        ruleFault(fault, 400, 7, "/rules/periodic", "invalid value, ", "", ", for parameter, peridoc");
        return 0;
    }

    ref = JsonParse_Member(&json, 0, "name");

    if (!JsonParse_IsString(&json, ref) || !JsonParse_String(&json, ref, name, sizeof(name)) || name[0] == '\0' ||
        Dc_strnlen(name, sizeof(name)) > RULE_NAME_MAX)
    {
        ruleFault(fault, 400, 7, "/rules/name", "invalid/missing parameters in body", "", "");
        return 0;
    }

    if (!ruleActions(&json, actionList, fault) ||
        !ruleConditions(rules, &json, conditionList, conditions, &count, fault))
        return 0;

    for (i = 0; i < RULE_MAX && !rule; i++)
    {
        if (rules->entries[i].id == 0)
            rule = &rules->entries[i];
    }

    /* the lowest id from 1 none holds, a deleted one's among them, as legacy draws it */
    for (id = 1, isTaken = 1; id <= 0xffff && isTaken; id++)
    {
        isTaken = 0;

        for (i = 0; i < RULE_MAX && !isTaken; i++)
            isTaken = rules->entries[i].id == id;
    }

    if (!rule || isTaken)
    {
        rules->stats.full++;
        ruleFault(fault, 400, 601, "/rules/", "The Rule Engine has reached its maximum capacity of 500 rules", "", "");
        return 0;
    }

    Dc_memset(rule, 0, sizeof(*rule));
    rule->id = (uint16_t)(id - 1);

    if (!ruleKeepList(rules, &json, conditionList, &rule->conditionsAt, &rule->conditionsLength) ||
        !ruleKeepList(rules, &json, actionList, &rule->actionsAt, &rule->actionsLength))
    {
        Dc_memset(rule, 0, sizeof(*rule));
        ruleFault(fault, 400, 601, "/rules/", "The Rule Engine has reached its maximum capacity of 500 rules", "", "");
        return 0;
    }

    Dc_memcpy(rule->name, name, Dc_strnlen(name, sizeof(name)));
    if (owner.length < sizeof(rule->owner))
        Dc_memcpy(rule->owner, owner.text, owner.length);
    DcTime_UtcText((uint64_t)nowS * 1000u, rule->created);
    Dc_memcpy(rule->conditions, conditions, sizeof(conditions));
    rule->conditionCount = count;
    rule->isEnabled = !Dc_streq(status, "disabled");
    rule->periodicMs = (int32_t)periodic;
    rule->isNew = 1;
    rule->isSaveDue = 1;
    ruleEtag(rule, nowS, rules->poolUsed);
    return rule->id;
}

int Rules_Restore(Rules *rules, uint16_t id, DcStr name, DcStr created, DcStr status, int32_t periodicMs,
                  uint32_t timesTriggered, DcStr conditions, DcStr actions)
{
    static char copy[RULE_TEXT_MAX];
    JsonParseToken tokens[RULE_TOKENS];
    RuleFault fault;
    JsonParse json;
    Rule *rule = 0;
    uint32_t i;

    if (id == 0 || ruleFind(rules, id) || name.length > RULE_NAME_MAX * 2 || created.length > DC_TIME_TEXT_LENGTH ||
        conditions.length >= sizeof(copy))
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
    Dc_memcpy(copy, conditions.text, conditions.length);

    /* its conditions read as legacy's load reads them: one it marks invalid left out */
    if (JsonParse_Document(&json, copy, conditions.length, tokens, RULE_TOKENS) == DC_OK && JsonParse_IsArray(&json, 0))
    {
        for (i = 0; i < JsonParse_Count(&json, 0) && rule->conditionCount < RULE_CONDITIONS_MAX; i++)
        {
            if (ruleCondition(&json, JsonParse_Element(&json, 0, i), &rule->conditions[rule->conditionCount]) &&
                ruleResolve(rules, &rule->conditions[rule->conditionCount].ref))
                rule->conditionCount++;
            else
                rule->isUnreadable = 1;
        }

        rule->isUnreadable = rule->isUnreadable || i < JsonParse_Count(&json, 0);
    }
    else
    {
        rule->isUnreadable = 1;
    }

    if (!ruleKeepText(rules, conditions, &rule->conditionsAt, &rule->conditionsLength) ||
        !ruleKeepText(rules, actions, &rule->actionsAt, &rule->actionsLength))
    {
        Dc_memset(rule, 0, sizeof(*rule));
        return 0;
    }

    Dc_memcpy(rule->name, name.text, name.length);
    Dc_memcpy(rule->created, created.text, created.length);
    rule->isEnabled = !DcStr_EqualText(status, "disabled");
    rule->periodicMs = periodicMs;
    rule->timesTriggered = timesTriggered;
    (void)fault;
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

uint16_t Rules_Set(Rules *rules, uint16_t id, const char *body, uint32_t length, int64_t nowS, JsonWrite *out)
{
    static const char *const known[] = { "name", "status", "actions", "conditions", "periodic" };
    JsonParseToken tokens[RULE_TOKENS];
    RuleCondition conditions[RULE_CONDITIONS_MAX];
    char text[RULE_NAME_MAX * 2 + 1];
    char address[64];
    Rule *rule = ruleFind(rules, id);
    JsonParseRef conditionList;
    JsonParseRef actionList;
    JsonParseRef name = JSON_PARSE_NONE;
    JsonParseRef value;
    JsonParseRef ref;
    JsonParse json;
    RuleFault fault;
    U_SStream ss;
    uint8_t count = 0;
    uint32_t i;
    long periodic;

    if (!rule)
        return 0;

    JsonWrite_ArrayBegin(out);
    Dc_memset(&fault, 0, sizeof(fault));

    if (JsonParse_Document(&json, body, length, tokens, RULE_TOKENS) != DC_OK || !JsonParse_IsObject(&json, 0))
    {
        ruleFault(&fault, 400, 2, "/rules", "body contains invalid JSON", "", "");
    }
    else
    {
        /* a key legacy has not: not available */
        for (name = JsonParse_NextMember(&json, 0, JSON_PARSE_NONE, &value); name != JSON_PARSE_NONE && fault.type == 0;
             name = JsonParse_NextMember(&json, 0, name, &value))
        {
            for (i = 0; i < sizeof(known) / sizeof(known[0]) && !DcStr_EqualText(JsonParse_Raw(&json, name), known[i]);
                 i++)
            {
            }

            if (i == sizeof(known) / sizeof(known[0]))
            {
                U_sstream_init(&ss, address, sizeof(address));
                U_sstream_put_str(&ss, "/rules/");
                U_sstream_put_ulonglong(&ss, id);
                ruleFault(&fault, 400, 6, address, "parameter, ", "", " not available");
            }
        }
    }

    conditionList = JsonParse_Member(&json, 0, "conditions");
    actionList = JsonParse_Member(&json, 0, "actions");

    if (fault.type == 0 && conditionList != JSON_PARSE_NONE &&
        (!JsonParse_IsArray(&json, conditionList) || JsonParse_Count(&json, conditionList) < 1))
        ruleFault(&fault, 400, 5, "/rules/conditions", "invalid/missing parameters in body", "", "");

    if (fault.type == 0 && conditionList != JSON_PARSE_NONE && JsonParse_Count(&json, conditionList) > RULE_CONDITIONS_MAX)
        ruleFault(&fault, 400, 11, "/rules/conditions", "too many items in list", "", "");

    if (fault.type == 0 && actionList != JSON_PARSE_NONE &&
        (!JsonParse_IsArray(&json, actionList) || JsonParse_Count(&json, actionList) < 1))
        ruleFault(&fault, 400, 5, "/rules/actions", "invalid/missing parameters in body", "", "");

    if (fault.type == 0 && actionList != JSON_PARSE_NONE && JsonParse_Count(&json, actionList) > RULE_ACTIONS_MAX)
        ruleFault(&fault, 400, 11, "/rules/actions", "too many items in list", "", "");

    ref = JsonParse_Member(&json, 0, "status");
    text[0] = '\0';

    if (fault.type == 0 && ref != JSON_PARSE_NONE &&
        (!JsonParse_String(&json, ref, text, sizeof(text)) || (!Dc_streq(text, "enabled") && !Dc_streq(text, "disabled"))))
        ruleFault(&fault, 400, 7, "/rules/status", "invalid value, ", text, ", for parameter, status");

    ref = JsonParse_Member(&json, 0, "periodic");

    if (fault.type == 0 && ref != JSON_PARSE_NONE && !JsonParse_Long(&json, ref, &periodic))
        ruleFault(&fault, 400, 7, "/rules/periodic", "invalid value, ", "", ", for parameter, peridoc");

    ref = JsonParse_Member(&json, 0, "name");

    if (fault.type == 0 && ref != JSON_PARSE_NONE &&
        (!JsonParse_IsString(&json, ref) || !JsonParse_String(&json, ref, text, sizeof(text)) || text[0] == '\0' ||
         Dc_strnlen(text, sizeof(text)) > RULE_NAME_MAX))
    {
        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/rules/");
        U_sstream_put_ulonglong(&ss, id);
        U_sstream_put_str(&ss, "/name");
        ruleFault(&fault, 400, 7, address, "invalid value, ", text, ", for parameter, name");
    }

    if (fault.type == 0 && actionList != JSON_PARSE_NONE)
        (void)ruleActions(&json, actionList, &fault);

    if (fault.type == 0 && conditionList != JSON_PARSE_NONE)
        (void)ruleConditions(rules, &json, conditionList, conditions, &count, &fault);

    if (fault.type != 0)
    {
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("error"));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("address"));
        JsonWrite_String(out, DcStr_Bounded(fault.address, sizeof(fault.address)));
        JsonWrite_Key(out, DC_STR("description"));
        JsonWrite_String(out, DcStr_Bounded(fault.description, sizeof(fault.description)));
        JsonWrite_Key(out, DC_STR("type"));
        JsonWrite_Int(out, fault.type);
        JsonWrite_ObjectEnd(out);
        JsonWrite_ObjectEnd(out);
        JsonWrite_ArrayEnd(out);
        return fault.status;
    }

    /* every key good: each set, one success holding them in legacy's order */
    if (actionList != JSON_PARSE_NONE &&
        !ruleKeepList(rules, &json, actionList, &rule->actionsAt, &rule->actionsLength))
        return 503;

    if (conditionList != JSON_PARSE_NONE &&
        !ruleKeepList(rules, &json, conditionList, &rule->conditionsAt, &rule->conditionsLength))
        return 503;

    if (conditionList != JSON_PARSE_NONE)
    {
        Dc_memcpy(rule->conditions, conditions, sizeof(conditions));
        rule->conditionCount = count;
    }

    ref = JsonParse_Member(&json, 0, "name");

    if (ref != JSON_PARSE_NONE)
    {
        Dc_memset(rule->name, 0, sizeof(rule->name));
        (void)JsonParse_String(&json, ref, rule->name, sizeof(rule->name));
    }

    /* legacy's: a PUT without status enables the rule */
    ref = JsonParse_Member(&json, 0, "status");
    rule->isEnabled = ref == JSON_PARSE_NONE || !DcStr_EqualText(JsonParse_Raw(&json, ref), "disabled");

    if (JsonParse_Member(&json, 0, "periodic") != JSON_PARSE_NONE &&
        JsonParse_Long(&json, JsonParse_Member(&json, 0, "periodic"), &periodic))
        rule->periodicMs = (int32_t)periodic;

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("success"));
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < 4; i++)
    {
        static const char *const ordered[] = { "actions", "conditions", "name", "status" };

        ref = JsonParse_Member(&json, 0, ordered[i]);

        if (ref == JSON_PARSE_NONE)
            continue;

        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/rules/");
        U_sstream_put_ulonglong(&ss, id);
        U_sstream_put_str(&ss, "/");
        U_sstream_put_str(&ss, ordered[i]);
        JsonWrite_Key(out, DcStr_Make(address, U_sstream_pos(&ss)));
        (void)JsonCanon_Write(&json, ref, 0, 0, out);
    }

    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
    JsonWrite_ArrayEnd(out);
    rule->isSaveDue = 1;
    ruleEtag(rule, nowS, rules->poolUsed);
    return 200;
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

/* 1 when an event of ref triggers the rule, as legacy's indexRuleTriggers indexes it: a dx's
   item alone; a ddx's config/localtime alone; else any condition's item but stable's */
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

    *daySeconds = (uint32_t)(localS % RULE_DAY_S);
    *weekday = (uint32_t)((localS / RULE_DAY_S + 3) % 7) + 1;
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

/* legacy's evaluateRule: every condition holds for an event of ref (its number and previous),
   at nowS, the tick before at previousS */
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
            /* legacy's: a rule of a resource there is not disabled */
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

/* its actions run as legacy's triggerRule runs them: the owner's key put into each address; a
   GET or a DELETE, or an answer other than 200, ends the rest */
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
    DcStr written;
    U_SStream ss;
    uint32_t i;
    int isTriggered = 0;

    Dc_memcpy(copy, rules->pool + rule->actionsAt, rule->actionsLength);

    if (JsonParse_Document(&json, copy, rule->actionsLength, tokens, RULE_TOKENS) != DC_OK || !rules->sink.act)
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

        /* its key the owner's, a kept rule's, whose owner is not read, the rule's own */
        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/api/");

        if (rule->owner[0] != '\0')
            U_sstream_put_str(&ss, rule->owner);
        else
            U_sstream_put_str(&ss, "rule");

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
    ruleEtag(rule, nowS, rules->poolUsed);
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
