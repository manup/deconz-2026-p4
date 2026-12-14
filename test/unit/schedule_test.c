/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/schedule/schedule: schedules as deCONZ v2's jsonToSchedule reads them and its
   scheduleTimerFired fires them: a time once, a weekday's time, a timer and its repeats, in
   UTC or local time; a schedule late not fired; each one's JSON as deCONZ v2 keeps it; a kept
   JSON of SCHEDULE_TEXT_MAX or longer not taken back. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "schedule.h"

#define TEST_NOW 1795764000                 /* 2026-11-27 07:20:00 UTC, a Friday */

static Schedules s_schedules;
static char s_acted[256];
static uint32_t s_actCount;

static int testAct(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    Dc_memset(s_acted, 0, sizeof(s_acted));
    Dc_memcpy(s_acted, method.text, method.length);
    s_acted[method.length] = ' ';
    Dc_memcpy(s_acted + method.length + 1, address.text, address.length);
    s_acted[method.length + 1 + address.length] = ' ';
    Dc_memcpy(s_acted + method.length + 2 + address.length, body.text, body.length);
    s_actCount++;
    return 1;
}

static DcStatus testOffset(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    (void)utcS;
    *offsetS = 3600;
    return DC_OK;
}

static uint32_t testRandom(void *context)
{
    (void)context;
    return 99;
}

static void testInit(void)
{
    ScheduleSink sink;

    sink.act = testAct;
    sink.offset = testOffset;
    sink.offsetContext = 0;
    sink.random = testRandom;
    sink.context = 0;
    Schedules_Init(&s_schedules, &sink);
    s_actCount = 0;
}

static uint16_t testMake(const char *body, ScheduleFault *fault)
{
    return Schedules_Make(&s_schedules, DcStr_Make(body, (uint32_t)strlen(body)), TEST_NOW, fault);
}

static int testHas(uint16_t id, const char *text)
{
    const Schedule *schedule = Schedules_Find(&s_schedules, id);
    char copy[SCHEDULE_TEXT_MAX];
    DcStr json;

    if (!schedule)
        return 0;

    json = Schedules_Text(&s_schedules, schedule);
    Dc_memcpy(copy, json.text, json.length);
    copy[json.length] = '\0';
    return strstr(copy, text) != 0;
}

/* json padded with spaces before its last character to length */
static DcStr testPadded(char *out, const char *json, uint32_t length)
{
    uint32_t n = (uint32_t)strlen(json);

    Dc_memcpy(out, json, n - 1);
    Dc_memset(out + n - 1, ' ', length - n);
    out[length - 1] = json[n - 1];
    return DcStr_Make(out, length);
}

static void testRefused(void)
{
    ScheduleFault fault;

    testInit();
    CHECK(testMake("{", &fault) == 0 && fault.refusal == SCHEDULE_REFUSED_JSON, "a body that is no JSON");
    CHECK(testMake("{\"name\": \"x\"}", &fault) == 0 && fault.refusal == SCHEDULE_REFUSED_MISSING,
          "no command or no time: missing");
    CHECK(testMake("{\"command\": {\"address\": \"/x\"}, \"time\": \"PT00:00:10\"}", &fault) == 0 &&
              fault.refusal == SCHEDULE_REFUSED_COMMAND,
          "a command without its method and body");
    CHECK(testMake("{\"command\": {\"address\": \"/x\", \"method\": \"PUT\", \"body\": {}}, \"time\": \"PT00:00\"}",
                   &fault) == 0 &&
              fault.refusal == SCHEDULE_REFUSED_TIME && strcmp(fault.text, "PT00:00") == 0,
          "a time deCONZ v2 does not read: refused, its text");
}

static void testTimer(void)
{
    static const char body[] = "{\"command\": {\"address\": \"/api/KEY/lights/5/state\", \"method\": \"PUT\", "
                               "\"body\": {\"on\": false}}, \"time\": \"PT00:00:10\"}";
    ScheduleFault fault;
    const Schedule *schedule;
    uint16_t id = testMake(body, &fault);
    int64_t atS = 0;

    schedule = Schedules_Find(&s_schedules, id);
    CHECK(id == 1 && schedule && schedule->kind == SCHEDULE_TIMER && schedule->dueS == TEST_NOW + 10 &&
              schedule->startS == TEST_NOW && schedule->isSaveDue,
          "a timer: id 1, due in 10 s, its start now, its row to write");
    CHECK(testHas(id, "\"name\":\"Schedule 1\"") && testHas(id, "\"created\":\"2026-11-27T07:20:00\"") &&
              testHas(id, "\"etag\":\"") && testHas(id, "{\"command\":{\"address\""),
          "its JSON as deCONZ v2 keeps it: its name, created, etag, members in order");
    CHECK(Schedules_NextDeadline(&s_schedules, &atS) && atS == TEST_NOW + 10, "its deadline");
    Schedules_Turn(&s_schedules, TEST_NOW + 9);
    CHECK(s_actCount == 0, "not before its time");
    Schedules_Turn(&s_schedules, TEST_NOW + 10);
    CHECK(s_actCount == 1 && strcmp(s_acted, "PUT /api/KEY/lights/5/state {\"on\":false}") == 0 &&
              !Schedules_Find(&s_schedules, id),
          "at its time its command, its body as deCONZ v2 writes it; then deleted itself");
}

static void testRepeated(void)
{
    ScheduleFault fault;
    uint16_t id;
    uint32_t i;

    testInit();
    id = testMake("{\"command\": {\"address\": \"/a\", \"method\": \"PUT\", \"body\": {}}, \"time\": \"R03/PT00:00:05\", "
                  "\"autodelete\": false}",
                  &fault);

    for (i = 1; i <= 4; i++)
        Schedules_Turn(&s_schedules, TEST_NOW + 5 * (int64_t)i);

    CHECK(s_actCount == 3 && Schedules_Find(&s_schedules, id) && !Schedules_Find(&s_schedules, id)->isEnabled &&
              testHas(id, "\"status\":\"disabled\""),
          "R03: three runs, each 5 s after the last; then disabled, kept without autodelete");
}

static void testWeekly(void)
{
    ScheduleFault fault;
    uint16_t id;

    testInit();
    /* Friday 07:20 UTC is 08:20 local: Saturday 07:00 local the next */
    id = testMake("{\"command\": {\"address\": \"/a\", \"method\": \"PUT\", \"body\": {}}, \"localtime\": "
                  "\"W2/T07:00:00\"}",
                  &fault);
    CHECK(id && Schedules_Find(&s_schedules, id)->dueS == TEST_NOW + 22 * 3600 + 40 * 60,
          "W2 (Saturday) 07:00 local: Saturday 06:00 UTC");
    Schedules_Turn(&s_schedules, Schedules_Find(&s_schedules, id)->dueS);
    CHECK(s_actCount == 1 && Schedules_Find(&s_schedules, id)->dueS == TEST_NOW + 22 * 3600 + 40 * 60 + 7 * 86400,
          "fired, then due the next Saturday");
}

static void testOnce(void)
{
    char text[32];
    ScheduleFault fault;
    uint16_t id;

    testInit();
    id = testMake("{\"command\": {\"address\": \"/a\", \"method\": \"PUT\", \"body\": {}}, \"localtime\": "
                  "\"2026-11-27T09:00:00\", \"autodelete\": false}",
                  &fault);
    CHECK(id && Schedules_Find(&s_schedules, id)->dueS == TEST_NOW + 40 * 60 - 3600 + 3600,
          "a time once in local time: its UTC");
    Schedules_TimeText(&s_schedules, Schedules_Find(&s_schedules, id), 0, text, sizeof(text));
    CHECK(strcmp(text, "2026-11-27T08:00:00") == 0, "its time in UTC, as deCONZ v2's object writes it");
    Schedules_Turn(&s_schedules, TEST_NOW + 3 * 3600);
    CHECK(s_actCount == 0 && s_schedules.stats.missed == 1 && !Schedules_Find(&s_schedules, id)->isEnabled,
          "late by more than 5 s: not fired, disabled");
}

static void testSet(void)
{
    static const char body[] = "{\"name\": \"Morning\", \"command\": {\"address\": \"/a\", \"method\": \"PUT\", "
                               "\"body\": {}}, \"time\": \"PT00:01:00\"}";
    ScheduleSetResult result;
    ScheduleFault fault;
    uint16_t id;

    testInit();
    id = testMake(body, &fault);
    CHECK(testMake(body, &fault) == 2 && testHas(2, "\"name\":\"Morning 2\""),
          "a name another has: deCONZ v2's suffix, kept");
    CHECK(Schedules_Set(&s_schedules, id, DC_STR("{\"status\": \"disabled\", \"name\": \"Evening\"}"), TEST_NOW,
                        &result) &&
              result.count == 2 && Dc_streq(result.keys[0].key, "name") &&
              DcStr_EqualText(result.keys[0].raw, "\"Evening\"") && Dc_streq(result.keys[1].key, "status") &&
              result.keys[1].fault.refusal == SCHEDULE_REFUSED_NONE && !result.isRefused &&
              Schedules_Find(&s_schedules, id)->dueS == 0 && testHas(id, "\"name\":\"Evening\""),
          "PUT: each key set in deCONZ v2's order; disabled, no firing; its JSON written again");
    CHECK(Schedules_Set(&s_schedules, id, DC_STR("{\"status\": \"enabled\"}"), TEST_NOW + 100, &result) &&
              Schedules_Find(&s_schedules, id)->dueS == TEST_NOW + 160,
          "enabled again: its next firing from then, where deCONZ v2's fires at once");
    CHECK(Schedules_Set(&s_schedules, id, DC_STR("{\"status\": \"later\"}"), TEST_NOW, &result) && result.count == 1 &&
              result.keys[0].fault.refusal == SCHEDULE_REFUSED_VALUE && strcmp(result.keys[0].fault.text, "later") == 0,
          "a status of neither: refused, its text");
    CHECK(!Schedules_Set(&s_schedules, 9, DC_STR("{}"), TEST_NOW, &result), "no such schedule: none");
    CHECK(Schedules_Delete(&s_schedules, id) && !Schedules_Find(&s_schedules, id) && !Schedules_Delete(&s_schedules, 9),
          "DELETE: gone; one there is not, none");
    CHECK(s_schedules.entries[0].id == id && s_schedules.entries[0].isSaveDue, "its entry held for its row's delete");
    Schedules_Saved(&s_schedules, &s_schedules.entries[0]);
    CHECK(s_schedules.entries[0].id == 0 && Schedules_Text(&s_schedules, &s_schedules.entries[0]).length == 0,
          "its row with the store: the entry free, its text too");
}

static void testRestore(void)
{
    static const char row[] = "{\"autodelete\":false,\"command\":{\"address\":\"/a\",\"body\":{},\"method\":\"PUT\"},"
                              "\"name\":\"Kept\",\"time\":\"PT00:00:30\"}";

    testInit();
    CHECK(Schedules_Restore(&s_schedules, 7, DC_STR(row), TEST_NOW) && testHas(7, "\"name\":\"Kept\"") &&
              Schedules_Find(&s_schedules, 7)->dueS == TEST_NOW + 30 && !Schedules_Find(&s_schedules, 7)->isSaveDue,
          "a row taken back: its text as it was, a timer from now, as deCONZ v2's load starts it");
}

/* a kept JSON of SCHEDULE_TEXT_MAX or longer, as deCONZ v2 may have kept: not taken back,
   counted; one shorter taken back and fired */
static void testRestoreLong(void)
{
    static const char row[] = "{\"autodelete\":false,\"command\":{\"address\":\"/a\",\"body\":{},\"method\":\"PUT\"},"
                              "\"name\":\"Kept\",\"time\":\"PT00:00:30\"}";
    static char text[SCHEDULE_TEXT_MAX + 64];

    testInit();
    CHECK(!Schedules_Restore(&s_schedules, 7, testPadded(text, row, sizeof(text)), TEST_NOW) &&
              !Schedules_Find(&s_schedules, 7) && s_schedules.stats.tooLong == 1 && s_schedules.stats.full == 0,
          "a row longer than SCHEDULE_TEXT_MAX: not taken back, counted apart from a full pool");
    CHECK(!Schedules_Restore(&s_schedules, 8, testPadded(text, row, SCHEDULE_TEXT_MAX), TEST_NOW) &&
              s_schedules.stats.tooLong == 2,
          "one of SCHEDULE_TEXT_MAX: not taken back, counted");
    CHECK(Schedules_Restore(&s_schedules, 9, testPadded(text, row, SCHEDULE_TEXT_MAX - 1), TEST_NOW) &&
              Schedules_Text(&s_schedules, Schedules_Find(&s_schedules, 9)).length == SCHEDULE_TEXT_MAX - 1,
          "one shorter: taken back whole");
    Schedules_Turn(&s_schedules, TEST_NOW + 30);
    CHECK(s_actCount == 1 && strcmp(s_acted, "PUT /a {}") == 0, "and fired at its time");
}

/* ids rows hold, a refused row's too, and ids taken back or given in the run: never given to a
   new schedule, a deleted one's not until a restart, as deCONZ v2's */
static void testHeldIds(void)
{
    static const char body[] = "{\"command\": {\"address\": \"/a\", \"method\": \"PUT\", \"body\": {}}, "
                               "\"time\": \"PT00:01:00\"}";
    static const char row[] = "{\"autodelete\":false,\"command\":{\"address\":\"/a\",\"body\":{},\"method\":\"PUT\"},"
                              "\"name\":\"Kept\",\"time\":\"PT00:00:30\"}";
    static char text[SCHEDULE_TEXT_MAX];
    static DcIdSet held;
    ScheduleFault fault;

    testInit();
    Dc_memset(&held, 0, sizeof(held));
    DcIdSet_Add(&held, 1);
    Schedules_HoldIds(&s_schedules, &held);
    CHECK(!Schedules_Restore(&s_schedules, 1, testPadded(text, row, sizeof(text)), TEST_NOW) &&
              Schedules_Restore(&s_schedules, 2, DC_STR(row), TEST_NOW),
          "row 1 too long, not taken back; row 2 taken back");
    CHECK(testMake(body, &fault) == 3, "a new schedule: neither 1, held, nor 2, taken back");
    CHECK(Schedules_Delete(&s_schedules, 3), "the new schedule deleted");
    Schedules_Saved(&s_schedules, &s_schedules.entries[1]);
    CHECK(testMake(body, &fault) == 4, "its id not given again in the run");
}

int main(void)
{
    testRefused();
    testTimer();
    testRepeated();
    testWeekly();
    testOnce();
    testSet();
    testRestore();
    testRestoreLong();
    testHeldIds();
    return Harness_Finish("unit.schedule");
}
