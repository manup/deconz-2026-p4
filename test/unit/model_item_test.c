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
   its kind and compared with what legacy's ResourceItem::setValue makes of it under Qt
   (setvalue-expected.txt; the fixtures' README says how it was made); then what no case
   covers: the read by type, the default and the static value, changed against set, and
   a text too long. The suite's arguments are the two files. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "model_item.h"
#include "harness_atoms.h"

#define TEST_LINE_MAX 1024

static Arena s_arena;
ARENA_STORAGE(s_storage, 64 * 1024);

static DcAtom testAtom(const char *text)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(text, 64), &atom);
    return atom;
}

static void testDdf(DdfItem *ddf, const char *datatype)
{
    memset(ddf, 0, sizeof(*ddf));
    ddf->name = testAtom("state/x");
    ddf->datatype = testAtom(datatype);
    ddf->refreshInterval = -1;
}

/* The oracle's parse of a case's value: the octets between quotes as they are. */
static JsValue testValue(char *text, char *storage)
{
    size_t length = strlen(text);

    if (strcmp(text, "true") == 0)
        return Js_Bool(1);

    if (strcmp(text, "false") == 0)
        return Js_Bool(0);

    if (text[0] == '"')
    {
        memcpy(storage, text + 1, length - 2);
        storage[length - 2] = '\0';
        return Js_StaticString(storage, (uint32_t)(length - 2));
    }

    if (strcmp(text, "NaN") == 0)
        return Js_Number(strtod("nan", 0));

    if (strcmp(text, "Infinity") == 0)
        return Js_Number(strtod("inf", 0));

    if (strcmp(text, "-Infinity") == 0)
        return Js_Number(strtod("-inf", 0));

    return Js_Number(strtod(text, 0));
}

static int testCase(char *line, const char *expected, uint32_t number)
{
    char storage[TEST_LINE_MAX];
    char got[TEST_LINE_MAX];
    char *value = strchr(line, '\t');
    DdfItem ddf;
    ModelItem item;
    JsValue v;
    ModelItemResult result;

    if (!value)
        return 0;

    *value++ = '\0';

    if (strcmp(line, "String") == 0)
        testDdf(&ddf, "String");
    else if (strcmp(line, "Bool") == 0)
        testDdf(&ddf, "Bool");
    else if (strcmp(line, "Real") == 0)
        testDdf(&ddf, "Double");
    else
        testDdf(&ddf, "UInt16");

    /* state/battery's item file gives it 0 to 100, as legacy's descriptor table does */
    if (strcmp(line, "Int0to100") == 0)
    {
        ddf.hasRange = 1;
        ddf.rangeMin = 0;
        ddf.rangeMax = 100;
    }

    ModelItem_Init(&item, &ddf, Harness_Atoms());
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
    else
        snprintf(got, sizeof(got), "ok\t%lld", (long long)item.number);

    if (strcmp(got, expected) == 0)
        return 1;

    printf("case %u: %s %s\n  qt: %s\n  p4: %s\n", (unsigned)number, line, value, expected, got);
    return 0;
}

static void testRead(void)
{
    DdfItem ddf;
    ModelItem item;
    JsValue v;
    JsValue out;
    char text[64];
    char longText[MODEL_ITEM_TEXT_MAX];

    Arena_Init(&s_arena, s_storage, sizeof(s_storage));

    testDdf(&ddf, "UInt64");
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    v = Js_Number(3000000000.0);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && ModelItem_Get(&item, &s_arena, &out) == DC_OK &&
          out.type == JS_STRING && strcmp(out.text, "-1294967296") == 0,
          "a UInt64 is set through a 32-bit toInt, as legacy sets it, and read as a decimal string");

    testDdf(&ddf, "Int16");
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    v = Js_Number(-25.5);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && ModelItem_Get(&item, &s_arena, &out) == DC_OK &&
          out.type == JS_NUMBER && out.number == -26, "an Int16 reads as a number");

    testDdf(&ddf, "Double");
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && ModelItem_Get(&item, &s_arena, &out) == DC_ERR_INVALID,
          "a Double is set but not read: legacy's unsupported ApiDataType");

    testDdf(&ddf, "Array");
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED && ModelItem_Get(&item, &s_arena, &out) == DC_ERR_INVALID,
          "an Array is neither");

    testDdf(&ddf, "ISO 8601 timestamp");
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    v = Js_StaticString("2026-11-16T10:00:00Z", 20);
    CHECK(item.type == MODEL_ITEM_TIME && ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED &&
          ModelItem_Get(&item, &s_arena, &out) == DC_ERR_INVALID, "a Time item is not served yet");

    testDdf(&ddf, "Bool");
    ddf.defaultValue.kind = DDF_VALUE_BOOL;
    ddf.defaultValue.number = 1;
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    CHECK(item.isSet && ModelItem_Get(&item, &s_arena, &out) == DC_OK && out.type == JS_BOOL && out.number == 1,
          "an item starts from its default");
    v = Js_Bool(1);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_SET, "the same value again is set, not changed");
    v = Js_Number(0);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && ModelItem_Text(&item, text, sizeof(text)) == 5 &&
          strcmp(text, "false") == 0, "another is changed, and the log shows it");

    testDdf(&ddf, "String");
    ddf.isStatic = 1;
    ddf.defaultValue.kind = DDF_VALUE_STRING;
    ddf.defaultValue.text = "  0.1.2  ";
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    CHECK(DC_TEXT_GET(item.text).length == 5 && strcmp(DC_TEXT_GET(item.text).text, "0.1.2") == 0, "a static value is set as any value, trimmed");

    memset(longText, 'x', sizeof(longText));
    v = Js_StaticString(longText, MODEL_ITEM_TEXT_MAX);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED && strcmp(DC_TEXT_GET(item.text).text, "0.1.2") == 0,
          "a text too long is refused, and the item keeps its value");
    v = Js_StaticString(longText, MODEL_ITEM_TEXT_MAX - 1);
    CHECK(ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED && DC_TEXT_GET(item.text).length == MODEL_ITEM_TEXT_MAX - 1,
          "the longest that fits is taken");

    testDdf(&ddf, "UInt8");
    ddf.name = testAtom("config/tholdoffset");
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    v = Js_Number(200);
    CHECK(!item.hasRange && ModelItem_Set(&item, &v) == MODEL_ITEM_CHANGED,
          "an item whose file has no range takes any value, whatever its name");
    ddf.hasRange = 1;
    ddf.rangeMin = 1;
    ddf.rangeMax = 10;
    ModelItem_Init(&item, &ddf, Harness_Atoms());
    v = Js_Number(0);
    CHECK(item.hasRange && item.rangeMin == 1 && ModelItem_Set(&item, &v) == MODEL_ITEM_REFUSED,
          "one whose file has one checks it");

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

    CHECK(argc == 3, "the suite is given the cases and Qt's answers");

    if (argc != 3)
        return Harness_Finish("unit.model_item");

    cases = fopen(argv[1], "r");
    answers = fopen(argv[2], "r");
    CHECK(cases && answers, "both are read");

    if (!cases || !answers)
        return Harness_Finish("unit.model_item");

    testRead();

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

    printf("unit.model_item: %u of %u cases as Qt answers them\n", (unsigned)passed, (unsigned)count);
    CHECK(count > 400, "the cases are all there");
    CHECK(passed == count, "every case sets what legacy's setValue sets under Qt");
    fclose(cases);
    fclose(answers);
    return Harness_Finish("unit.model_item");
}
