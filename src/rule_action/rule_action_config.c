/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "json_parse.h"
#include "u_sstream_ex.h"
#include "rule_action_inner.h"

#define RULE_ACTION_CONFIG_TOKENS 128
#define RULE_ACTION_PERMIT_MAX 254          /* one Mgmt_Permit_Joining_req's longest; legacy opens again past it */
#define RULE_ACTION_UNLOCK_MAX 600          /* legacy's MAX_UNLOCK_GATEWAY_TIME */

/* A key's seconds, 0 to max; else legacy's invalid value, the value as it was given, its first
   octets, the fault: 0. */
static int ruleActionConfigSeconds(RuleActionWrite *write, JsonParse *json, JsonParseRef ref, const char *key,
                                   long max, long *seconds)
{
    DcStr written = JsonParse_Raw(json, ref);
    char address[32];
    char text[20];
    uint32_t length = written.length;
    U_SStream ss;

    *seconds = -1;

    if (JsonParse_Long(json, ref, seconds) && *seconds >= 0 && *seconds <= max)
        return 1;

    if (length > 16)
        length = 16;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/config/");
    U_sstream_put_str(&ss, key);
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_strn(&ss, written.text, length);
    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                          "invalid value, ", text, ", for parameter, ", key);
    return 0;
}

void RuleAction_Config(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, const char *body,
                       uint32_t length)
{
    JsonParseToken tokens[RULE_ACTION_CONFIG_TOKENS];
    JsonParseRef permit;
    JsonParseRef unlock;
    long permitS = -1;
    long unlockS = -1;
    JsonParse json;

    RuleActionInner_Begin(write, model, 0, sink);

    if (JsonParse_Document(&json, body, length, tokens, RULE_ACTION_CONFIG_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/config"),
                              "body contains invalid JSON", "", "", "");
        return;
    }

    permit = JsonParse_Member(&json, 0, "permitjoin");
    unlock = JsonParse_Member(&json, 0, "unlock");

    if (permit == JSON_PARSE_NONE && unlock == JSON_PARSE_NONE)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, DC_STR("/config"),
                              "missing parameters in body", "", "", "");
        return;
    }

    /* legacy's toInt and >= 0; 254 at most here, which one permit holds */
    if (permit != JSON_PARSE_NONE &&
        !ruleActionConfigSeconds(write, &json, permit, "permitjoin", RULE_ACTION_PERMIT_MAX, &permitS))
        return;

    if (permit != JSON_PARSE_NONE && sink->permitJoin(sink->context, (uint32_t)permitS) != DC_OK)
    {
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_BRIDGE_BUSY, DC_STR("/config/permitjoin"),
                              "the network is not up, or busy", "", "", "");
        return;
    }

    if (unlock != JSON_PARSE_NONE &&
        !ruleActionConfigSeconds(write, &json, unlock, "unlock", RULE_ACTION_UNLOCK_MAX, &unlockS))
        return;

    if (unlock != JSON_PARSE_NONE)
        sink->unlock(sink->context, (uint32_t)unlockS);

    if (permit != JSON_PARSE_NONE)
        RuleActionInner_SuccessInt(write, DC_STR("/config/permitjoin"), permitS);

    if (unlock != JSON_PARSE_NONE)
        RuleActionInner_SuccessInt(write, DC_STR("/config/unlock"), unlockS);
}
