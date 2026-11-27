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
#include "json_parse.h"
#include "u_sstream_ex.h"
#include "rest_rules.h"

#define REST_RULES_TOKENS 160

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

static int restRulesBefore(uint16_t a, uint16_t b)
{
    char ta[6] = { 0, 0, 0, 0, 0, 0 };
    char tb[6] = { 0, 0, 0, 0, 0, 0 };
    U_SStream ss;

    U_sstream_init(&ss, ta, sizeof(ta));
    U_sstream_put_ulonglong(&ss, a);
    U_sstream_init(&ss, tb, sizeof(tb));
    U_sstream_put_ulonglong(&ss, b);
    return Dc_memcmp(ta, tb, sizeof(ta)) < 0;
}

void RestRules_List(const Rules *rules, JsonWrite *out)
{
    static uint16_t ids[RULE_MAX];
    char text[8];
    uint32_t count = 0;
    U_SStream ss;
    uint16_t swap;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < RULE_MAX; i++)
    {
        if (Rules_Find(rules, rules->entries[i].id))
            ids[count++] = rules->entries[i].id;
    }

    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && restRulesBefore(ids[j], ids[j - 1]); j--)
        {
            swap = ids[j];
            ids[j] = ids[j - 1];
            ids[j - 1] = swap;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, ids[i]);
        JsonWrite_Key(out, DcStr_Make(text, U_sstream_pos(&ss)));
        restRulesWrite(rules, Rules_Find(rules, ids[i]), out);
    }

    JsonWrite_ObjectEnd(out);
}
