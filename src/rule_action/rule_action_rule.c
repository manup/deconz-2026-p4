/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "json_canon.h"
#include "json_parse.h"
#include "u_sstream_ex.h"
#include "rule_action_inner.h"

#define RULE_ACTION_RULE_TOKENS 256         /* a body's conditions and actions */

/* a list's JSON as legacy writes it into text; 0 when it does not fit */
static int ruleActionRuleList(JsonParse *json, JsonParseRef list, char *text, DcStr *out)
{
    JsonWrite write;

    JsonWrite_Init(&write, text, RULE_TEXT_MAX);
    return JsonCanon_Write(json, list, 0, 0, &write) == DC_OK && JsonWrite_Finish(&write, out) == DC_OK;
}

/* a value's JSON as the call wrote it into raw */
static void ruleActionRuleRaw(JsonParse *json, JsonParseRef ref, char *raw, uint32_t *length)
{
    DcStr extent = JsonParse_Extent(json, ref);

    *length = 0;

    if (extent.length <= RULE_ACTION_RULE_RAW_MAX)
    {
        Dc_memcpy(raw, extent.text, extent.length);
        *length = extent.length;
    }
}

/* the first condition or action refused, as legacy's errorToMap names it; 1 when none is */
static int ruleActionRuleCheck(const Rules *rules, JsonParse *json, JsonParseRef actions, JsonParseRef conditions,
                               RuleActionWrite *write)
{
    char address[96];
    char method[16];
    RuleRefusal refusal = RULE_REFUSED_NONE;
    JsonParseRef element;
    uint32_t index = 0;

    if (actions != JSON_PARSE_NONE)
        refusal = Rules_CheckActions(json, actions, &index);

    address[0] = '\0';
    method[0] = '\0';

    if (refusal != RULE_REFUSED_NONE)
    {
        element = JsonParse_Element(json, actions, index);

        if (JsonParse_Member(json, element, "address") != JSON_PARSE_NONE)
            (void)JsonParse_String(json, JsonParse_Member(json, element, "address"), address, sizeof(address));

        if (JsonParse_Member(json, element, "method") != JSON_PARSE_NONE)
            (void)JsonParse_String(json, JsonParse_Member(json, element, "method"), method, sizeof(method));
    }

    if (refusal == RULE_REFUSED_ACTION_RESOURCE)
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_ACTION, DcStr_Bounded(address, sizeof(address)),
                              "Rule actions contain errors or an action on a unsupported resource", "", "", "");
    else if (refusal == RULE_REFUSED_ACTION_METHOD)
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("rules/method"), "invalid value, ",
                              method, ", for parameter, method", "");
    else if (refusal == RULE_REFUSED_ACTION_BODY)
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/rules/"), "body contains invalid JSON",
                              "", "", "");
    else if (refusal == RULE_REFUSED_ACTION_BODY_LONG)
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/rules/actions"),
                              "invalid value, body, for parameter, actions", "", "", "");

    if (refusal != RULE_REFUSED_NONE)
        return 0;

    if (conditions != JSON_PARSE_NONE)
        refusal = Rules_CheckConditions(rules, json, conditions, &index);

    if (refusal == RULE_REFUSED_NONE)
        return 1;

    element = JsonParse_Member(json, JsonParse_Element(json, conditions, index), "address");

    if (element != JSON_PARSE_NONE)
        (void)JsonParse_String(json, element, address, sizeof(address));

    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_CONDITION, DcStr_Bounded(address, sizeof(address)),
                          "Condition error", "", "", "");
    return 0;
}

/* 1 when list is an array of at least one; else 0, the answer its error */
static int ruleActionRuleHasList(JsonParse *json, JsonParseRef list, const char *address, RuleActionWrite *write)
{
    if (list != JSON_PARSE_NONE && JsonParse_IsArray(json, list) && JsonParse_Count(json, list) >= 1)
        return 1;

    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, DcStr_Bounded(address, 32),
                          "invalid/missing parameters in body", "", "", "");
    return 0;
}

/* 1 when list holds max at most; else 0, the answer its error */
static int ruleActionRuleFits(JsonParse *json, JsonParseRef list, const char *address, uint32_t max,
                              RuleActionWrite *write)
{
    if (JsonParse_Count(json, list) <= max)
        return 1;

    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_TOO_MANY_ITEMS, DcStr_Bounded(address, 32),
                          "too many items in list", "", "", "");
    return 0;
}

/* a PUT's list: none, or an array of 1 to max */
static int ruleActionRuleSetList(JsonParse *json, JsonParseRef list, const char *address, uint32_t max,
                                 RuleActionWrite *write)
{
    return list == JSON_PARSE_NONE ||
           (ruleActionRuleHasList(json, list, address, write) && ruleActionRuleFits(json, list, address, max, write));
}

/* status and periodic, of either call; 1 when good, else 0 and the answer its error */
static int ruleActionRuleStatus(JsonParse *json, RuleActionRuleBody *out, RuleActionWrite *write)
{
    JsonParseRef ref = JsonParse_Member(json, 0, "status");
    char status[12];
    long periodic = 0;

    status[0] = '\0';

    if (ref != JSON_PARSE_NONE && (!JsonParse_String(json, ref, status, sizeof(status)) ||
                                   (!Dc_streq(status, "enabled") && !Dc_streq(status, "disabled"))))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/rules/status"), "invalid value, ",
                              status, ", for parameter, status", "");
        return 0;
    }

    if (ref != JSON_PARSE_NONE)
    {
        out->input.hasStatus = 1;
        out->input.isEnabled = !Dc_streq(status, "disabled");
        ruleActionRuleRaw(json, ref, out->statusRaw, &out->statusRawLength);
    }

    ref = JsonParse_Member(json, 0, "periodic");

    /* legacy's misspelt parameter */
    if (ref != JSON_PARSE_NONE && !JsonParse_Long(json, ref, &periodic))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/rules/periodic"), "invalid value, ",
                              "", ", for parameter, peridoc", "");
        return 0;
    }

    out->input.hasPeriodic = ref != JSON_PARSE_NONE;
    out->input.periodicMs = (int32_t)periodic;
    return 1;
}

/* name, 1 to RULE_NAME_MAX; 0 when it is none of them */
static int ruleActionRuleName(JsonParse *json, JsonParseRef ref, RuleActionRuleBody *out)
{
    if (!JsonParse_IsString(json, ref) || !JsonParse_String(json, ref, out->input.name, sizeof(out->input.name)) ||
        out->input.name[0] == '\0' || Dc_strnlen(out->input.name, sizeof(out->input.name)) > RULE_NAME_MAX)
        return 0;

    out->input.hasName = 1;
    ruleActionRuleRaw(json, ref, out->nameRaw, &out->nameRawLength);
    return 1;
}

/* the lists as legacy writes them into out; 0 when one does not fit */
static int ruleActionRuleLists(JsonParse *json, JsonParseRef conditions, JsonParseRef actions, RuleActionRuleBody *out)
{
    if (conditions != JSON_PARSE_NONE && !ruleActionRuleList(json, conditions, out->conditions, &out->input.conditions))
        return 0;

    return actions == JSON_PARSE_NONE || ruleActionRuleList(json, actions, out->actions, &out->input.actions);
}

static int ruleActionRuleReadMake(const Rules *rules, const char *body, uint32_t length, RuleActionRuleBody *out,
                                  RuleActionWrite *write)
{
    static JsonParseToken tokens[RULE_ACTION_RULE_TOKENS];
    JsonParseRef conditions;
    JsonParseRef actions;
    JsonParse json;

    Dc_memset(out, 0, sizeof(*out));

    if (JsonParse_Document(&json, body, length, tokens, RULE_ACTION_RULE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/rules"), "body contains invalid JSON",
                              "", "", "");
        return 0;
    }

    conditions = JsonParse_Member(&json, 0, "conditions");
    actions = JsonParse_Member(&json, 0, "actions");

    /* legacy's first errors, in its order */
    if (JsonParse_Member(&json, 0, "name") == JSON_PARSE_NONE)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, DC_STR("/rules/name"),
                              "invalid/missing parameters in body", "", "", "");
        return 0;
    }

    if (!ruleActionRuleHasList(&json, conditions, "/rules/conditions", write) ||
        !ruleActionRuleHasList(&json, actions, "/rules/actions", write) ||
        !ruleActionRuleFits(&json, conditions, "/rules/conditions", RULE_CONDITIONS_MAX, write) ||
        !ruleActionRuleFits(&json, actions, "/rules/actions", RULE_ACTIONS_MAX, write) ||
        !ruleActionRuleStatus(&json, out, write))
        return 0;

    if (!ruleActionRuleName(&json, JsonParse_Member(&json, 0, "name"), out))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/rules/name"),
                              "invalid/missing parameters in body", "", "", "");
        return 0;
    }

    if (!ruleActionRuleCheck(rules, &json, actions, conditions, write))
        return 0;

    if (!ruleActionRuleLists(&json, conditions, actions, out))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_RULES_FULL, DC_STR("/rules/"),
                              "The Rule Engine has reached its maximum capacity of 500 rules", "", "", "");
        return 0;
    }

    return 1;
}

static int ruleActionRuleReadSet(const Rules *rules, uint16_t id, const char *body, uint32_t length,
                                 RuleActionRuleBody *out, RuleActionWrite *write)
{
    static const char *const known[] = { "name", "status", "actions", "conditions", "periodic" };
    static JsonParseToken tokens[RULE_ACTION_RULE_TOKENS];
    char address[32];
    JsonParseRef conditions;
    JsonParseRef actions;
    JsonParseRef name;
    JsonParseRef value;
    JsonParse json;
    U_SStream ss;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/rules/");
    U_sstream_put_ulonglong(&ss, id);

    if (JsonParse_Document(&json, body, length, tokens, RULE_ACTION_RULE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/rules"), "body contains invalid JSON",
                              "", "", "");
        return 0;
    }

    /* a key legacy has not: not available */
    for (name = JsonParse_NextMember(&json, 0, JSON_PARSE_NONE, &value); name != JSON_PARSE_NONE;
         name = JsonParse_NextMember(&json, 0, name, &value))
    {
        for (i = 0; i < sizeof(known) / sizeof(known[0]) && !DcStr_EqualText(JsonParse_Raw(&json, name), known[i]); i++)
        {
        }

        if (i == sizeof(known) / sizeof(known[0]))
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE,
                                  DcStr_Make(address, U_sstream_pos(&ss)), "parameter, ", "", " not available", "");
            return 0;
        }
    }

    conditions = JsonParse_Member(&json, 0, "conditions");
    actions = JsonParse_Member(&json, 0, "actions");

    if (!ruleActionRuleSetList(&json, conditions, "/rules/conditions", RULE_CONDITIONS_MAX, write) ||
        !ruleActionRuleSetList(&json, actions, "/rules/actions", RULE_ACTIONS_MAX, write) ||
        !ruleActionRuleStatus(&json, out, write))
        return 0;

    name = JsonParse_Member(&json, 0, "name");

    if (name != JSON_PARSE_NONE && !ruleActionRuleName(&json, name, out))
    {
        U_sstream_put_str(&ss, "/name");
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DcStr_Make(address, U_sstream_pos(&ss)),
                              "invalid value, ", out->input.name, ", for parameter, name", "");
        return 0;
    }

    if (!ruleActionRuleCheck(rules, &json, actions, conditions, write))
        return 0;

    if (!ruleActionRuleLists(&json, conditions, actions, out))
    {
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_INTERNAL, DcStr_Make(address, U_sstream_pos(&ss)),
                              "Internal error, no room for the rule", "", "", "");
        return 0;
    }

    /* legacy's: a PUT without status enables the rule */
    out->input.isEnabled = !out->input.hasStatus || out->input.isEnabled;
    out->input.hasStatus = 1;
    return 1;
}

/* the PUT's success, as legacy's: one holding each key's value as given, in the order of actions,
   conditions, name and status; periodic none */
static void ruleActionRuleSetAnswer(RuleActionWrite *write, uint16_t id, const RuleActionRuleBody *body)
{
    static const char *const keys[] = { "/actions", "/conditions", "/name", "/status" };
    char address[48];
    DcStr values[4];
    U_SStream ss;
    uint32_t count = 0;
    uint32_t i;

    values[0] = body->input.actions;
    values[1] = body->input.conditions;
    values[2] = DcStr_Make(body->nameRaw, body->nameRawLength);
    values[3] = DcStr_Make(body->statusRaw, body->statusRawLength);

    for (i = 0; i < 4; i++)
    {
        if (values[i].length == 0)
            continue;

        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/rules/");
        U_sstream_put_ulonglong(&ss, id);
        U_sstream_put_str(&ss, keys[i]);
        RuleActionInner_SuccessOf(write, DcStr_Make(address, U_sstream_pos(&ss)), values[i], count > 0);
        count++;
    }

    if (count == 0)
        RuleActionInner_Raw(write, DC_STR("{\"success\":{}}"));
}

void RuleAction_RuleCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, DcStr owner,
                           const char *body, uint32_t length)
{
    uint16_t id;

    RuleActionInner_Begin(write, model, 0, sink);

    if (!ruleActionRuleReadMake(sink->rules(sink->context), body, length, &write->rule, write))
        return;

    /* its owner the key of the call that makes it, as legacy's */
    id = sink->makeRule(sink->context, &write->rule.input, owner);

    if (id == 0)
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_RULES_FULL, DC_STR("/rules/"),
                              "The Rule Engine has reached its maximum capacity of 500 rules", "", "", "");
    else
        RuleActionInner_SuccessId(write, id);
}

int RuleAction_RuleSet(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                       const char *body, uint32_t length)
{
    char address[RULE_ACTION_ADDRESS_MAX];

    RuleActionInner_Begin(write, model, 0, sink);

    if (!Rules_Find(sink->rules(sink->context), id))
        return 0;

    if (!ruleActionRuleReadSet(sink->rules(sink->context), id, body, length, &write->rule, write))
        return 1;

    if (!sink->setRule(sink->context, id, &write->rule.input))
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_INTERNAL,
                              RuleActionInner_Address("/rules/", id, "", 0, address, sizeof(address)),
                              "Internal error, no room for the rule", "", "", "");
    else
        ruleActionRuleSetAnswer(write, id, &write->rule);

    return 1;
}

int RuleAction_RuleDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id)
{
    RuleActionInner_Begin(write, model, 0, sink);

    if (!sink->deleteRule(sink->context, id))
        return 0;

    RuleActionInner_SuccessId(write, id);
    return 1;
}
