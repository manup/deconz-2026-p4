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
#include "rest_id.h"
#include "rest_rules.h"

#define REST_RULES_TOKENS 160
#define REST_RULES_BODY_TOKENS 256        /* a body's conditions and actions */

/* its conditions as legacy's getRule writes them: each value as text */
static void restRulesConditions(const Rules *rules, const Rule *rule, JsonWrite *out)
{
    static char copy[RULE_TEXT_MAX];
    JsonParseToken tokens[REST_RULES_TOKENS];
    DcStr text = Rules_Conditions(rules, rule);
    JsonParseRef condition;
    JsonParseRef value;
    JsonParse json;
    uint32_t i;

    Dc_memcpy(copy, text.text, text.length);
    JsonWrite_ArrayBegin(out);

    if (JsonParse_Document(&json, copy, text.length, tokens, REST_RULES_TOKENS) == DC_OK && JsonParse_IsArray(&json, 0))
    {
        for (i = 0; i < JsonParse_Count(&json, 0); i++)
        {
            condition = JsonParse_Element(&json, 0, i);
            value = JsonParse_Member(&json, condition, "value");
            JsonWrite_ObjectBegin(out);
            JsonWrite_Key(out, DC_STR("address"));
            JsonWrite_Raw(out, JsonParse_Extent(&json, JsonParse_Member(&json, condition, "address")));
            JsonWrite_Key(out, DC_STR("operator"));
            JsonWrite_Raw(out, JsonParse_Extent(&json, JsonParse_Member(&json, condition, "operator")));

            if (value != JSON_PARSE_NONE && JsonParse_IsString(&json, value))
            {
                JsonWrite_Key(out, DC_STR("value"));
                JsonWrite_Raw(out, JsonParse_Extent(&json, value));
            }
            else if (value != JSON_PARSE_NONE)
            {
                JsonWrite_Key(out, DC_STR("value"));
                JsonWrite_String(out, JsonParse_Raw(&json, value));
            }

            JsonWrite_ObjectEnd(out);
        }
    }

    JsonWrite_ArrayEnd(out);
}

static void restRulesWrite(const Rules *rules, const Rule *rule, JsonWrite *out)
{
    char time[DC_TIME_TEXT_LENGTH + 1];
    DcStr actions = Rules_Actions(rules, rule);

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("actions"));
    JsonWrite_Raw(out, actions);
    JsonWrite_Key(out, DC_STR("conditions"));
    restRulesConditions(rules, rule, out);
    JsonWrite_Key(out, DC_STR("created"));
    JsonWrite_String(out, DcStr_Bounded(rule->created, sizeof(rule->created)));
    JsonWrite_Key(out, DC_STR("etag"));
    JsonWrite_String(out, DcStr_Bounded(rule->etag, sizeof(rule->etag)));
    JsonWrite_Key(out, DC_STR("lasttriggered"));

    if (rule->lastTriggeredS == 0)
    {
        JsonWrite_String(out, DC_STR("none"));
    }
    else
    {
        DcTime_UtcText((uint64_t)rule->lastTriggeredS * 1000u, time);
        JsonWrite_String(out, DcStr_Bounded(time, sizeof(time)));
    }

    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DcStr_Bounded(rule->name, sizeof(rule->name)));
    JsonWrite_Key(out, DC_STR("owner"));
    JsonWrite_String(out, DcStr_Bounded(rule->owner, sizeof(rule->owner)));
    JsonWrite_Key(out, DC_STR("periodic"));
    JsonWrite_Int(out, rule->periodicMs);
    JsonWrite_Key(out, DC_STR("status"));

    if (rule->isEnabled)
        JsonWrite_String(out, DC_STR("enabled"));
    else
        JsonWrite_String(out, DC_STR("disabled"));

    JsonWrite_Key(out, DC_STR("timestriggered"));
    JsonWrite_UInt(out, rule->timesTriggered);
    JsonWrite_ObjectEnd(out);
}

int RestRules_Rule(const Rules *rules, uint16_t id, JsonWrite *out)
{
    const Rule *rule = Rules_Find(rules, id);

    if (!rule)
        return 0;

    restRulesWrite(rules, rule, out);
    return 1;
}

void RestRules_List(const Rules *rules, JsonWrite *out)
{
    static uint16_t ids[RULE_MAX];
    char text[REST_ID_TEXT_MAX];
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < RULE_MAX; i++)
    {
        if (Rules_Find(rules, rules->entries[i].id))
            ids[count++] = rules->entries[i].id;
    }

    RestId_Sort(ids, count);
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, RestId_Text(ids[i], text));
        restRulesWrite(rules, Rules_Find(rules, ids[i]), out);
    }

    JsonWrite_ObjectEnd(out);
}

/* a list's JSON as legacy writes it into text; 0 when it does not fit */
static int restRulesList(JsonParse *json, JsonParseRef list, char *text, DcStr *out)
{
    JsonWrite write;

    JsonWrite_Init(&write, text, RULE_TEXT_MAX);
    return JsonCanon_Write(json, list, 0, 0, &write) == DC_OK && JsonWrite_Finish(&write, out) == DC_OK;
}

/* a value's JSON as the call wrote it into raw */
static void restRulesRaw(JsonParse *json, JsonParseRef ref, char *raw, uint32_t *length)
{
    DcStr extent = JsonParse_Extent(json, ref);

    *length = 0;

    if (extent.length <= REST_RULES_RAW_MAX)
    {
        Dc_memcpy(raw, extent.text, extent.length);
        *length = extent.length;
    }
}

/* the first condition or action refused, as legacy's errorToMap names it; 1 when none is */
static int restRulesCheck(const Rules *rules, JsonParse *json, JsonParseRef actions, JsonParseRef conditions,
                          RestAnswer *answer)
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
        RestApi_ErrorOf(answer, 400, REST_ERR_ACTION, DcStr_Bounded(address, sizeof(address)),
                        "Rule actions contain errors or an action on a unsupported resource", "", "", "");
    else if (refusal == RULE_REFUSED_ACTION_METHOD)
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("rules/method"), "invalid value, ", method,
                        ", for parameter, method", "");
    else if (refusal == RULE_REFUSED_ACTION_BODY)
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/rules/"), "body contains invalid JSON", "", "",
                        "");
    else if (refusal == RULE_REFUSED_ACTION_BODY_LONG)
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/rules/actions"),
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

    RestApi_ErrorOf(answer, 400, REST_ERR_CONDITION, DcStr_Bounded(address, sizeof(address)), "Condition error", "",
                    "", "");
    return 0;
}

/* 1 when list is an array of at least one; else 0, the answer its error */
static int restRulesHasList(JsonParse *json, JsonParseRef list, const char *address, RestAnswer *answer)
{
    if (list != JSON_PARSE_NONE && JsonParse_IsArray(json, list) && JsonParse_Count(json, list) >= 1)
        return 1;

    RestApi_ErrorOf(answer, 400, REST_ERR_MISSING_PARAMETER, DcStr_Bounded(address, 32),
                    "invalid/missing parameters in body", "", "", "");
    return 0;
}

/* 1 when list holds max at most; else 0, the answer its error */
static int restRulesFits(JsonParse *json, JsonParseRef list, const char *address, uint32_t max, RestAnswer *answer)
{
    if (JsonParse_Count(json, list) <= max)
        return 1;

    RestApi_ErrorOf(answer, 400, REST_ERR_TOO_MANY_ITEMS, DcStr_Bounded(address, 32), "too many items in list", "", "",
                    "");
    return 0;
}

/* a PUT's list: none, or an array of 1 to max */
static int restRulesSetList(JsonParse *json, JsonParseRef list, const char *address, uint32_t max, RestAnswer *answer)
{
    return list == JSON_PARSE_NONE ||
           (restRulesHasList(json, list, address, answer) && restRulesFits(json, list, address, max, answer));
}

/* status and periodic, of either call; 1 when good, else 0 and the answer its error */
static int restRulesStatus(JsonParse *json, RestRulesBody *out, RestAnswer *answer)
{
    JsonParseRef ref = JsonParse_Member(json, 0, "status");
    char status[12];
    long periodic = 0;

    status[0] = '\0';

    if (ref != JSON_PARSE_NONE && (!JsonParse_String(json, ref, status, sizeof(status)) ||
                                   (!Dc_streq(status, "enabled") && !Dc_streq(status, "disabled"))))
    {
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/rules/status"), "invalid value, ", status,
                        ", for parameter, status", "");
        return 0;
    }

    if (ref != JSON_PARSE_NONE)
    {
        out->input.hasStatus = 1;
        out->input.isEnabled = !Dc_streq(status, "disabled");
        restRulesRaw(json, ref, out->statusRaw, &out->statusRawLength);
    }

    ref = JsonParse_Member(json, 0, "periodic");

    /* legacy's misspelt parameter */
    if (ref != JSON_PARSE_NONE && !JsonParse_Long(json, ref, &periodic))
    {
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/rules/periodic"), "invalid value, ", "",
                        ", for parameter, peridoc", "");
        return 0;
    }

    out->input.hasPeriodic = ref != JSON_PARSE_NONE;
    out->input.periodicMs = (int32_t)periodic;
    return 1;
}

/* name, 1 to RULE_NAME_MAX; 0 when it is none of them */
static int restRulesName(JsonParse *json, JsonParseRef ref, RestRulesBody *out)
{
    if (!JsonParse_IsString(json, ref) || !JsonParse_String(json, ref, out->input.name, sizeof(out->input.name)) ||
        out->input.name[0] == '\0' || Dc_strnlen(out->input.name, sizeof(out->input.name)) > RULE_NAME_MAX)
        return 0;

    out->input.hasName = 1;
    restRulesRaw(json, ref, out->nameRaw, &out->nameRawLength);
    return 1;
}

/* the lists as legacy writes them into out; 0 when one does not fit */
static int restRulesLists(JsonParse *json, JsonParseRef conditions, JsonParseRef actions, RestRulesBody *out)
{
    if (conditions != JSON_PARSE_NONE && !restRulesList(json, conditions, out->conditions, &out->input.conditions))
        return 0;

    return actions == JSON_PARSE_NONE || restRulesList(json, actions, out->actions, &out->input.actions);
}

int RestRules_ReadMake(const Rules *rules, const char *body, uint32_t length, RestRulesBody *out, RestAnswer *answer)
{
    static JsonParseToken tokens[REST_RULES_BODY_TOKENS];
    JsonParseRef conditions;
    JsonParseRef actions;
    JsonParse json;

    Dc_memset(out, 0, sizeof(*out));

    if (JsonParse_Document(&json, body, length, tokens, REST_RULES_BODY_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/rules"), "body contains invalid JSON", "", "", "");
        return 0;
    }

    conditions = JsonParse_Member(&json, 0, "conditions");
    actions = JsonParse_Member(&json, 0, "actions");

    /* legacy's first errors, in its order */
    if (JsonParse_Member(&json, 0, "name") == JSON_PARSE_NONE)
    {
        RestApi_ErrorOf(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/rules/name"),
                        "invalid/missing parameters in body", "", "", "");
        return 0;
    }

    if (!restRulesHasList(&json, conditions, "/rules/conditions", answer) ||
        !restRulesHasList(&json, actions, "/rules/actions", answer) ||
        !restRulesFits(&json, conditions, "/rules/conditions", RULE_CONDITIONS_MAX, answer) ||
        !restRulesFits(&json, actions, "/rules/actions", RULE_ACTIONS_MAX, answer) ||
        !restRulesStatus(&json, out, answer))
        return 0;

    if (!restRulesName(&json, JsonParse_Member(&json, 0, "name"), out))
    {
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/rules/name"),
                        "invalid/missing parameters in body", "", "", "");
        return 0;
    }

    if (!restRulesCheck(rules, &json, actions, conditions, answer))
        return 0;

    if (!restRulesLists(&json, conditions, actions, out))
    {
        RestApi_ErrorOf(answer, 400, REST_ERR_RULES_FULL, DC_STR("/rules/"),
                        "The Rule Engine has reached its maximum capacity of 500 rules", "", "", "");
        return 0;
    }

    return 1;
}

int RestRules_ReadSet(const Rules *rules, uint16_t id, const char *body, uint32_t length, RestRulesBody *out,
                      RestAnswer *answer)
{
    static const char *const known[] = { "name", "status", "actions", "conditions", "periodic" };
    static JsonParseToken tokens[REST_RULES_BODY_TOKENS];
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

    if (JsonParse_Document(&json, body, length, tokens, REST_RULES_BODY_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/rules"), "body contains invalid JSON", "", "", "");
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
            RestApi_ErrorOf(answer, 400, REST_ERR_PARAMETER_NOT_AVAILABLE, DcStr_Make(address, U_sstream_pos(&ss)),
                            "parameter, ", "", " not available", "");
            return 0;
        }
    }

    conditions = JsonParse_Member(&json, 0, "conditions");
    actions = JsonParse_Member(&json, 0, "actions");

    if (!restRulesSetList(&json, conditions, "/rules/conditions", RULE_CONDITIONS_MAX, answer) ||
        !restRulesSetList(&json, actions, "/rules/actions", RULE_ACTIONS_MAX, answer) ||
        !restRulesStatus(&json, out, answer))
        return 0;

    name = JsonParse_Member(&json, 0, "name");

    if (name != JSON_PARSE_NONE && !restRulesName(&json, name, out))
    {
        U_sstream_put_str(&ss, "/name");
        RestApi_ErrorOf(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Make(address, U_sstream_pos(&ss)),
                        "invalid value, ", out->input.name, ", for parameter, name", "");
        return 0;
    }

    if (!restRulesCheck(rules, &json, actions, conditions, answer))
        return 0;

    if (!restRulesLists(&json, conditions, actions, out))
    {
        RestApi_ErrorOf(answer, 503, REST_ERR_INTERNAL, DcStr_Make(address, U_sstream_pos(&ss)),
                        "Internal error, no room for the rule", "", "", "");
        return 0;
    }

    /* legacy's: a PUT without status enables the rule */
    out->input.isEnabled = !out->input.hasStatus || out->input.isEnabled;
    out->input.hasStatus = 1;
    return 1;
}

void RestRules_SetAnswer(uint16_t id, const RestRulesBody *body, RestAnswer *answer)
{
    static const char *const keys[] = { "/actions", "/conditions", "/name", "/status" };
    char address[48];
    DcStr values[4];
    U_SStream ss;
    uint32_t i;

    values[0] = body->input.actions;
    values[1] = body->input.conditions;
    values[2] = DcStr_Make(body->nameRaw, body->nameRawLength);
    values[3] = DcStr_Make(body->statusRaw, body->statusRawLength);
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("success"));
    JsonWrite_ObjectBegin(&answer->json);

    for (i = 0; i < 4; i++)
    {
        if (values[i].length == 0)
            continue;

        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/rules/");
        U_sstream_put_ulonglong(&ss, id);
        U_sstream_put_str(&ss, keys[i]);
        JsonWrite_Key(&answer->json, DcStr_Make(address, U_sstream_pos(&ss)));
        JsonWrite_Raw(&answer->json, values[i]);
    }

    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}
