/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_item: every case of test/fixtures/items/setvalue.txt set on an item of
   its kind and compared with what p4's rules make of it (setvalue-expected.txt, written
   by test/tools/item_rules.py, the rules' own statement apart from the C; the fixtures'
   README says so); then what no case covers: a datatype's bounds, a kept row's text,
   changed against set, and a text too long. The suite's arguments are the two files. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "model_item.h"
#include "harness_atoms.h"

#define TEST_LINE_MAX 1024

static DcAtom testAtom(const char *text)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(text, 64), &atom);
    return atom;
}

static void testDef(ModelItemDef *def, const char *datatype)
{
    ModelItem_Define(def, testAtom("state/x"), datatype);
}

static ModelValue testNumber(double number)
{
    ModelValue v;

    memset(&v, 0, sizeof(v));
    v.kind = MODEL_VALUE_NUMBER;
    v.number = number;
    return v;
}

static ModelValue testBool(int isTrue)
{
    ModelValue v = testNumber(isTrue != 0);

    v.kind = MODEL_VALUE_BOOL;
    return v;
}

static ModelValue testString(const char *text, uint32_t length)
{
    ModelValue v;

    memset(&v, 0, sizeof(v));
    v.kind = MODEL_VALUE_STRING;
    v.text = DcStr_Make(text, length);
    return v;
}

/* A case's value: the octets between quotes as they are. */
static ModelValue testValue(char *text, char *storage)
{
    size_t length = strlen(text);

    if (strcmp(text, "true") == 0)
        return testBool(1);

    if (strcmp(text, "false") == 0)
        return testBool(0);

    if (text[0] == '"')
    {
        memcpy(storage, text + 1, length - 2);
        storage[length - 2] = '\0';
        return testString(storage, (uint32_t)(length - 2));
    }

    if (strcmp(text, "NaN") == 0)
        return testNumber(strtod("nan", 0));

    if (strcmp(text, "Infinity") == 0)
        return testNumber(strtod("inf", 0));

    if (strcmp(text, "-Infinity") == 0)
        return testNumber(strtod("-inf", 0));

    return testNumber(strtod(text, 0));
}

static int testCase(char *line, const char *expected, uint32_t number)
{
    char storage[TEST_LINE_MAX];
    char got[TEST_LINE_MAX + 8];      /* "ok\t" and storage whole */
    char *value = strchr(line, '\t');
    ModelItemDef def;
    ModelItem item;
    ModelValue v;
    ModelItemResult result;

    if (!value)
        return 0;

    *value = '\0';
    value++;

    if (strcmp(line, "String") == 0)
        testDef(&def, "String");
    else if (strcmp(line, "Bool") == 0)
        testDef(&def, "Bool");
    else if (strcmp(line, "Real") == 0)
        testDef(&def, "Double");
    else if (strncmp(line, "Time", 4) == 0)
        testDef(&def, "ISO 8601 timestamp");
    else
        testDef(&def, "UInt16");

    /* state/lastupdated's format, attr/lastseen's, and state/localtime's, not served */
    if (strcmp(line, "TimeMs") == 0)
        (void)ModelItem_DefineTime(&def, "YYYY-MM-DDThh:mm:ss.sss", "UTC");
    else if (strcmp(line, "TimeMinZ") == 0)
        (void)ModelItem_DefineTime(&def, "YYYY-MM-DDThh:mmZ", 0);
    else if (strcmp(line, "TimeLocal") == 0)
        (void)ModelItem_DefineTime(&def, "YYYY-MM-DDThh:mm:ss", 0);

    /* state/battery's item file gives it 0 to 100, as legacy's descriptor table does */
    if (strcmp(line, "Int0to100") == 0)
    {
        def.hasRange = 1;
        def.rangeMin = 0;
        def.rangeMax = 100;
    }

    ModelItem_Init(&item, &def);
    v = testValue(value, storage);
    result = ModelItem_Set(&item, &v);

    if (result == MODEL_ITEM_REFUSED)
        snprintf(got, sizeof(got), "refused");
    else if (item.type == MODEL_ITEM_STRING)
        snprintf(got, sizeof(got), "ok\t\"%s\"", DC_TEXT_GET(item.text).text);
    else if (item.type == MODEL_ITEM_BOOL && item.number != 0)
        snprintf(got, sizeof(got), "ok\ttrue");
    else if (item.type == MODEL_ITEM_BOOL)
        snprintf(got, sizeof(got), "ok\tfalse");
    else if (item.type == MODEL_ITEM_REAL)
        snprintf(got, sizeof(got), "ok\t%.17g", item.real);
    else if (item.type == MODEL_ITEM_TIME && ModelItem_Text(&item, storage, sizeof(storage)) > 0)
        snprintf(got, sizeof(got), "ok\t%s", storage);
    else
        snprintf(got, sizeof(got), "ok\t%lld", (long long)item.number);

    if (strcmp(got, expected) == 0)
        return 1;

    printf("case %u: %s %s\n  rules: %s\n  p4: %s\n", (unsigned)number, line, value, expected, got);
    return 0;
}

static void testItems(void)
{
    ModelItemDef def;
    ModelItem item;
    ModelValue v;
    char text[64];
    char longText[MODEL_ITEM_TEXT_MAX];

    testDef(&def, "UInt8");
    CHECK(def.type == MODEL_ITEM_INTEGER && def.valueMin == 0 && def.valueMax == 255, "a UInt8's bounds are its own");
    ModelItem_Init(&item, &def);
    v = testNumber(255);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && item.number == 255, "its largest is taken");
    v = testNumber(256);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED && item.number == 255,
          "one past it refused, where Qt kept its low bits, and the item keeps its value");
    v = testNumber(-0.4);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && item.number == 0, "a fraction rounds to the nearest");

    testDef(&def, "Int16");
    ModelItem_Init(&item, &def);
    v = testNumber(-25.5);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && item.number == -26, "a half away from zero");
    v = testNumber(-32769);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED, "an Int16 below its bounds refused");

    testDef(&def, "UInt64");
    ModelItem_Init(&item, &def);
    v = testNumber(3000000000.0);
    CHECK(def.type == MODEL_ITEM_INTEGER64 && ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED &&
          item.number == 3000000000LL, "a UInt64 takes a number past 32 bits as it is");
    CHECK(ModelItem_SetText(&item, DC_STR("9007199254740993")) == MODEL_ITEM_CHANGED && item.number == 9007199254740993LL,
          "and its kept text past a double's exact integers too");

    testDef(&def, "Double");
    ModelItem_Init(&item, &def);
    v = testNumber(23.5);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && ModelItem_Text(&item, text, sizeof(text)) == 4 &&
          strcmp(text, "23.5") == 0, "a Double is set, and written as p4's JSON writes it");
    v = testNumber(1e8);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && ModelItem_Text(&item, text, sizeof(text)) == 9 &&
          strcmp(text, "100000000") == 0, "in fixed notation, as a kept row holds it");

    testDef(&def, "Array");
    ModelItem_Init(&item, &def);
    CHECK(def.type == MODEL_ITEM_OTHER && ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED, "an Array takes nothing yet");

    testDef(&def, "ISO 8601 timestamp");
    ModelItem_Init(&item, &def);
    v = testString("2026-11-16T10:00:00Z", 20);
    CHECK(item.type == MODEL_ITEM_TIME && ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED,
          "a time whose file gives no format is not served");
    CHECK(ModelItem_DefineTime(&def, "YYYY-MM-DDThh:mm:ss", 0) == DC_ERR_UNSUPPORTED &&
          ModelItem_DefineTime(&def, "YYYY-MM-DDThh:mm:ss", "Europe/Berlin") == DC_ERR_INVALID &&
          ModelItem_DefineTime(&def, "yyyy-MM-ddTHH:mm:ssZ", 0) == DC_ERR_INVALID && def.timeFormat == MODEL_TIME_NONE,
          "nor one of local time, and no pattern or zone but p4's is a format");
    CHECK(ModelItem_DefineTime(&def, "YYYY-MM-DDThh:mm:ssZ", 0) == DC_OK && def.timeHasZ, "a Z says UTC");
    ModelItem_Init(&item, &def);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && item.number == 1794823200000LL &&
          ModelItem_Text(&item, text, sizeof(text)) == 20 && strcmp(text, "2026-11-16T10:00:00Z") == 0 &&
          ModelItem_Set(&item, &v) == MODEL_ITEM_SET, "a time is held in milliseconds, written in its format");
    CHECK(ModelItem_SetText(&item, DC_STR("2026-11-16T10:00:00")) == MODEL_ITEM_SET &&
          ModelItem_SetText(&item, DC_STR("2026-11-16T11:00:00Z")) == MODEL_ITEM_CHANGED,
          "a kept row's text read back, UTC when it gives no zone, as legacy added the Z on load");

    testDef(&def, "Bool");
    ModelItem_Init(&item, &def);
    v = testBool(1);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && item.isSet, "a Bool is set");
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_SET, "the same value again is set, not changed");
    v = testNumber(0);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && ModelItem_Text(&item, text, sizeof(text)) == 5 &&
          strcmp(text, "false") == 0, "a number is taken, 0 false, and the log shows it");
    CHECK(ModelItem_SetText(&item, DC_STR("true")) == MODEL_ITEM_CHANGED && item.number == 1 &&
          ModelItem_SetText(&item, DC_STR("0")) == MODEL_ITEM_CHANGED && item.number == 0 &&
          ModelItem_SetText(&item, DC_STR("on")) == MODEL_ITEM_REFUSED, "a kept row's true, false, 1 or 0, and no other");

    testDef(&def, "String");
    ModelItem_Init(&item, &def);
    v = testString("  0.1.2  ", 9);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && DC_TEXT_GET(item.text).length == 5 &&
          strcmp(DC_TEXT_GET(item.text).text, "0.1.2") == 0, "a String's text is trimmed of ASCII spaces");
    v = testString("\xa0x\xa0", 3);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && DC_TEXT_GET(item.text).length == 3,
          "and of no Latin-1 space, which Qt took off");

    memset(longText, 'x', sizeof(longText));
    v = testString(longText, MODEL_ITEM_TEXT_MAX);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED && DC_TEXT_GET(item.text).length == 3,
          "a text too long is refused, and the item keeps its value");
    v = testString(longText, MODEL_ITEM_TEXT_MAX - 1);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && DC_TEXT_GET(item.text).length == MODEL_ITEM_TEXT_MAX - 1,
          "the longest that fits is taken");

    testDef(&def, "UInt8");
    def.name = testAtom("config/tholdoffset");
    ModelItem_Init(&item, &def);
    v = testNumber(200);
    CHECK(!item.hasRange && ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED,
          "an item whose file has no range takes any value of its datatype, whatever its name");
    def.hasRange = 1;
    def.rangeMin = 1;
    def.rangeMax = 10;
    ModelItem_Init(&item, &def);
    v = testNumber(0);
    CHECK(item.hasRange && item.rangeMin == 1 && ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED &&
          ModelItem_SetText(&item, DC_STR("0")) == MODEL_ITEM_REFUSED, "one whose file has one checks it, a kept row too");

    CHECK(ModelItem_TypeOf("UInt8") == MODEL_ITEM_INTEGER && ModelItem_TypeOf("Int32") == MODEL_ITEM_INTEGER &&
          ModelItem_TypeOf("Int64") == MODEL_ITEM_INTEGER64 && ModelItem_TypeOf(0) == MODEL_ITEM_OTHER &&
          ModelItem_TypeOf("Bogus") == MODEL_ITEM_OTHER, "every datatype the generic items name has its type");
}

int main(int argc, char **argv)
{
    char line[TEST_LINE_MAX];
    char expected[TEST_LINE_MAX];
    FILE *cases;
    FILE *answers;
    uint32_t count = 0;
    uint32_t passed = 0;
    size_t length;

    CHECK(argc == 3, "the suite is given the cases and the rules' answers");

    if (argc != 3)
        return Harness_Finish("unit.model_item");

    cases = fopen(argv[1], "r");
    answers = fopen(argv[2], "r");
    CHECK(cases && answers, "both are read");

    if (!cases || !answers)
        return Harness_Finish("unit.model_item");

    testItems();

    while (fgets(line, sizeof(line), cases))
    {
        length = strlen(line);

        if (length > 0 && line[length - 1] == '\n')
            line[length - 1] = '\0';

        if (line[0] == '#' || line[0] == '\0')
            continue;

        if (!fgets(expected, sizeof(expected), answers))
            break;

        length = strlen(expected);

        if (length > 0 && expected[length - 1] == '\n')
            expected[length - 1] = '\0';

        count++;
        passed += (uint32_t)testCase(line, expected, count);
    }

    printf("unit.model_item: %u of %u cases as the rules answer them\n", (unsigned)passed, (unsigned)count);
    CHECK(count > 400, "the cases are all there");
    CHECK(passed == count, "every case sets what the rules say");
    fclose(cases);
    fclose(answers);
    return Harness_Finish("unit.model_item");
}
