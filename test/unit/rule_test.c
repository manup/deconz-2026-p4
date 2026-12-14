/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rule/rule: rules as deCONZ v2's evaluateRule and triggerRule run them: a switch's
   buttonevent with lastupdated dx, eq and gt as they become so, ddx after a change, a window of
   the day, periodic; actions run after the event, a GET ending them; a kept rule's conditions;
   a kept text of RULE_TEXT_MAX or longer not taken back.
   A call's body is unit.rest_rules'. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "json_parse.h"
#include "rule.h"

#define TEST_NOW 1795764000                 /* 2026-11-27 07:20:00 UTC, a Friday */

typedef struct TestItem
{
    RuleItemRef ref;
    RuleItem item;
} TestItem;

static Rules s_rules;
static TestItem s_items[8];
static uint32_t s_itemCount;
static char s_acted[256];
static uint32_t s_actCount;

static int testRef(const RuleItemRef *a, const RuleItemRef *b)
{
    return a->resource == b->resource && a->id == b->id && strcmp(a->name, b->name) == 0;
}

static int testItemOf(void *context, const RuleItemRef *ref, RuleItem *out)
{
    uint32_t i;

    (void)context;

    for (i = 0; i < s_itemCount; i++)
    {
        if (testRef(&s_items[i].ref, ref))
        {
            *out = s_items[i].item;
            return 1;
        }
    }

    return 0;
}

static uint16_t testIdOf(void *context, uint8_t resource, const char *uniqueId)
{
    (void)context;

    if (resource == RULE_RESOURCE_SENSOR && strcmp(uniqueId, "00:15:8d:00:01:0f:fd:66-01-0402") == 0)
        return 7;

    return 0;
}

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

static TestItem *testItem(uint8_t resource, uint16_t id, const char *name, int64_t number)
{
    TestItem *item = &s_items[s_itemCount];

    s_itemCount++;

    Dc_memset(item, 0, sizeof(*item));
    item->ref.resource = resource;
    item->ref.id = id;
    Dc_memcpy(item->ref.name, name, strlen(name));
    item->item.hasItem = 1;
    item->item.isSet = 1;
    item->item.number = number;
    item->item.setAtS = TEST_NOW - 100;
    item->item.changedAtS = TEST_NOW - 100;
    return item;
}

static void testInit(void)
{
    RuleSink sink;

    sink.item = testItemOf;
    sink.idOf = testIdOf;
    sink.act = testAct;
    sink.offset = testOffset;
    sink.offsetContext = 0;
    sink.context = 0;
    Rules_Init(&s_rules, &sink);
    s_itemCount = 0;
    s_actCount = 0;
    testItem(RULE_RESOURCE_SENSOR, 4, "state/buttonevent", 1002);
    testItem(RULE_RESOURCE_SENSOR, 4, "state/lastupdated", 0);
    testItem(RULE_RESOURCE_SENSOR, 7, "state/temperature", 2400);
    testItem(RULE_RESOURCE_SENSOR, 8, "state/presence", 1);
    testItem(RULE_RESOURCE_SENSOR, 9, "state/flag", 0);
}

/* a rule made of a body's name, periodic and lists, as a call checked gives them */
static uint16_t testMake(const char *body)
{
    static JsonParseToken tokens[256];
    RuleInput input;
    JsonParse json;
    long periodic = 0;

    Dc_memset(&input, 0, sizeof(input));

    if (JsonParse_Document(&json, body, (uint32_t)strlen(body), tokens, 256) != DC_OK)
        return 0;

    input.hasName = JsonParse_String(&json, JsonParse_Member(&json, 0, "name"), input.name, sizeof(input.name));
    input.hasPeriodic = JsonParse_Long(&json, JsonParse_Member(&json, 0, "periodic"), &periodic);
    input.periodicMs = (int32_t)periodic;
    input.conditions = JsonParse_Extent(&json, JsonParse_Member(&json, 0, "conditions"));
    input.actions = JsonParse_Extent(&json, JsonParse_Member(&json, 0, "actions"));
    return Rules_Make(&s_rules, &input, DC_STR("KEY"), TEST_NOW);
}

static void testEvent(uint16_t id, const char *name, int64_t number, int64_t previous, int64_t nowS)
{
    RuleItemRef ref;

    Dc_memset(&ref, 0, sizeof(ref));
    ref.resource = RULE_RESOURCE_SENSOR;
    ref.id = id;
    Dc_memcpy(ref.name, name, strlen(name));
    Rules_OnItem(&s_rules, &ref, number, previous, nowS);
}

static void testSwitch(void)
{
    uint16_t id;

    testInit();
    id = testMake("{\"name\": \"Switch\", \"conditions\": [{\"address\": \"/sensors/4/state/buttonevent\", \"operator\": "
                  "\"eq\", \"value\": \"1002\"}, {\"address\": \"/sensors/4/state/lastupdated\", \"operator\": \"dx\"}], "
                  "\"actions\": [{\"address\": \"/groups/1/action\", \"method\": \"PUT\", \"body\": {\"on\": true}}]}");
    CHECK(id == 1 && Rules_Find(&s_rules, id)->conditionCount == 2 && Rules_Find(&s_rules, id)->isEnabled,
          "Phoscon's switch rule: buttonevent eq 1002, lastupdated dx");
    testEvent(4, "state/buttonevent", 1002, 1002, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 0, "buttonevent's own event no trigger: dx names the one");
    testEvent(4, "state/lastupdated", 5, 4, TEST_NOW);
    CHECK(s_actCount == 0, "lastupdated set: pending, not run within the event");
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 1 && strcmp(s_acted, "PUT /api/KEY/groups/1/action {\"on\":true}") == 0 &&
              Rules_Find(&s_rules, id)->timesTriggered == 1,
          "at the turn its action, the owner's key in its address; counted");
    testEvent(4, "state/lastupdated", 6, 5, TEST_NOW + 1);
    Rules_Turn(&s_rules, TEST_NOW + 1);
    CHECK(s_actCount == 2, "the same button again: again, lastupdated set each press");
}

static void testOperators(void)
{
    testInit();
    (void)testMake("{\"name\": \"Warm\", \"conditions\": [{\"address\": \"/sensors/7/state/temperature\", \"operator\": "
                   "\"gt\", \"value\": \"2500\"}], \"actions\": [{\"address\": \"/lights/1/state\", \"method\": \"PUT\", "
                   "\"body\": {\"on\": true}}]}");
    s_items[2].item.number = 2600;
    testEvent(7, "state/temperature", 2600, 2400, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 1, "gt: fired as it becomes so");
    s_items[2].item.number = 2700;
    testEvent(7, "state/temperature", 2700, 2600, TEST_NOW + 1);
    Rules_Turn(&s_rules, TEST_NOW + 1);
    CHECK(s_actCount == 1, "and not again while it stays so");

    testInit();
    (void)testMake("{\"name\": \"Flag\", \"conditions\": [{\"address\": \"/sensors/9/state/flag\", \"operator\": \"eq\", "
                   "\"value\": \"true\"}], \"actions\": [{\"address\": \"/lights/1/state\", \"method\": \"PUT\", "
                   "\"body\": {\"on\": false}}]}");
    s_items[4].item.number = 1;
    testEvent(9, "state/flag", 1, 0, TEST_NOW);
    testEvent(9, "state/flag", 1, 1, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 1, "eq true: once as it changed, not for the same value set again");
}

static void testTime(void)
{
    int64_t atS = 0;
    uint32_t s;

    testInit();
    (void)testMake("{\"name\": \"Away\", \"conditions\": [{\"address\": \"/sensors/8/state/presence\", \"operator\": "
                   "\"ddx\", \"value\": \"PT00:00:05\"}], \"actions\": [{\"address\": \"/lights/1/state\", \"method\": "
                   "\"PUT\", \"body\": {\"on\": false}}]}");
    s_items[3].item.changedAtS = TEST_NOW;
    CHECK(Rules_NextDeadline(&s_rules, TEST_NOW, &atS) && atS == TEST_NOW + 1, "a ddx rule: a tick each second");

    for (s = 0; s <= 7; s++)
        Rules_Turn(&s_rules, TEST_NOW + s);

    CHECK(s_actCount == 1, "ddx: fired the tick its 5 s after the change pass, once");

    testInit();
    /* 08:20 local; the window from 08:21 local */
    (void)testMake("{\"name\": \"Morning\", \"conditions\": [{\"address\": \"/config/localtime\", \"operator\": \"in\", "
                   "\"value\": \"W127/T08:21:00/T09:00:00\"}], \"actions\": [{\"address\": \"/lights/1/state\", "
                   "\"method\": \"PUT\", \"body\": {\"on\": true}}]}");

    for (s = 0; s <= 120; s += 10)
        Rules_Turn(&s_rules, TEST_NOW + s);

    CHECK(s_actCount == 1, "in: fired at its window's start, once");
}

static void testActionsEnd(void)
{
    RuleInput input;
    uint16_t id;

    testInit();
    id = testMake("{\"name\": \"Get\", \"periodic\": 60000, \"conditions\": [{\"address\": \"/sensors/9/state/flag\", "
                  "\"operator\": \"dx\"}], \"actions\": [{\"address\": \"/lights/1\", \"method\": \"GET\", \"body\": {}}, "
                  "{\"address\": \"/lights/1/state\", \"method\": \"PUT\", \"body\": {}}]}");
    testEvent(9, "state/flag", 1, 0, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(id && s_actCount == 0, "a GET action ends the actions, as deCONZ v2's: none run");

    Dc_memset(&input, 0, sizeof(input));
    input.hasName = 1;
    Dc_memcpy(input.name, "Got", 4);
    input.hasStatus = 1;
    CHECK(Rules_Set(&s_rules, id, &input, TEST_NOW) && Dc_streq(Rules_Find(&s_rules, id)->name, "Got") &&
              !Rules_Find(&s_rules, id)->isEnabled && Rules_Find(&s_rules, id)->periodicMs == 60000 &&
              Rules_Find(&s_rules, id)->isSaveDue,
          "set: the keys given, the others as they were, its row to write");
    CHECK(!Rules_Set(&s_rules, 9, &input, TEST_NOW), "no such rule: none");
    CHECK(Rules_Delete(&s_rules, id) && !Rules_Find(&s_rules, id), "DELETE: gone");
    CHECK(s_rules.entries[0].id == id && s_rules.entries[0].isSaveDue, "its entry held for its row's delete");
    Rules_Saved(&s_rules, &s_rules.entries[0]);
    CHECK(s_rules.entries[0].id == 0 && Rules_Actions(&s_rules, &s_rules.entries[0]).length == 0,
          "its row with the store: the entry free, its texts too");
}

/* a kept rule: a condition by a uniqueid read through the sink; one p4 cannot read never fires
   the rule; an item its resource has not holds no condition and leaves the rule enabled */
static void testKept(void)
{
    static const char actions[] = "[{\"address\":\"/lights/1/state\",\"body\":{\"on\":true},\"method\":\"PUT\"}]";
    static const char byUid[] = "[{\"address\":\"/sensors/00:15:8d:00:01:0f:fd:66-01-0402/state/temperature\","
                                "\"operator\":\"gt\",\"value\":\"2500\"}]";
    static const char unread[] = "[{\"address\":\"/sensors/7/state/temperature\",\"operator\":\"gt\",\"value\":"
                                 "\"2500\"},{\"address\":\"/alarmsystems/1/state/armstate\",\"operator\":\"eq\","
                                 "\"value\":\"armed_away\"}]";
    static const char noItem[] = "[{\"address\":\"/sensors/7/state/temperature\",\"operator\":\"gt\",\"value\":"
                                 "\"2500\"},{\"address\":\"/sensors/7/state/humidity\",\"operator\":\"gt\","
                                 "\"value\":\"10\"}]";

    testInit();
    CHECK(Rules_Restore(&s_rules, 3, DC_STR("Uid"), DC_STR("2026-01-01T00:00:00"), DC_STR("enabled"), 0, 4,
                        DcStr_Bounded(byUid, sizeof(byUid)), DcStr_Bounded(actions, sizeof(actions))) &&
              Rules_Find(&s_rules, 3)->conditions[0].ref.id == 7 && Rules_Find(&s_rules, 3)->timesTriggered == 4,
          "a condition by a uniqueid: its sensor's id");
    s_items[2].item.number = 2600;
    testEvent(7, "state/temperature", 2600, 2400, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 1, "and fired by its sensor");

    testInit();
    CHECK(Rules_Restore(&s_rules, 4, DC_STR("Alarm"), DC_STR(""), DC_STR("enabled"), 0, 0,
                        DcStr_Bounded(unread, sizeof(unread)), DcStr_Bounded(actions, sizeof(actions))) &&
              Rules_Find(&s_rules, 4)->isUnreadable,
          "a kept rule of a condition p4 cannot read: marked");
    s_items[2].item.number = 2600;
    testEvent(7, "state/temperature", 2600, 2400, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 0, "never fired on its other conditions alone");

    testInit();
    (void)Rules_Restore(&s_rules, 5, DC_STR("Humid"), DC_STR(""), DC_STR("enabled"), 0, 0,
                        DcStr_Bounded(noItem, sizeof(noItem)), DcStr_Bounded(actions, sizeof(actions)));
    s_items[2].item.number = 2600;
    s_items[s_itemCount] = s_items[2];
    Dc_memcpy(s_items[s_itemCount].ref.name, "state/humidity", 15);
    s_items[s_itemCount].item.hasItem = 0;
    s_itemCount++;
    testEvent(7, "state/temperature", 2600, 2400, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 0 && Rules_Find(&s_rules, 5)->isEnabled && !Rules_Find(&s_rules, 5)->isSaveDue,
          "an item its sensor has not: no firing, the rule left enabled, its row not written");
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

/* a kept rule's conditions or actions of RULE_TEXT_MAX or longer, as deCONZ v2 may have kept:
   not taken back, counted; one shorter taken back and fired */
static void testKeptLong(void)
{
    static const char actions[] = "[{\"address\":\"/lights/1/state\",\"body\":{\"on\":true},\"method\":\"PUT\"}]";
    static const char conditions[] = "[{\"address\":\"/sensors/7/state/temperature\",\"operator\":\"gt\","
                                     "\"value\":\"2500\"}]";
    static char text[RULE_TEXT_MAX + 64];
    DcStr shortConditions = DcStr_Bounded(conditions, sizeof(conditions));
    DcStr shortActions = DcStr_Bounded(actions, sizeof(actions));

    testInit();
    CHECK(!Rules_Restore(&s_rules, 3, DC_STR("Long"), DC_STR(""), DC_STR("enabled"), 0, 0, shortConditions,
                         testPadded(text, actions, sizeof(text))) &&
              !Rules_Find(&s_rules, 3) && s_rules.stats.tooLong == 1 && s_rules.stats.full == 0,
          "actions longer than RULE_TEXT_MAX: not taken back, counted apart from a full pool");
    CHECK(!Rules_Restore(&s_rules, 4, DC_STR("Long"), DC_STR(""), DC_STR("enabled"), 0, 0,
                         testPadded(text, conditions, RULE_TEXT_MAX), shortActions) &&
              !Rules_Find(&s_rules, 4) && s_rules.stats.tooLong == 2,
          "conditions of RULE_TEXT_MAX: not taken back, counted");
    CHECK(Rules_Restore(&s_rules, 5, DC_STR("Edge"), DC_STR(""), DC_STR("enabled"), 0, 0, shortConditions,
                        testPadded(text, actions, RULE_TEXT_MAX - 1)) &&
              Rules_Actions(&s_rules, Rules_Find(&s_rules, 5)).length == RULE_TEXT_MAX - 1,
          "actions one shorter: taken back whole");
    s_items[2].item.number = 2600;
    testEvent(7, "state/temperature", 2600, 2400, TEST_NOW);
    Rules_Turn(&s_rules, TEST_NOW);
    CHECK(s_actCount == 1 && strcmp(s_acted, "PUT /lights/1/state {\"on\":true}") == 0,
          "and fired, its action as written");
}

/* ids rows hold, a refused row's too, and ids taken back or given in the run: never given to a new
   rule, a deleted one's not until a restart, as deCONZ v2's */
static void testHeldIds(void)
{
    static const char body[] = "{\"name\": \"New\", \"conditions\": [{\"address\": \"/sensors/9/state/flag\", "
                               "\"operator\": \"dx\"}], \"actions\": [{\"address\": \"/lights/1/state\", "
                               "\"method\": \"PUT\", \"body\": {}}]}";
    static const char conditions[] = "[{\"address\":\"/sensors/9/state/flag\",\"operator\":\"dx\"}]";
    static const char actions[] = "[{\"address\":\"/lights/1/state\",\"body\":{},\"method\":\"PUT\"}]";
    static char text[RULE_TEXT_MAX];
    static DcIdSet held;
    DcStr kept = DcStr_Bounded(conditions, sizeof(conditions));

    testInit();
    Dc_memset(&held, 0, sizeof(held));
    DcIdSet_Add(&held, 1);
    Rules_HoldIds(&s_rules, &held);
    CHECK(!Rules_Restore(&s_rules, 1, DC_STR("Long"), DC_STR(""), DC_STR("enabled"), 0, 0, kept,
                         testPadded(text, actions, sizeof(text))) &&
              Rules_Restore(&s_rules, 2, DC_STR("Kept"), DC_STR(""), DC_STR("enabled"), 0, 0, kept,
                            DcStr_Bounded(actions, sizeof(actions))),
          "row 1 too long, not taken back; row 2 taken back");
    CHECK(testMake(body) == 3, "a new rule: neither 1, held, nor 2, taken back");
    CHECK(Rules_Delete(&s_rules, 3), "the new rule deleted");
    Rules_Saved(&s_rules, &s_rules.entries[1]);
    CHECK(testMake(body) == 4, "its id not given again in the run");
}

int main(void)
{
    testSwitch();
    testOperators();
    testTime();
    testActionsEnd();
    testKept();
    testKeptLong();
    testHeldIds();
    return Harness_Finish("unit.rule");
}
