/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/js: every case of test/fixtures/js/cases.txt run, its result and Item.val
   afterwards compared with what legacy deCONZ's Duktape gave for it (expected.txt; the
   fixtures' README says how it was made). The host is the one the oracle had: Item.val
   takes a bool, a number or a string and refuses anything else; Attr.val has a getter
   only; R.item() of any name is Item, the resource having no other. The suite's
   arguments are the two files. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "js_run.h"
#include "u_threads.h"

#define TEST_LINE_MAX 4096
#define TEST_ARENA_BYTES (256 * 1024)

typedef struct TestHost
{
    JsValue attr;
    JsValue item;
    char itemText[TEST_LINE_MAX];
} TestHost;

static TestHost s_host;
static Arena s_arena;
ARENA_STORAGE(s_storage, TEST_ARENA_BYTES);

/* The resource has no items but Item, so an R.item() of any name is Item, as legacy's falls back. */
static DcStatus testItemGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    (void)context;
    (void)arena;
    (void)name;

    *out = s_host.item;
    return DC_OK;
}

static DcStatus testItemSet(void *context, const char *name, const JsValue *value)
{
    (void)context;
    (void)name;

    s_host.item = *value;

    if (value->type == JS_STRING)
    {
        memcpy(s_host.itemText, value->text, value->length);
        s_host.itemText[value->length] = '\0';
        s_host.item.text = s_host.itemText;
    }

    return DC_OK;
}

static DcStatus testAttrGet(void *context, Arena *arena, const char *member, JsValue *out)
{
    (void)context;
    (void)arena;

    if (strcmp(member, "val") != 0)
        return DC_ERR_NOT_FOUND;

    *out = s_host.attr;
    return DC_OK;
}

/* The case's JSON for Attr.val or Item.val: a number, a string or a bool. */
static JsValue testJson(char *text, char *storage)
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

    return Js_Number(strtod(text, 0));
}

static void testUnescape(char *s)
{
    char *out = s;

    for (; *s; s++)
    {
        if (s[0] == '\\' && s[1] == 'n')
        {
            *out = '\n';
            s++;
        }
        else if (s[0] == '\\' && s[1] == 't')
        {
            *out = '\t';
            s++;
        }
        else
        {
            *out = *s;
        }

        out++;
    }

    *out = '\0';
}

/* The oracle's __show(v). */
static void testShow(const JsValue *value, char *out, size_t cap)
{
    char number[32];
    JsValue json;

    if (value->type == JS_UNDEFINED)
    {
        snprintf(out, cap, "undefined");
    }
    else if (value->type == JS_NULL)
    {
        snprintf(out, cap, "null");
    }
    else if (value->type == JS_BOOL && value->number != 0)
    {
        snprintf(out, cap, "boolean:true");
    }
    else if (value->type == JS_BOOL)
    {
        snprintf(out, cap, "boolean:false");
    }
    else if (value->type == JS_NUMBER)
    {
        Js_NumberText(value->number, number, sizeof(number));
        snprintf(out, cap, "number:%s", number);
    }
    else if (Js_Stringify(&s_arena, value, &json) == DC_OK && json.type == JS_STRING)
    {
        if (value->type == JS_STRING)
            snprintf(out, cap, "string:%.*s", (int)json.length, json.text);
        else
            snprintf(out, cap, "object:%.*s", (int)json.length, json.text);
    }
    else
    {
        snprintf(out, cap, "?");
    }
}

static int testCase(char *line, const char *expected, uint32_t number)
{
    static char attrText[TEST_LINE_MAX];
    static char itemText[TEST_LINE_MAX];
    char got[TEST_LINE_MAX];
    char shown[TEST_LINE_MAX];
    char item[TEST_LINE_MAX];
    const JsProgram *program = 0;
    char *attr = line;
    char *start = strchr(attr, '\t');
    char *source;
    JsHost host;
    JsValue result;
    JsError error;
    DcStatus status;

    if (!start || !strchr(start + 1, '\t'))
        return 0;

    *start = '\0';
    source = strchr(start + 1, '\t');
    *source = '\0';
    source++;
    testUnescape(source);

    Arena_Reset(&s_arena);
    memset(&host, 0, sizeof(host));
    host.hasItem = 1;
    host.hasAttr = 1;
    host.srcEp = 255;
    host.clusterId = 0xffff;
    host.itemGet = testItemGet;
    host.itemSet = testItemSet;
    host.attrGet = testAttrGet;
    s_host.attr = testJson(attr, attrText);
    s_host.item = testJson(start + 1, itemText);

    status = Js_Compile(source, (uint32_t)strlen(source), &s_arena, &program, &error);

    if (status == DC_OK)
        status = Js_Run(program, &host, &s_arena, &result, &error);

    if (status == DC_OK)
        testShow(&result, shown, sizeof(shown));
    else
        snprintf(shown, sizeof(shown), "error:%s", Js_ErrorName(error.kind));

    testShow(&s_host.item, item, sizeof(item));
    snprintf(got, sizeof(got), "%s\t%s", shown, item);

    if (strcmp(got, expected) == 0)
        return 1;

    printf("case %u: %s\n  duktape: %s\n  p4:      %s", (unsigned)number, source, expected, got);

    if (status != DC_OK && error.message)
        printf(" (%s)", error.message);

    printf("\n");
    return 0;
}

/* What no case of Duktape's covers: the limits a run keeps, and what is refused outright. */
static DcStatus testRun(const char *source, JsValue *result, JsError *error)
{
    const JsProgram *program = 0;
    JsHost host;
    DcStatus status;

    memset(&host, 0, sizeof(host));
    Arena_Reset(&s_arena);
    status = Js_Compile(source, (uint32_t)strlen(source), &s_arena, &program, error);

    if (status == DC_OK)
        status = Js_Run(program, &host, &s_arena, result, error);

    return status;
}

static DcStatus testParamGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    (void)context;
    (void)arena;

    if (strcmp(name, "bri") != 0)
        return DC_ERR_NOT_FOUND;

    *out = Js_Number(120);
    return DC_OK;
}

static DcStatus testTargetGet(void *context, Arena *arena, const char *item, JsValue *out)
{
    (void)context;
    (void)arena;

    if (strcmp(item, "state/on") != 0)
        return DC_ERR_NOT_FOUND;

    *out = Js_Bool(1);
    return DC_OK;
}

/* A command's run (docs/internals/ddf-commands.md §4): Param and Target, which only it has. */
static DcStatus testCommandRun(const char *source, int hasCommand, JsValue *result, JsError *error)
{
    const JsProgram *program = 0;
    JsHost host;
    DcStatus status;

    memset(&host, 0, sizeof(host));
    host.hasParam = hasCommand;
    host.hasTarget = hasCommand;
    host.paramGet = testParamGet;
    host.targetGet = testTargetGet;
    Arena_Reset(&s_arena);
    status = Js_Compile(source, (uint32_t)strlen(source), &s_arena, &program, error);

    if (status == DC_OK)
        status = Js_Run(program, &host, &s_arena, result, error);

    return status;
}

static void testCommandHost(void)
{
    JsValue result;
    JsError error;

    CHECK(testCommandRun("Param.bri + 1", 1, &result, &error) == DC_OK && result.type == JS_NUMBER &&
          result.number == 121, "Param.bri is the parameter's value");
    CHECK(testCommandRun("Target['state/on']", 1, &result, &error) == DC_OK && result.type == JS_BOOL &&
          result.number == 1, "Target['state/on'] the target's");
    CHECK(testCommandRun("Param.none", 1, &result, &error) == DC_OK && result.type == JS_UNDEFINED &&
          testCommandRun("Target['state/bri']", 1, &result, &error) == DC_OK && result.type == JS_UNDEFINED,
          "a parameter or target it has not: undefined");
    CHECK(testCommandRun("Param.bri = 5; Param.bri", 1, &result, &error) == DC_OK && result.number == 120,
          "an assignment to a parameter is ignored");
    CHECK(testCommandRun("Param.bri", 0, &result, &error) == DC_ERR_INVALID && error.kind == JS_ERROR_REFERENCE &&
          testCommandRun("Target", 0, &result, &error) == DC_ERR_INVALID && error.kind == JS_ERROR_REFERENCE,
          "a run that is no command's has neither");
}

static void testLimits(void)
{
    static const char *const refused[] = {
        "function f() { return 1; }", "var f = function () {};", "(a) => a", "x = /re/", "typeof x",
        "do { } while (false)", "try { } catch (e) { }", "this.x", "a, b", "throw\n1", "'unterminated",
        "1 = 2", "x++ = 3", "0x", "3in x", "/* open"
    };
    char nested[2 * JS_DEPTH_MAX + 8];
    JsValue result;
    JsError error;
    uint32_t i;
    int isEach = 1;

    CHECK(testRun("while (true) {}", &result, &error) == DC_ERR_INVALID && error.kind == JS_ERROR_LIMIT,
          "an endless loop ends at the step limit");
    CHECK(testRun("var s = ''; for (;;) { s += 'xxxxxxxxxxxxxxxx'; }", &result, &error) != DC_OK &&
          error.kind == JS_ERROR_LIMIT, "and so does one that grows a string past the arena");

    for (i = 0; i < sizeof(nested) - 1; i++)
        nested[i] = '(';

    nested[sizeof(nested) - 1] = '\0';
    CHECK(testRun(nested, &result, &error) == DC_ERR_INVALID && error.kind == JS_ERROR_LIMIT,
          "nesting deeper than the limit is refused, not followed down the stack");
    CHECK(testRun("Item.val = 1", &result, &error) == DC_ERR_INVALID && error.kind == JS_ERROR_REFERENCE,
          "a host object the run has not is no name at all (a matchexpr has no Item)");
    CHECK(testRun("JSON.stringify('a\\u0001\\u001fb')", &result, &error) == DC_OK && result.type == JS_STRING &&
              result.length == 16 && memcmp(result.text, "\"a\\u0001\\u001fb\"", 16) == 0,
          "JSON.stringify escapes a control character as \\u and four lower case hex digits (15.12.3)");
    CHECK(testRun("R.endpoints.length", &result, &error) == DC_OK && result.type == JS_NUMBER && result.number == 0,
          "R is always there");
    CHECK(testRun("R.item('attr/zonetype').val", &result, &error) == DC_ERR_INVALID &&
          error.kind == JS_ERROR_REFERENCE, "with no item at all, as in a matchexpr, an item's val is a ReferenceError");
    CHECK(testRun("R.item('state/on').val = 1", &result, &error) == DC_ERR_INVALID &&
          error.kind == JS_ERROR_REFERENCE, "and so is setting one");

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
    {
        if (testRun(refused[i], &result, &error) != DC_ERR_INVALID || error.kind != JS_ERROR_SYNTAX)
        {
            isEach = 0;
            printf("  not refused as syntax: %s\n", refused[i]);
        }
    }

    CHECK(isEach, "what no DDF uses, and what is no JavaScript, is a syntax error");
}

/* The deepest program of each shape that compiles and runs within the limits, run again
   on a thread made as the runtime makes the core queue's (default attributes: 512 KiB of
   stack on macOS), where the model runs DDF scripts: the limits bound the C stack. */
#define TEST_OPEN10 "{{{{{{{{{{"
#define TEST_OPEN60 TEST_OPEN10 TEST_OPEN10 TEST_OPEN10 TEST_OPEN10 TEST_OPEN10 TEST_OPEN10
#define TEST_CLOSE10 "}}}}}}}}}}"
#define TEST_CLOSE60 TEST_CLOSE10 TEST_CLOSE10 TEST_CLOSE10 TEST_CLOSE10 TEST_CLOSE10 TEST_CLOSE10

typedef struct TestShape
{
    const char *name;
    const char *head;
    const char *repeat;
    const char *tail;
    uint32_t deepest;
    DcStatus status;
    DcStatus onThread;
} TestShape;

static TestShape s_shapes[] = {
    { "a + a + ...", "var a = 1; a", " + a", "", 0, DC_OK, DC_OK },
    { "a && a && ...", "var a = 1; a", " && a", "", 0, DC_OK, DC_OK },
    { "a.b.b...", "var a = {}; a", ".b", "", 0, DC_OK, DC_OK },
    { "a[0][0]...", "var a = [0]; a", "[0]", "", 0, DC_OK, DC_OK },
    { "f()()...", "Math.max", "()", "", 0, DC_OK, DC_OK },
    { "else if ...", "var a = 1; if (a == 0) {}", " else if (a == 0) {}", "", 0, DC_OK, DC_OK },
    { "a ? 1 : a ? ...", "var a = 1; a", " ? 1 : a", "", 0, DC_OK, DC_OK },
    { "a = a = ...", "var a; a", " = a", " = 1", 0, DC_OK, DC_OK },
    { "!!!...", "", "!", "1", 0, DC_OK, DC_OK },
    { "-(-(...", "", "-(", "1", 0, DC_OK, DC_OK },
    { "{{{...", "", "{", "", 0, DC_OK, DC_OK },
    { "{ x60 a + a ...", TEST_OPEN60 "var a = 1; a", " + a", TEST_CLOSE60, 0, DC_OK, DC_OK }
};

static char s_deep[64 * 1024];

static DcStatus testDeep(const TestShape *shape, uint32_t n, JsErrorKind *kind)
{
    JsValue result;
    JsError error;
    size_t used = strlen(shape->head);
    size_t step = strlen(shape->repeat);
    uint32_t i;
    DcStatus status;

    memcpy(s_deep, shape->head, used);

    for (i = 0; i < n; i++, used += step)
        memcpy(s_deep + used, shape->repeat, step);

    for (i = 0; shape->repeat[0] == '-' && i < n; i++)
        s_deep[used++] = ')';

    for (i = 0; shape->repeat[0] == '{' && i < n; i++)
        s_deep[used++] = '}';

    memcpy(s_deep + used, shape->tail, strlen(shape->tail) + 1);
    memset(&error, 0, sizeof(error));
    status = testRun(s_deep, &result, &error);
    *kind = error.kind;
    return status;
}

static void testDeepThread(void *arg)
{
    JsErrorKind kind;
    uint32_t i;

    (void)arg;

    for (i = 0; i < sizeof(s_shapes) / sizeof(s_shapes[0]); i++)
        s_shapes[i].onThread = testDeep(&s_shapes[i], s_shapes[i].deepest, &kind);
}

static void testStack(void)
{
    TestShape *shape;
    JsErrorKind kind;
    U_Thread thread;
    DcStatus status;
    uint32_t low;
    uint32_t high;
    uint32_t middle;
    uint32_t i;
    int isEach = 1;
    int isBounded = 1;

    for (i = 0; i < sizeof(s_shapes) / sizeof(s_shapes[0]); i++)
    {
        shape = &s_shapes[i];
        low = 0;
        high = 4000;

        /* the deepest n whose program is not refused at a limit, the arena's included */
        while (low < high)
        {
            middle = (low + high + 1) / 2;

            status = testDeep(shape, middle, &kind);

            if (status == DC_ERR_NO_SPACE || (status == DC_ERR_INVALID && kind == JS_ERROR_LIMIT))
                high = middle - 1;
            else
                low = middle;
        }

        shape->deepest = low;
        shape->status = testDeep(shape, low, &kind);
        isBounded = isBounded && low < 4000;
        printf("  %-16s deepest %4u\n", shape->name, (unsigned)low);
    }

    CHECK(isBounded, "every shape meets a limit before 4000");
    CHECK(U_thread_create(&thread, testDeepThread, 0) == 1, "a thread as the runtime makes one");
    U_thread_join(&thread);

    for (i = 0; i < sizeof(s_shapes) / sizeof(s_shapes[0]); i++)
        isEach = isEach && s_shapes[i].onThread == s_shapes[i].status;

    CHECK(isEach, "and on it the deepest of each shape ends as on the main thread");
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

    CHECK(argc == 3, "the suite is given the cases and Duktape's answers");

    if (argc != 3)
        return Harness_Finish("unit.js");

    cases = fopen(argv[1], "r");
    answers = fopen(argv[2], "r");
    CHECK(cases && answers, "both are read");

    if (!cases || !answers)
        return Harness_Finish("unit.js");

    Arena_Init(&s_arena, s_storage, TEST_ARENA_BYTES);
    testLimits();
    testCommandHost();
    testStack();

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

    printf("unit.js: %u of %u cases as Duktape answers them\n", (unsigned)passed, (unsigned)count);
    CHECK(count > 100, "the cases are all there");
    CHECK(passed == count, "every case gives what legacy's Duktape gives");
    fclose(cases);
    fclose(answers);
    return Harness_Finish("unit.js");
}
