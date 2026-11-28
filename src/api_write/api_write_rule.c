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
#include "api_write_inner.h"


/* a list's JSON as legacy writes it into text; 0 when it does not fit */
static int apiWriteRuleList(JsonParse *json, JsonParseRef list, char *text, DcStr *out)
{
    JsonWrite write;

    JsonWrite_Init(&write, text, RULE_TEXT_MAX);
    return JsonCanon_Write(json, list, 0, 0, &write) == DC_OK && JsonWrite_Finish(&write, out) == DC_OK;
}

/* a value's JSON as the call wrote it into raw */
static void apiWriteRuleRaw(JsonParse *json, JsonParseRef ref, char *raw, uint32_t *length)
{
    DcStr extent = JsonParse_Extent(json, ref);

    *length = 0;

    if (extent.length <= API_WRITE_RULE_RAW_MAX)
    {
        Dc_memcpy(raw, extent.text, extent.length);
        *length = extent.length;
    }
}

/* the first condition or action refused, as legacy's errorToMap names it; 1 when none is */
static int apiWriteRuleCheck(const Rules *rules, JsonParse *json, JsonParseRef actions, JsonParseRef conditions,
                               ApiWrite *write)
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
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_ACTION, DcStr_Bounded(address, sizeof(address)),
                              "Rule actions contain errors or an action on a unsupported resource", "", "", "");
    else if (refusal == RULE_REFUSED_ACTION_METHOD)
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("rules/method"), "invalid value, ",
                              method, ", for parameter, method", "");
    else if (refusal == RULE_REFUSED_ACTION_BODY)
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/rules/"), "body contains invalid JSON",
                              "", "", "");
    else if (refusal == RULE_REFUSED_ACTION_BODY_LONG)
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/rules/actions"),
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

    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_CONDITION, DcStr_Bounded(address, sizeof(address)),
                          "Condition error", "", "", "");
    return 0;
}

/* 1 when list is an array of at least one; else 0, the answer its error */
static int apiWriteRuleHasList(JsonParse *json, JsonParseRef list, DcStr address, ApiWrite *write)
{
    if (list != JSON_PARSE_NONE && JsonParse_IsArray(json, list) && JsonParse_Count(json, list) >= 1)
        return 1;

    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_MISSING_PARAMETER, address,
                          "invalid/missing parameters in body", "", "", "");
    return 0;
}

/* 1 when list holds max at most; else 0, the answer its error */
static int apiWriteRuleFits(JsonParse *json, JsonParseRef list, DcStr address, uint32_t max, ApiWrite *write)
{
    if (JsonParse_Count(json, list) <= max)
        return 1;

    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_TOO_MANY_ITEMS, address,
                          "too many items in list", "", "", "");
    return 0;
}

/* a PUT's list: none, or an array of 1 to max */
static int apiWriteRuleSetList(JsonParse *json, JsonParseRef list, DcStr address, uint32_t max,
                                 ApiWrite *write)
{
    return list == JSON_PARSE_NONE ||
           (apiWriteRuleHasList(json, list, address, write) && apiWriteRuleFits(json, list, address, max, write));
}

/* status and periodic, of either call; 1 when good, else 0 and the answer its error */
static int apiWriteRuleStatus(JsonParse *json, ApiWriteRuleBody *out, ApiWrite *write)
{
    JsonParseRef ref = JsonParse_Member(json, 0, "status");
    char status[12];
    long periodic = 0;

    status[0] = '\0';

    if (ref != JSON_PARSE_NONE && (!JsonParse_String(json, ref, status, sizeof(status)) ||
                                   (!Dc_streq(status, "enabled") && !Dc_streq(status, "disabled"))))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/rules/status"), "invalid value, ",
                              status, ", for parameter, status", "");
        return 0;
    }

    if (ref != JSON_PARSE_NONE)
    {
        out->input.hasStatus = 1;
        out->input.isEnabled = !Dc_streq(status, "disabled");
        apiWriteRuleRaw(json, ref, out->statusRaw, &out->statusRawLength);
    }

    ref = JsonParse_Member(json, 0, "periodic");

    /* legacy's misspelt parameter */
    if (ref != JSON_PARSE_NONE && !JsonParse_Long(json, ref, &periodic))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/rules/periodic"), "invalid value, ",
                              "", ", for parameter, peridoc", "");
        return 0;
    }

    out->input.hasPeriodic = ref != JSON_PARSE_NONE;
    out->input.periodicMs = (int32_t)periodic;
    return 1;
}

/* name, 1 to RULE_NAME_MAX; 0 when it is none of them */
static int apiWriteRuleName(JsonParse *json, JsonParseRef ref, ApiWriteRuleBody *out)
{
    if (!JsonParse_IsString(json, ref) || !JsonParse_String(json, ref, out->input.name, sizeof(out->input.name)) ||
        out->input.name[0] == '\0' || Dc_strnlen(out->input.name, sizeof(out->input.name)) > RULE_NAME_MAX)
        return 0;

    out->input.hasName = 1;
    apiWriteRuleRaw(json, ref, out->nameRaw, &out->nameRawLength);
    return 1;
}

/* the lists as legacy writes them into out; 0 when one does not fit */
static int apiWriteRuleLists(JsonParse *json, JsonParseRef conditions, JsonParseRef actions, ApiWriteRuleBody *out)
{
    if (conditions != JSON_PARSE_NONE && !apiWriteRuleList(json, conditions, out->conditions, &out->input.conditions))
        return 0;

    return actions == JSON_PARSE_NONE || apiWriteRuleList(json, actions, out->actions, &out->input.actions);
}

static int apiWriteRuleReadMake(const Rules *rules, DcStr body, ApiWriteRuleBody *out,
                                  ApiWrite *write)
{
    JsonParseRef conditions;
    JsonParseRef actions;
    JsonParse json;

    Dc_memset(out, 0, sizeof(*out));

    if (JsonParse_Document(&json, body.text, body.length, write->tokens, API_WRITE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/rules"), "body contains invalid JSON",
                              "", "", "");
        return 0;
    }

    conditions = JsonParse_Member(&json, 0, "conditions");
    actions = JsonParse_Member(&json, 0, "actions");

    /* legacy's first errors, in its order */
    if (JsonParse_Member(&json, 0, "name") == JSON_PARSE_NONE)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_MISSING_PARAMETER, DC_STR("/rules/name"),
                              "invalid/missing parameters in body", "", "", "");
        return 0;
    }

    if (!apiWriteRuleHasList(&json, conditions, DC_STR("/rules/conditions"), write) ||
        !apiWriteRuleHasList(&json, actions, DC_STR("/rules/actions"), write) ||
        !apiWriteRuleFits(&json, conditions, DC_STR("/rules/conditions"), RULE_CONDITIONS_MAX, write) ||
        !apiWriteRuleFits(&json, actions, DC_STR("/rules/actions"), RULE_ACTIONS_MAX, write) ||
        !apiWriteRuleStatus(&json, out, write))
        return 0;

    if (!apiWriteRuleName(&json, JsonParse_Member(&json, 0, "name"), out))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/rules/name"),
                              "invalid/missing parameters in body", "", "", "");
        return 0;
    }

    if (!apiWriteRuleCheck(rules, &json, actions, conditions, write))
        return 0;

    if (!apiWriteRuleLists(&json, conditions, actions, out))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_RULES_FULL, DC_STR("/rules/"),
                              "The Rule Engine has reached its maximum capacity of 500 rules", "", "", "");
        return 0;
    }

    return 1;
}

static int apiWriteRuleReadSet(const Rules *rules, uint16_t id, DcStr body, ApiWriteRuleBody *out,
                                 ApiWrite *write)
{
    static const char *const known[] = { "name", "status", "actions", "conditions", "periodic" };
    char address[32];
    DcStr at;
    JsonParseRef conditions;
    JsonParseRef actions;
    JsonParseRef name;
    JsonParseRef value;
    JsonParse json;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    at = ApiWriteInner_Address("/rules/", id, "", 0, address, sizeof(address));

    if (JsonParse_Document(&json, body.text, body.length, write->tokens, API_WRITE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/rules"), "body contains invalid JSON",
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
            ApiWriteInner_Fault(write, 400, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE,
                                  at, "parameter, ", "", " not available", "");
            return 0;
        }
    }

    conditions = JsonParse_Member(&json, 0, "conditions");
    actions = JsonParse_Member(&json, 0, "actions");

    if (!apiWriteRuleSetList(&json, conditions, DC_STR("/rules/conditions"), RULE_CONDITIONS_MAX, write) ||
        !apiWriteRuleSetList(&json, actions, DC_STR("/rules/actions"), RULE_ACTIONS_MAX, write) ||
        !apiWriteRuleStatus(&json, out, write))
        return 0;

    name = JsonParse_Member(&json, 0, "name");

    if (name != JSON_PARSE_NONE && !apiWriteRuleName(&json, name, out))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE,
                              ApiWriteInner_Address("/rules/", id, "/name", 0, address, sizeof(address)),
                              "invalid value, ", out->input.name, ", for parameter, name", "");
        return 0;
    }

    if (!apiWriteRuleCheck(rules, &json, actions, conditions, write))
        return 0;

    if (!apiWriteRuleLists(&json, conditions, actions, out))
    {
        ApiWriteInner_Fault(write, 503, API_WRITE_ERR_INTERNAL, at,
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
static void apiWriteRuleSetAnswer(ApiWrite *write, uint16_t id, const ApiWriteRuleBody *body)
{
    static const char *const keys[] = { "/actions", "/conditions", "/name", "/status" };
    char address[48];
    DcStr values[4];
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

        ApiWriteInner_SuccessOf(write, ApiWriteInner_Address("/rules/", id, keys[i], 0, address, sizeof(address)),
                                  values[i], count > 0);
        count++;
    }

    if (count == 0)
        ApiWriteInner_NoneSet(write);
}

void ApiWriteRule_Create(ApiWrite *write, DcStr owner, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    const ApiWriteSink *sink = in->sink;
    uint16_t id;

    if (!apiWriteRuleReadMake(in->state.rules, body, &write->rule, write))
        return;

    /* its owner the key of the call that makes it, as legacy's */
    id = sink->makeRule(&write->rule.input, owner);

    if (id == 0)
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_RULES_FULL, DC_STR("/rules/"),
                              "The Rule Engine has reached its maximum capacity of 500 rules", "", "", "");
    else
        ApiWriteInner_SuccessId(write, id);
}

int ApiWriteRule_Set(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    const ApiWriteSink *sink = in->sink;
    char address[API_WRITE_ADDRESS_MAX];

    if (!Rules_Find(in->state.rules, id))
        return 0;

    if (!apiWriteRuleReadSet(in->state.rules, id, body, &write->rule, write))
        return 1;

    if (!sink->setRule(id, &write->rule.input))
        ApiWriteInner_Fault(write, 503, API_WRITE_ERR_INTERNAL,
                              ApiWriteInner_Address("/rules/", id, "", 0, address, sizeof(address)),
                              "Internal error, no room for the rule", "", "", "");
    else
        apiWriteRuleSetAnswer(write, id, &write->rule);

    return 1;
}

int ApiWriteRule_Delete(ApiWrite *write, uint16_t id)
{
    const ApiWriteInputs *in = write->in;
    const ApiWriteSink *sink = in->sink;
    if (!sink->deleteRule(id))
        return 0;

    ApiWriteInner_SuccessId(write, id);
    return 1;
}
