/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* POST /rules' and PUT /rules/<id>'s bodies read as legacy's createRule and updateRule check them
   (src/rule_action/rule_action_rule.c), each error as legacy's first in its order, the lists as
   legacy writes them; a PUT's success; the answers as the REST API writes them. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "rest_rules.h"

#define TEST_NOW 1795764000                 /* 2026-11-27 07:20:00 UTC */

static Rules s_rules;
static RuleActionWrite s_write;
static RestAnswer s_answer;
static char s_room[4096];

/* sensors 4 and 9 are there, each with every item but state/humidity */
static int testItemOf(void *context, const RuleItemRef *ref, RuleItem *out)
{
    (void)context;
    Dc_memset(out, 0, sizeof(*out));

    if (ref->resource != RULE_RESOURCE_SENSOR || (ref->id != 4 && ref->id != 9))
        return 0;

    out->hasItem = !Dc_streq(ref->name, "state/humidity");
    return 1;
}

static void testInit(void)
{
    RuleSink sink;

    Dc_memset(&sink, 0, sizeof(sink));
    sink.item = testItemOf;
    Rules_Init(&s_rules, &sink);
}

/* the sink's rules: made and set at the test's time */
static const Rules *testRules(void *context)
{
    (void)context;
    return &s_rules;
}

static uint16_t testMakeRule(void *context, const RuleInput *input, DcStr owner)
{
    (void)context;
    return Rules_Make(&s_rules, input, owner, TEST_NOW);
}

static int testSetRule(void *context, uint16_t id, const RuleInput *input)
{
    (void)context;
    return Rules_Set(&s_rules, id, input, TEST_NOW);
}

static int testDeleteRule(void *context, uint16_t id)
{
    (void)context;
    return Rules_Delete(&s_rules, id);
}

static const RuleActionSink s_sink = { .rules = testRules,
                                       .makeRule = testMakeRule,
                                       .setRule = testSetRule,
                                       .deleteRule = testDeleteRule };
static const RuleActionInputs s_in = { .sink = &s_sink };

static void testAnswerInit(void)
{
    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_room, sizeof(s_room));
}

static int testAnswerIs(uint16_t status, const char *expected)
{
    DcStr text;

    RestApi_WriteAnswers(&s_answer, &s_write);
    return s_answer.status == status && JsonWrite_Finish(&s_answer.json, &text) == DC_OK &&
           strcmp(s_room, expected) == 0;
}

/* POST's body refused: its answer the error expected */
static int testMakeRefused(const char *body, const char *expected)
{
    testAnswerInit();
    RuleAction_RuleCreate(&s_write, &s_in, DC_STR("KEY"), body, (uint32_t)strlen(body));
    return testAnswerIs(400, expected);
}

#define TEST_CONDITION "{\"address\": \"/sensors/4/state/buttonevent\", \"operator\": \"eq\", \"value\": \"1002\"}"
#define TEST_ACTION "{\"address\": \"/groups/1/action\", \"method\": \"PUT\", \"body\": {\"on\": true}}"

static void testMake(void)
{
    static const char good[] = "{\"name\": \"Switch\", \"periodic\": 500, \"conditions\": [" TEST_CONDITION
                               "], \"actions\": [" TEST_ACTION "]}";
    uint16_t id;

    testInit();
    testAnswerInit();
    RuleAction_RuleCreate(&s_write, &s_in, DC_STR("KEY"), good, sizeof(good) - 1);
    CHECK(s_write.rule.input.hasName && Dc_streq(s_write.rule.input.name, "Switch") && !s_write.rule.input.hasStatus &&
              s_write.rule.input.periodicMs == 500 &&
              DcStr_EqualText(s_write.rule.input.actions,
                              "[{\"address\":\"/groups/1/action\",\"body\":{\"on\":true},\"method\":\"PUT\"}]") &&
              DcStr_EqualText(s_write.rule.input.conditions, "[{\"address\":\"/sensors/4/state/buttonevent\","
                                                             "\"operator\":\"eq\",\"value\":\"1002\"}]"),
          "a good body: its keys, its lists as legacy writes them");
    id = 1;
    CHECK(testAnswerIs(200, "[{\"success\":{\"id\":\"1\"}}]") && Rules_Find(&s_rules, id)->isEnabled &&
              Rules_Find(&s_rules, id)->conditionCount == 1 && Dc_streq(Rules_Find(&s_rules, id)->owner, "KEY"),
          "made of it, enabled without a status, its owner the key; its id");

    CHECK(testMakeRefused("[1]", "[{\"error\":{\"address\":\"/rules\",\"description\":\"body contains invalid JSON\","
                                 "\"type\":2}}]"),
          "no object: invalid JSON (2)");
    CHECK(testMakeRefused("{\"conditions\": [], \"actions\": []}",
                          "[{\"error\":{\"address\":\"/rules/name\",\"description\":\"invalid/missing parameters in "
                          "body\",\"type\":5}}]"),
          "no name: invalid/missing parameters (5), first");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [" TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION
                          "," TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION
                          "," TEST_CONDITION "]}",
                          "[{\"error\":{\"address\":\"/rules/actions\",\"description\":\"invalid/missing parameters in "
                          "body\",\"type\":5}}]"),
          "no actions before nine conditions, as legacy's order has them");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [" TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION
                          "," TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION "," TEST_CONDITION
                          "," TEST_CONDITION "], \"actions\": [" TEST_ACTION "]}",
                          "[{\"error\":{\"address\":\"/rules/conditions\",\"description\":\"too many items in list\","
                          "\"type\":11}}]"),
          "nine conditions: too many (11)");
    CHECK(testMakeRefused("{\"name\": \"x\", \"status\": \"on\", \"conditions\": [" TEST_CONDITION "], \"actions\": ["
                          TEST_ACTION "]}",
                          "[{\"error\":{\"address\":\"/rules/status\",\"description\":\"invalid value, on, for "
                          "parameter, status\",\"type\":7}}]"),
          "a status of neither enabled nor disabled (7)");
    CHECK(testMakeRefused("{\"name\": \"x\", \"periodic\": \"often\", \"conditions\": [" TEST_CONDITION
                          "], \"actions\": [" TEST_ACTION "]}",
                          "[{\"error\":{\"address\":\"/rules/periodic\",\"description\":\"invalid value, , for "
                          "parameter, peridoc\",\"type\":7}}]"),
          "a periodic of no number (7), legacy's misspelt parameter");
    CHECK(testMakeRefused("{\"name\": \"\", \"conditions\": [" TEST_CONDITION "], \"actions\": [" TEST_ACTION "]}",
                          "[{\"error\":{\"address\":\"/rules/name\",\"description\":\"invalid/missing parameters in "
                          "body\",\"type\":7}}]"),
          "an empty name (7)");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [" TEST_CONDITION "], \"actions\": [{\"address\": "
                          "\"/dev/x\", \"method\": \"PUT\", \"body\": {}}]}",
                          "[{\"error\":{\"address\":\"/dev/x\",\"description\":\"Rule actions contain errors or an "
                          "action on a unsupported resource\",\"type\":608}}]"),
          "an action on a resource legacy takes not (608)");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [" TEST_CONDITION "], \"actions\": [{\"address\": "
                          "\"http://x/y\", \"method\": \"POST\", \"body\": {}}]}",
                          "[{\"error\":{\"address\":\"http://x/y\",\"description\":\"Rule actions contain errors or an "
                          "action on a unsupported resource\",\"type\":608}}]"),
          "a webhook: 608 until http_client exists");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [" TEST_CONDITION "], \"actions\": [{\"address\": "
                          "\"/groups/1/action\", \"method\": \"PATCH\", \"body\": {}}]}",
                          "[{\"error\":{\"address\":\"rules/method\",\"description\":\"invalid value, PATCH, for "
                          "parameter, method\",\"type\":7}}]"),
          "a method of neither PUT, POST, DELETE nor GET (7)");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [" TEST_CONDITION "], \"actions\": [{\"address\": "
                          "\"/groups/1/action\", \"method\": \"PUT\", \"body\": 1}]}",
                          "[{\"error\":{\"address\":\"/rules/\",\"description\":\"body contains invalid JSON\","
                          "\"type\":2}}]"),
          "an action's body of no object (2)");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [{\"address\": \"/sensors/99/state/flag\", \"operator\": "
                          "\"eq\", \"value\": \"1\"}], \"actions\": [" TEST_ACTION "]}",
                          "[{\"error\":{\"address\":\"/sensors/99/state/flag\",\"description\":\"Condition error\","
                          "\"type\":607}}]"),
          "a condition of a sensor there is not (607)");
    CHECK(testMakeRefused("{\"name\": \"x\", \"conditions\": [{\"address\": \"/sensors/4/state/humidity\", "
                          "\"operator\": \"gt\", \"value\": \"10\"}], \"actions\": [" TEST_ACTION "]}",
                          "[{\"error\":{\"address\":\"/sensors/4/state/humidity\",\"description\":\"Condition error\","
                          "\"type\":607}}]"),
          "a condition of an item its sensor has not (607)");
}

static void testSet(void)
{
    static const char make[] = "{\"name\": \"Switch\", \"periodic\": 500, \"conditions\": [" TEST_CONDITION
                               "], \"actions\": [" TEST_ACTION "]}";
    static const char set[] = "{\"name\": \"Got\", \"status\": \"disabled\"}";
    static const char again[] = "{\"name\": \"Again\"}";
    static const char owner[] = "{\"owner\": \"x\"}";
    static const char lists[] = "{\"actions\": [" TEST_ACTION "], \"conditions\": [" TEST_CONDITION "]}";

    testInit();
    RuleAction_RuleCreate(&s_write, &s_in, DC_STR("KEY"), make, sizeof(make) - 1);

    testAnswerInit();
    CHECK(RuleAction_RuleSet(&s_write, &s_in, 1, set, sizeof(set) - 1), "PUT: read and set");
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/name\":\"Got\",\"/rules/1/status\":\"disabled\"}}]") &&
              !Rules_Find(&s_rules, 1)->isEnabled && Rules_Find(&s_rules, 1)->periodicMs == 500,
          "one success holding each key's, the others as they were");

    testAnswerInit();
    CHECK(RuleAction_RuleSet(&s_write, &s_in, 1, again, sizeof(again) - 1) && Rules_Find(&s_rules, 1)->isEnabled,
          "a PUT without status enables it, as legacy's");
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/name\":\"Again\"}}]"), "and tells no status");

    testAnswerInit();
    CHECK(RuleAction_RuleSet(&s_write, &s_in, 1, lists, sizeof(lists) - 1), "both lists");
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/actions\":[{\"address\":\"/groups/1/action\",\"body\":{\"on\":"
                            "true},\"method\":\"PUT\"}],\"/rules/1/conditions\":[{\"address\":\"/sensors/4/state/"
                            "buttonevent\",\"operator\":\"eq\",\"value\":\"1002\"}]}}]"),
          "their success as legacy writes them, actions first");

    testAnswerInit();
    CHECK(RuleAction_RuleSet(&s_write, &s_in, 1, owner, sizeof(owner) - 1) &&
              testAnswerIs(400, "[{\"error\":{\"address\":\"/rules/1\",\"description\":\"parameter,  not "
                                "available\",\"type\":6}}]"),
          "a key legacy has not: not available (6)");
    CHECK(!RuleAction_RuleSet(&s_write, &s_in, 9, set, sizeof(set) - 1), "no such rule: none");
    testAnswerInit();
    CHECK(RuleAction_RuleDelete(&s_write, &s_in, 1) && testAnswerIs(200, "[{\"success\":{\"id\":\"1\"}}]") &&
              !RuleAction_RuleDelete(&s_write, &s_in, 1),
          "DELETE: its id; again, none");
}

int main(void)
{
    testMake();
    testSet();
    return Harness_Finish("unit.rest_rules");
}
