/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_rules: POST /rules' and PUT /rules/<id>'s bodies read as legacy's createRule and
   updateRule check them, each error as legacy's first in its order, the lists as legacy writes
   them; a PUT's success; GET's objects. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "rest_rules.h"

#define TEST_NOW 1795764000                 /* 2026-11-27 07:20:00 UTC */

static Rules s_rules;
static RestRulesBody s_body;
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

static void testAnswerInit(void)
{
    Dc_memset(&s_answer, 0, sizeof(s_answer));
    JsonWrite_Init(&s_answer.json, s_room, sizeof(s_room));
}

static int testAnswerIs(uint16_t status, const char *expected)
{
    DcStr text;

    return s_answer.status == status && JsonWrite_Finish(&s_answer.json, &text) == DC_OK &&
           strcmp(s_room, expected) == 0;
}

/* POST's body refused: its answer the error expected */
static int testMakeRefused(const char *body, const char *expected)
{
    testAnswerInit();
    return !RestRules_ReadMake(&s_rules, body, (uint32_t)strlen(body), &s_body, &s_answer) &&
           testAnswerIs(400, expected);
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
    CHECK(RestRules_ReadMake(&s_rules, good, sizeof(good) - 1, &s_body, &s_answer) && s_body.input.hasName &&
              Dc_streq(s_body.input.name, "Switch") && !s_body.input.hasStatus && s_body.input.periodicMs == 500 &&
              DcStr_EqualText(s_body.input.actions,
                              "[{\"address\":\"/groups/1/action\",\"body\":{\"on\":true},\"method\":\"PUT\"}]") &&
              DcStr_EqualText(s_body.input.conditions, "[{\"address\":\"/sensors/4/state/buttonevent\","
                                                       "\"operator\":\"eq\",\"value\":\"1002\"}]"),
          "a good body: its keys, its lists as legacy writes them");
    id = Rules_Make(&s_rules, &s_body.input, DC_STR("KEY"), TEST_NOW);
    CHECK(id == 1 && Rules_Find(&s_rules, id)->isEnabled && Rules_Find(&s_rules, id)->conditionCount == 1,
          "made of it, enabled without a status");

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
    testAnswerInit();
    (void)RestRules_ReadMake(&s_rules, make, sizeof(make) - 1, &s_body, &s_answer);
    (void)Rules_Make(&s_rules, &s_body.input, DC_STR("KEY"), TEST_NOW);

    testAnswerInit();
    CHECK(RestRules_ReadSet(&s_rules, 1, set, sizeof(set) - 1, &s_body, &s_answer) &&
              Rules_Set(&s_rules, 1, &s_body.input, TEST_NOW),
          "PUT: read and set");
    RestRules_SetAnswer(1, &s_body, &s_answer);
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/name\":\"Got\",\"/rules/1/status\":\"disabled\"}}]") &&
              !Rules_Find(&s_rules, 1)->isEnabled && Rules_Find(&s_rules, 1)->periodicMs == 500,
          "one success holding each key's, the others as they were");

    testAnswerInit();
    CHECK(RestRules_ReadSet(&s_rules, 1, again, sizeof(again) - 1, &s_body, &s_answer) &&
              Rules_Set(&s_rules, 1, &s_body.input, TEST_NOW) && Rules_Find(&s_rules, 1)->isEnabled,
          "a PUT without status enables it, as legacy's");
    RestRules_SetAnswer(1, &s_body, &s_answer);
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/name\":\"Again\"}}]"), "and tells no status");

    testAnswerInit();
    CHECK(RestRules_ReadSet(&s_rules, 1, lists, sizeof(lists) - 1, &s_body, &s_answer), "both lists");
    RestRules_SetAnswer(1, &s_body, &s_answer);
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/actions\":[{\"address\":\"/groups/1/action\",\"body\":{\"on\":"
                            "true},\"method\":\"PUT\"}],\"/rules/1/conditions\":[{\"address\":\"/sensors/4/state/"
                            "buttonevent\",\"operator\":\"eq\",\"value\":\"1002\"}]}}]"),
          "their success as legacy writes them, actions first");

    testAnswerInit();
    CHECK(!RestRules_ReadSet(&s_rules, 1, owner, sizeof(owner) - 1, &s_body, &s_answer) &&
              testAnswerIs(400, "[{\"error\":{\"address\":\"/rules/1\",\"description\":\"parameter,  not "
                                "available\",\"type\":6}}]"),
          "a key legacy has not: not available (6)");
}

int main(void)
{
    testMake();
    testSet();
    return Harness_Finish("unit.rest_rules");
}
