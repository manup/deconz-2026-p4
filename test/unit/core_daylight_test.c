/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_daylight: the sun's times as suncalc's own test gives them (its test.js, the
   day of 2013-03-05 at 50.5 N, 30.5 E), to the second, in time order. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "core_daylight.h"

#define TEST_DAY_MS 1362441600000ll      /* 2013-03-05T00:00:00Z */

typedef struct TestTime
{
    int phase;
    int64_t atMs;                       /* suncalc's, to the second */
} TestTime;

/* suncalc's test.js, its testTimes, as milliseconds since 1970 */
static const TestTime s_expected[] = {
    { CORE_DAYLIGHT_NADIR, 1362435057000ll },          /* 2013-03-04T22:10:57Z */
    { CORE_DAYLIGHT_NIGHT_END, 1362451577000ll },      /* 02:46:17 */
    { CORE_DAYLIGHT_NAUTICAL_DAWN, 1362453871000ll },  /* 03:24:31 */
    { CORE_DAYLIGHT_DAWN, 1362456137000ll },           /* 04:02:17 */
    { CORE_DAYLIGHT_SUNRISE_START, 1362458096000ll },  /* 04:34:56 */
    { CORE_DAYLIGHT_SUNRISE_END, 1362458299000ll },    /* 04:38:19 */
    { CORE_DAYLIGHT_GOLDEN_HOUR1, 1362460741000ll },   /* 05:19:01 */
    { CORE_DAYLIGHT_SOLAR_NOON, 1362478257000ll },     /* 10:10:57 */
    { CORE_DAYLIGHT_GOLDEN_HOUR2, 1362495772000ll },   /* 15:02:52 */
    { CORE_DAYLIGHT_SUNSET_START, 1362498214000ll },   /* 15:43:34 */
    { CORE_DAYLIGHT_SUNSET_END, 1362498417000ll },     /* 15:46:57 */
    { CORE_DAYLIGHT_DUSK, 1362500376000ll },           /* 16:19:36 */
    { CORE_DAYLIGHT_NAUTICAL_DUSK, 1362502642000ll },  /* 16:57:22 */
    { CORE_DAYLIGHT_NIGHT_START, 1362504936000ll },    /* 17:35:36 */
};

static void testTimes(void)
{
    CoreDaylightTime times[CORE_DAYLIGHT_TIMES];
    int isOrdered = 1;
    int isPhase = 1;
    int isNear = 1;
    int64_t delta;
    uint32_t i;

    CoreDaylight_Times(TEST_DAY_MS, 50.5, 30.5, times);

    for (i = 0; i < CORE_DAYLIGHT_TIMES; i++)
    {
        delta = times[i].atMs - s_expected[i].atMs;
        isPhase = isPhase && times[i].phase == s_expected[i].phase;
        isNear = isNear && delta > -1000 && delta < 1000;
        isOrdered = isOrdered && (i == 0 || times[i - 1].atMs <= times[i].atMs);
    }

    CHECK(isPhase && isOrdered, "the phases in time order, nadir first");
    CHECK(isNear, "each within a second of suncalc's own test");
}

static Model s_model;
static ModelItemDef s_defs[10];

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

/* a Daylight type as daylight.json gives it */
static void testModel(void)
{
    static const struct
    {
        const char *name;
        const char *datatype;
        int hasDefault;
        double value;
    } items[] = { { "config/configured", "Bool", 1, 0 },   { "config/sunriseoffset", "Int8", 1, 30 },
                  { "config/sunsetoffset", "Int8", 1, -30 }, { "config/lat", "String", 0, 0 },
                  { "config/long", "String", 0, 0 },        { "state/daylight", "Bool", 0, 0 },
                  { "state/dark", "Bool", 0, 0 },           { "state/status", "Int32", 0, 0 },
                  { "state/sunrise", "ISO 8601 timestamp", 0, 0 }, { "state/sunset", "ISO 8601 timestamp", 0, 0 } };
    ModelVirtualSpec spec;
    ModelSink sink;
    DcAtom name;
    uint32_t i;

    sink.event = testNoEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, Harness_Atoms());
    Dc_memset(&spec, 0, sizeof(spec));
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("Daylight"), &spec.type);
    /* its names as its resource file gives them */
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("PHDL00"), &spec.modelId);
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("Philips"), &spec.manufacturer);
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("1.0"), &spec.swVersion);

    for (i = 0; i < sizeof(items) / sizeof(items[0]); i++)
    {
        name = 0;
        (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(items[i].name, 40), &name);
        ModelItem_Define(&s_defs[i], name, items[i].datatype);

        /* a time's format, as its item file gives it */
        if (s_defs[i].type == MODEL_ITEM_TIME)
            s_defs[i].timeFormat = MODEL_TIME_SECONDS;

        spec.items[i].def = Model_DefineItem(&s_model, &s_defs[i]);
        spec.items[i].isPublic = 1;

        if (items[i].hasDefault)
        {
            spec.items[i].defaultValue.kind = MODEL_VALUE_NUMBER;
            spec.items[i].defaultValue.number = items[i].value;
        }
    }

    spec.items[0].defaultValue.kind = MODEL_VALUE_BOOL;
    spec.itemCount = sizeof(items) / sizeof(items[0]);
    (void)ModelVirtuals_Define(&s_model.virtuals, &spec);
}

static const ModelItem *testItem(const ModelVirtual *daylight, const char *name)
{
    uint32_t i;

    for (i = 0; i < daylight->itemCount; i++)
    {
        if (DcStr_EqualText(DcAtoms_Text(Harness_Atoms(), daylight->items[i].def->name), name))
            return &daylight->items[i];
    }

    return 0;
}

static void testSetText(uint16_t id, const char *name, const char *text)
{
    ModelValue value;
    DcAtom atom = 0;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = DcStr_Bounded(text, 16);
    (void)DcAtoms_Find(Harness_Atoms(), DcStr_Bounded(name, 32), &atom);
    (void)Model_SetVirtualItem(&s_model, id, atom, &value);
}

static void testTurn(void)
{
    const ModelVirtual *daylight;
    const ModelItem *sunrise;

    testModel();
    CoreDaylight_Turn(&s_model, TEST_DAY_MS);
    CHECK(s_model.virtuals.entries[0].isUsed == 0, "no Daylight sensor before the coordinator is known");

    s_model.coordinator = 0x00212EFFFF0E212Eull;
    CoreDaylight_Turn(&s_model, TEST_DAY_MS);
    daylight = &s_model.virtuals.entries[0];
    CHECK(daylight->isUsed && daylight->id == 1 &&
              Dc_streq(DC_TEXT_GET(daylight->uniqueId).text, "00:21:2e:ff:ff:0e:21:2e-01") &&
              Dc_streq(DC_TEXT_GET(daylight->modelId).text, "PHDL00") && !testItem(daylight, "state/daylight")->isSet,
          "made as legacy makes it, its uniqueid the coordinator's mac and -01, nothing reckoned without a place");

    testSetText(1, "config/lat", "50.5");
    testSetText(1, "config/long", "30.5");
    CoreDaylight_Turn(&s_model, TEST_DAY_MS + 12ll * 3600000ll);
    sunrise = testItem(daylight, "state/sunrise");
    CHECK(testItem(daylight, "config/configured")->number == 1 && testItem(daylight, "state/daylight")->number == 1 &&
              testItem(daylight, "state/dark")->number == 0 &&
              testItem(daylight, "state/status")->number == CORE_DAYLIGHT_SOLAR_NOON,
          "noon of a place: configured, daylight, not dark, the phase after solar noon");
    CHECK(sunrise->isSet && sunrise->number >= 1362458095000ll && sunrise->number <= 1362458097000ll,
          "its sunrise of the day, suncalc's, to the second");
    CoreDaylight_Turn(&s_model, TEST_DAY_MS + 20ll * 3600000ll);
    CHECK(testItem(daylight, "state/daylight")->number == 0 && testItem(daylight, "state/dark")->number == 1 &&
              testItem(daylight, "state/status")->number == CORE_DAYLIGHT_NIGHT_START,
          "its evening: dark, the night's phase");
}

int main(void)
{
    testTimes();
    testTurn();
    return Harness_Finish("unit.core_daylight");
}
