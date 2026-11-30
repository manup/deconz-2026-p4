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
   (src/api_write/api_write_rule.c), each error as legacy's first in its order, the lists as
   legacy writes them; a PUT's success; the answers as the REST API writes them. */

#include <string.h>
#include "harness.h"
#include "harness_rest.h"
#include "rest_rules_api.h"
#include "u_sstream_ex.h"
#include "dc_mem.h"
#include "rest_rules.h"

#define TEST_NOW 1795764000                 /* 2026-11-27 07:20:00 UTC */

static Rules s_rules;
static ApiWrite s_write;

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

static uint16_t testMakeRule(const RuleInput *input, DcStr owner)
{
    return Rules_Make(&s_rules, input, owner, TEST_NOW);
}

static int testSetRule(uint16_t id, const RuleInput *input)
{
    return Rules_Set(&s_rules, id, input, TEST_NOW);
}

static int testDeleteRule(uint16_t id)
{
    return Rules_Delete(&s_rules, id);
}

static const ApiWriteSink s_sink = { .makeRule = testMakeRule,
                                       .setRule = testSetRule,
                                       .deleteRule = testDeleteRule };
static const ApiWriteInputs s_in = { .state = { .rules = &s_rules }, .sink = &s_sink };

static const RestReads s_reads = { .state = &s_in.state };
static HarnessRest s_rest = { .in = &s_in, .reads = &s_reads, .get = RestRulesApi_Get, .write = &s_write };

/* the last call answered with status and its JSON whole */
static int testAnswerIs(uint16_t status, const char *expected)
{
    return HarnessRest_Is(&s_rest, status, expected);
}


/* POST's body refused: its answer the error expected */
static int testMakeRefused(const char *body, const char *expected)
{
    (void)HarnessRest_Call(&s_rest, HTTP_METHOD_POST, "/rules", body, (uint32_t)strlen(body));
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
    (void)HarnessRest_Call(&s_rest, HTTP_METHOD_POST, "/rules", good, sizeof(good) - 1);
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
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/rules/1", "", 200, 0) && strstr(s_rest.json, "\"Switch\"") &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/rules", "", 200, 0) &&
              HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/rules/9", "", 404, 0),
          "GET of the rule made, of the list, and of a rule there is not, through the REST API's dispatch");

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
                          "\"/resourcelinks/1\", \"method\": \"PUT\", \"body\": {}}]}",
                          "[{\"error\":{\"address\":\"/resourcelinks/1\",\"description\":\"Rule actions contain errors "
                          "or an action on a unsupported resource\",\"type\":608}}]"),
          "an action on a resource link (608), as deCONZ v2's checkActions has no such resource");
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
    (void)HarnessRest_Call(&s_rest, HTTP_METHOD_POST, "/rules", make, sizeof(make) - 1);

    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_PUT, "rules", 1, set, sizeof(set) - 1), "PUT: read and set");
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/name\":\"Got\",\"/rules/1/status\":\"disabled\"}}]") &&
              !Rules_Find(&s_rules, 1)->isEnabled && Rules_Find(&s_rules, 1)->periodicMs == 500,
          "one success holding each key's, the others as they were");

    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_PUT, "rules", 1, again, sizeof(again) - 1) &&
              Rules_Find(&s_rules, 1)->isEnabled,
          "a PUT without status enables it, as legacy's");
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/name\":\"Again\"}}]"), "and tells no status");

    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_PUT, "rules", 1, lists, sizeof(lists) - 1), "both lists");
    CHECK(testAnswerIs(200, "[{\"success\":{\"/rules/1/actions\":[{\"address\":\"/groups/1/action\",\"body\":{\"on\":"
                            "true},\"method\":\"PUT\"}],\"/rules/1/conditions\":[{\"address\":\"/sensors/4/state/"
                            "buttonevent\",\"operator\":\"eq\",\"value\":\"1002\"}]}}]"),
          "their success as legacy writes them, actions first");

    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_PUT, "rules", 1, owner, sizeof(owner) - 1) &&
              testAnswerIs(400, "[{\"error\":{\"address\":\"/rules/1\",\"description\":\"parameter,  not available\","
                           "\"type\":6}}]"),
          "a key legacy has not: not available (6)");
    CHECK(!HarnessRest_CallOne(&s_rest, HTTP_METHOD_PUT, "rules", 9, set, sizeof(set) - 1), "no such rule: none");
    CHECK(HarnessRest_CallOne(&s_rest, HTTP_METHOD_DELETE, "rules", 1, "", 0) &&
              testAnswerIs(200, "[{\"success\":{\"id\":\"1\"}}]") &&
              !HarnessRest_CallOne(&s_rest, HTTP_METHOD_DELETE, "rules", 1, "", 0),
          "DELETE: its id; again, none");
    (void)HarnessRest_Call(&s_rest, HTTP_METHOD_GET, "/rules/x", "", 0);
    CHECK(testAnswerIs(404, "[{\"error\":{\"address\":\"/rules/x\",\"description\":\"resource, /rules/x, not "
                            "available\",\"type\":3}}]"),
          "a GET of an id that is none: not available, no rule 0");
}

int main(void)
{
    testMake();
    testSet();
    return Harness_Finish("unit.rest_rules");
}
