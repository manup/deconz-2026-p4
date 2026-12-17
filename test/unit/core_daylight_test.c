/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_daylight: the Daylight sensor made once the coordinator is known, nothing reckoned
   without a place; at noon of 2013-03-05 at 50.5 N, 30.5 E daylight, not dark, the phase after
   solar noon, its sunrise suncalc's; its evening dark; at 70 N at midsummer daylight all day, at
   midwinter dark all day; a latitude past 90 degrees no place. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "core_daylight.h"

#define TEST_DAY_MS 1362441600000ll         /* 2013-03-05T00:00:00Z */
#define TEST_MIDSUMMER_MS 1782000000000ll   /* 2026-06-21T00:00:00Z */
#define TEST_MIDWINTER_MS 1797811200000ll   /* 2026-12-21T00:00:00Z */
#define TEST_HOUR_MS 3600000ll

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

static CoreDaylight s_daylight;
static uint32_t s_nowMs;

/* a turn CORE_DAYLIGHT_TURN_INTERVAL_MS after the last, the wall clock at wallMs */
static void testTurnAt(int64_t wallMs)
{
    s_nowMs += CORE_DAYLIGHT_TURN_INTERVAL_MS;
    CoreDaylight_Turn(&s_daylight, &s_model, s_nowMs, (uint64_t)wallMs);
}

static void testTurn(void)
{
    const ModelVirtual *daylight;
    const ModelItem *sunrise;

    testModel();
    CoreDaylight_Make(&s_model);
    CHECK(s_model.virtuals.entries[0].isUsed == 0, "no Daylight sensor before the coordinator is known");

    s_model.coordinator = 0x00212EFFFF0E212Eull;
    CoreDaylight_Make(&s_model);
    CoreDaylight_Make(&s_model);
    testTurnAt(TEST_DAY_MS);
    daylight = &s_model.virtuals.entries[0];
    CHECK(daylight->isUsed && daylight->id == 1 && !s_model.virtuals.entries[1].isUsed &&
              Dc_streq(DC_TEXT_GET(daylight->uniqueId).text, "00:21:2e:ff:ff:0e:21:2e-01") &&
              Dc_streq(DC_TEXT_GET(daylight->modelId).text, "PHDL00") && !testItem(daylight, "state/daylight")->isSet,
          "made once, as deCONZ v2 makes it, its uniqueid the coordinator's mac and -01, nothing reckoned without a "
          "place");

    testSetText(1, "config/lat", "50.5");
    testSetText(1, "config/long", "30.5");
    CoreDaylight_Turn(&s_daylight, &s_model, s_nowMs + 1, (uint64_t)(TEST_DAY_MS + 12ll * TEST_HOUR_MS));
    CHECK(testItem(daylight, "config/configured")->number == 0, "not reckoned again before its interval");

    testTurnAt(TEST_DAY_MS + 12ll * TEST_HOUR_MS);
    sunrise = testItem(daylight, "state/sunrise");
    CHECK(testItem(daylight, "config/configured")->number == 1 && testItem(daylight, "state/daylight")->number == 1 &&
              testItem(daylight, "state/dark")->number == 0 &&
              testItem(daylight, "state/status")->number == CORE_DAYLIGHT_SOLAR_NOON,
          "noon of a place: configured, daylight, not dark, the phase after solar noon");
    CHECK(sunrise->isSet && sunrise->number >= 1362458095000ll && sunrise->number <= 1362458097000ll,
          "its sunrise of the day, suncalc's, to the second");
    testTurnAt(TEST_DAY_MS + 20ll * TEST_HOUR_MS);
    CHECK(testItem(daylight, "state/daylight")->number == 0 && testItem(daylight, "state/dark")->number == 1 &&
              testItem(daylight, "state/status")->number == CORE_DAYLIGHT_NIGHT_START,
          "its evening: dark, the night's phase");
}

static void testPolar(void)
{
    const ModelVirtual *daylight = &s_model.virtuals.entries[0];

    testSetText(1, "config/lat", "70");
    testSetText(1, "config/long", "20");
    testTurnAt(TEST_MIDSUMMER_MS);
    CHECK(testItem(daylight, "state/daylight")->number == 1 && testItem(daylight, "state/dark")->number == 0,
          "70 N at midsummer midnight: daylight, not dark, as the sun does not set");
    testTurnAt(TEST_MIDWINTER_MS + 11ll * TEST_HOUR_MS);
    CHECK(testItem(daylight, "state/daylight")->number == 0, "70 N at midwinter noon: no daylight, as the sun does not rise");

    testSetText(1, "config/lat", "500");
    testTurnAt(TEST_DAY_MS);
    CHECK(testItem(daylight, "config/configured")->number == 0, "a latitude past 90 degrees: no place");
}

static void testFirstTurnLateInTheClock(void)
{
    CoreDaylight daylight;
    uint32_t atMs = 0;

    CoreDaylight_Start(&daylight, 0x90000000u);
    CHECK(CoreDaylight_NextDeadline(&daylight, &s_model, &atMs) && atMs == 0x90000000u,
          "started at a millisecond clock past half its range: due at once, not after the clock wraps");
    testSetText(1, "config/lat", "50.5");
    CoreDaylight_Turn(&daylight, &s_model, 0x90000000u, (uint64_t)(TEST_DAY_MS + 12ll * TEST_HOUR_MS));
    CHECK(testItem(&s_model.virtuals.entries[0], "config/configured")->number == 1 &&
              daylight.turnAtMs == 0x90000000u + CORE_DAYLIGHT_TURN_INTERVAL_MS,
          "and reckoned at its first turn");
}

int main(void)
{
    testTurn();
    testPolar();
    testFirstTurnLateInTheClock();
    return Harness_Finish("unit.core_daylight");
}
