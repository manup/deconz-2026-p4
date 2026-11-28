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
#include "u_sstream_ex.h"
#include "rule_action_inner.h"

/* POST's refusal as legacy's errorToMap names it */
static void ruleActionScheduleFault(RuleActionWrite *write, const ScheduleFault *fault)
{
    DcStr address = DC_STR("/schedules");
    uint32_t type = RULE_ACTION_ERR_INVALID_JSON;
    const char *a = "body contains invalid JSON";
    const char *b = "";
    const char *c = "";

    if (fault->refusal == SCHEDULE_REFUSED_MISSING)
    {
        type = RULE_ACTION_ERR_MISSING_PARAMETER;
        a = "missing parameters in body";
    }
    else if (fault->refusal == SCHEDULE_REFUSED_COMMAND)
    {
        type = RULE_ACTION_ERR_INVALID_VALUE;
        a = "invalid value for parameter command";
    }
    else if (fault->refusal == SCHEDULE_REFUSED_NO_TIME)
    {
        type = RULE_ACTION_ERR_MISSING_PARAMETER;
        a = "missing parameter time or localtime";
    }
    else if (fault->refusal == SCHEDULE_REFUSED_TIME)
    {
        type = RULE_ACTION_ERR_INVALID_VALUE;
        a = "invalid value, ";
        b = fault->text;
        c = ", for parameter time";
    }
    else if (fault->refusal == SCHEDULE_REFUSED_FULL)
    {
        /* p4's list full, which legacy has not */
        type = RULE_ACTION_ERR_SENSOR_LIST_FULL;
        a = "list full";
    }

    RuleActionInner_Fault(write, 400, type, address, a, b, c, "");
}

void RuleAction_ScheduleCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                               const char *body, uint32_t length)
{
    ScheduleFault fault;
    uint16_t id;

    RuleActionInner_Begin(write, model, 0, sink);
    id = sink->makeSchedule(sink->context, body, length, &fault);

    if (id == 0)
        ruleActionScheduleFault(write, &fault);
    else
        RuleActionInner_SuccessId(write, id);
}

/* one key's error of a PUT, as legacy writes it */
static void ruleActionScheduleKeyError(RuleActionWrite *write, const ScheduleKeyResult *result, DcStr address)
{
    if (result->fault.refusal == SCHEDULE_REFUSED_JSON)
    {
        RuleActionInner_Error(write, RULE_ACTION_ERR_INVALID_JSON, address, "body contains invalid JSON", "", "", "");
        return;
    }

    /* a time refused at /schedules, as legacy's */
    if (result->fault.refusal == SCHEDULE_REFUSED_TIME)
        address = DC_STR("/schedules");

    if (result->fault.refusal == SCHEDULE_REFUSED_COMMAND || Dc_streq(result->key, "autodelete"))
        RuleActionInner_Error(write, RULE_ACTION_ERR_INVALID_VALUE, address, "invalid value for parameter ",
                              result->key, "", "");
    else
        RuleActionInner_Error(write, RULE_ACTION_ERR_INVALID_VALUE, address, "invalid value, ", result->fault.text,
                              ", for parameter ", result->key);
}

int RuleAction_ScheduleSet(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length)
{
    const ScheduleSetResult *result = &write->schedule;
    const ScheduleKeyResult *key;
    char address[RULE_ACTION_ADDRESS_MAX];
    char keyAddress[RULE_ACTION_ADDRESS_MAX];
    DcStr at;
    uint32_t i;

    RuleActionInner_Begin(write, model, 0, sink);

    if (!sink->setSchedule(sink->context, id, body, length, &write->schedule))
        return 0;

    at = RuleActionInner_Address("/schedules/", id, "", 0, address, sizeof(address));

    for (i = 0; i < result->count; i++)
    {
        key = &result->keys[i];

        if (key->fault.refusal != SCHEDULE_REFUSED_NONE)
        {
            ruleActionScheduleKeyError(write, key, at);
            write->status = 400;
            continue;
        }

        RuleActionInner_SuccessOf(write, RuleActionInner_Address("/schedules/", id, "", key->key, keyAddress,
                                                                 sizeof(keyAddress)),
                                  key->raw, 0);
    }

    if (result->isFull)
        write->status = 503;

    return 1;
}

int RuleAction_ScheduleDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id)
{
    char text[48];
    U_SStream ss;

    RuleActionInner_Begin(write, model, 0, sink);

    if (!sink->deleteSchedule(sink->context, id))
        return 0;

    /* legacy's success of a text alone */
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "/schedules/");
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, " deleted.");
    RuleActionInner_SuccessText(write, DC_STR(""), DcStr_Make(text, U_sstream_pos(&ss)));
    return 1;
}
