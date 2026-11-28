/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* POST /schedules' refusals and PUT /schedules/<id>'s and DELETE's answers as legacy's
   createSchedule and setScheduleAttributes write them (src/rule_action/rule_action_schedule.c),
   each error's whole answer as the REST API writes it. */

#include <string.h>
#include "harness.h"
#include "harness_rest.h"
#include "u_sstream_ex.h"
#include "dc_mem.h"
#include "rest_schedules.h"

#define TEST_NOW 1795764000                 /* 2026-11-27 07:20:00 UTC */

static Schedules s_schedules;
static RuleActionWrite s_write;

static int testAct(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    (void)address;
    (void)method;
    (void)body;
    return 1;
}

static void testInit(void)
{
    ScheduleSink sink;

    Dc_memset(&sink, 0, sizeof(sink));
    sink.act = testAct;
    Schedules_Init(&s_schedules, &sink);
}

/* the sink's schedules, at the test's time */
static uint16_t testMakeSchedule(const char *body, uint32_t length, ScheduleFault *fault)
{
    return Schedules_Make(&s_schedules, body, length, TEST_NOW, fault);
}

static int testSetSchedule(uint16_t id, const char *body, uint32_t length, ScheduleSetResult *out)
{
    return Schedules_Set(&s_schedules, id, body, length, TEST_NOW, out);
}

static int testDeleteSchedule(uint16_t id)
{
    return Schedules_Delete(&s_schedules, id);
}

static const RuleActionSink s_sink = { .makeSchedule = testMakeSchedule,
                                       .setSchedule = testSetSchedule,
                                       .deleteSchedule = testDeleteSchedule };
static const RuleActionInputs s_in = { .sink = &s_sink };

static HarnessRest s_rest = { .in = &s_in, .get = HarnessRest_NoGet, .write = &s_write };

/* the last call answered with status and its JSON whole */
static int testAnswerIs(uint16_t status, const char *expected)
{
    return HarnessRest_Is(&s_rest, status, expected);
}

/* method on /schedules/<id> with body: 1 when the schedule is there, not answered 404 */
static int testOne(HttpMethod method, uint16_t id, const char *body, uint32_t length)
{
    char path[32];
    U_SStream ss;

    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_str(&ss, "/schedules/");
    U_sstream_put_ulonglong(&ss, id);
    (void)HarnessRest_Call(&s_rest, method, path, body, length);
    return s_rest.answer.status != 404;
}

/* POST's body refused: its answer the error expected */
static int testMakeRefused(const char *body, const char *expected)
{
    (void)HarnessRest_Call(&s_rest, HTTP_METHOD_POST, "/schedules", body, (uint32_t)strlen(body));
    return testAnswerIs(400, expected);
}

/* PUT's body: its answer the one expected */
static int testSet(const char *body, uint16_t status, const char *expected)
{

    if (!testOne(HTTP_METHOD_PUT, 1, body, (uint32_t)strlen(body)))
        return 0;

    return testAnswerIs(status, expected);
}

#define TEST_COMMAND "\"command\": {\"address\": \"/lights/1/state\", \"method\": \"PUT\", \"body\": {\"on\": true}}"

static void testMake(void)
{
    testInit();
    CHECK(testMakeRefused("{", "[{\"error\":{\"address\":\"/schedules\",\"description\":\"body contains invalid JSON\","
                               "\"type\":2}}]"),
          "a body that is no JSON (2)");
    CHECK(testMakeRefused("{\"name\": \"x\"}", "[{\"error\":{\"address\":\"/schedules\",\"description\":\"missing "
                                               "parameters in body\",\"type\":5}}]"),
          "no command or no time (5)");
    CHECK(testMakeRefused("{\"command\": {\"address\": \"/x\"}, \"time\": \"PT00:00:10\"}",
                          "[{\"error\":{\"address\":\"/schedules\",\"description\":\"invalid value for parameter "
                          "command\",\"type\":7}}]"),
          "a command without its method and body (7)");
    CHECK(testMakeRefused("{" TEST_COMMAND ", \"time\": \"\"}",
                          "[{\"error\":{\"address\":\"/schedules\",\"description\":\"missing parameter time or "
                          "localtime\",\"type\":5}}]"),
          "an empty time (5)");
    CHECK(testMakeRefused("{" TEST_COMMAND ", \"time\": \"PT00:00\"}",
                          "[{\"error\":{\"address\":\"/schedules\",\"description\":\"invalid value, PT00:00, for "
                          "parameter time\",\"type\":7}}]"),
          "a time legacy does not read (7)");
}

static void testSets(void)
{
    static const char body[] = "{\"name\": \"Morning\", " TEST_COMMAND ", \"time\": \"PT00:01:00\"}";
    testInit();
    (void)HarnessRest_Call(&s_rest, HTTP_METHOD_POST, "/schedules", body, sizeof(body) - 1);
    CHECK(testAnswerIs(200, "[{\"success\":{\"id\":\"1\"}}]"), "a schedule made: its id");
    CHECK(testSet("{\"status\": \"disabled\", \"name\": \"Evening\"}", 200,
                  "[{\"success\":{\"/schedules/1/name\":\"Evening\"}},{\"success\":{\"/schedules/1/status\":"
                  "\"disabled\"}}]"),
          "PUT: each key's success, in legacy's order");
    CHECK(testSet("{\"status\": \"later\", \"autodelete\": 1}", 400,
                  "[{\"error\":{\"address\":\"/schedules/1\",\"description\":\"invalid value, later, for parameter "
                  "status\",\"type\":7}},{\"error\":{\"address\":\"/schedules/1\",\"description\":\"invalid value for "
                  "parameter autodelete\",\"type\":7}}]"),
          "a status of neither, an autodelete of no bool: each its error, 400");
    CHECK(testSet("{\"name\": \"Night\", \"localtime\": \"T25:00\"}", 400,
                  "[{\"success\":{\"/schedules/1/name\":\"Night\"}},{\"error\":{\"address\":\"/schedules\","
                  "\"description\":\"invalid value, T25:00, for parameter localtime\",\"type\":7}}]"),
          "a time refused: its error at /schedules, last, the call ended");
    CHECK(testSet("[]", 400, "[{\"error\":{\"address\":\"/schedules/1\",\"description\":\"body contains invalid "
                             "JSON\",\"type\":2}}]"),
          "a body of no object (2)");
    CHECK(testOne(HTTP_METHOD_DELETE, 1, "", 0) &&
              testAnswerIs(200, "[{\"success\":\"/schedules/1 deleted.\"}]") &&
              !testOne(HTTP_METHOD_DELETE, 1, "", 0),
          "DELETE: legacy's success of a text; again, none");
    (void)HarnessRest_Call(&s_rest, HTTP_METHOD_GET, "/schedules/x", "", 0);
    CHECK(testAnswerIs(404, "[{\"error\":{\"address\":\"/schedules/x\",\"description\":\"resource, /schedules/x, not "
                            "available\",\"type\":3}}]"),
          "a GET of an id that is none: not available, no schedule 0");
}

int main(void)
{
    testMake();
    testSets();
    return Harness_Finish("unit.rest_schedules");
}
