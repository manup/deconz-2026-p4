/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The sun's times are a port of suncalc's getTimes (https://github.com/mourner/suncalc,
   suncalc.js), as legacy's daylight.cpp ports it; suncalc is (c) 2011-2015, Vladimir
   Agafonkin, under the BSD 2-Clause licence, and its formulas are those of
   http://aa.quae.nl/en/reken/zonpositie.html. */

#include "dc_mem.h"
#include "dc_time.h"
#include "model_uid.h"
#include "pl.h"
#include "core_daylight.h"

#define CORE_DAYLIGHT_PI 3.14159265358979323846
#define CORE_DAYLIGHT_DAY_MS (1000.0 * 60.0 * 60.0 * 24.0)
#define CORE_DAYLIGHT_J1970 2440588.0
#define CORE_DAYLIGHT_J2000 2451545.0
#define CORE_DAYLIGHT_J0 0.0009
#define CORE_DAYLIGHT_RAD (CORE_DAYLIGHT_PI / 180.0)
#define CORE_DAYLIGHT_OBLIQUITY (CORE_DAYLIGHT_RAD * 23.4397)
#define CORE_DAYLIGHT_MINUTE_MS 60000

static double coreDaylightToDays(double ms)
{
    return ms / CORE_DAYLIGHT_DAY_MS - 0.5 + CORE_DAYLIGHT_J1970 - CORE_DAYLIGHT_J2000;
}

static double coreDaylightFromJulian(double j)
{
    return (j + 0.5 - CORE_DAYLIGHT_J1970) * CORE_DAYLIGHT_DAY_MS;
}

static double coreDaylightDeclination(double l)
{
    return Pl_Asin(Pl_Sin(CORE_DAYLIGHT_OBLIQUITY) * Pl_Sin(l));
}

static double coreDaylightMeanAnomaly(double d)
{
    return CORE_DAYLIGHT_RAD * (357.5291 + 0.98560028 * d);
}

static double coreDaylightEclipticLongitude(double m)
{
    double center = CORE_DAYLIGHT_RAD * (1.9148 * Pl_Sin(m) + 0.02 * Pl_Sin(2 * m) + 0.0003 * Pl_Sin(3 * m));

    return m + center + CORE_DAYLIGHT_RAD * 102.9372 + CORE_DAYLIGHT_PI;
}

static double coreDaylightApproxTransit(double ht, double lw, double n)
{
    return CORE_DAYLIGHT_J0 + (ht + lw) / (2 * CORE_DAYLIGHT_PI) + n;
}

static double coreDaylightSolarTransit(double ds, double m, double l)
{
    return CORE_DAYLIGHT_J2000 + ds + 0.0053 * Pl_Sin(m) - 0.0069 * Pl_Sin(2 * l);
}

/* the set time of the sun's altitude h */
static double coreDaylightSetJ(double h, double lw, double phi, double dec, double n, double m, double l)
{
    double w = Pl_Acos((Pl_Sin(h) - Pl_Sin(phi) * Pl_Sin(dec)) / (Pl_Cos(phi) * Pl_Cos(dec)));

    return coreDaylightSolarTransit(coreDaylightApproxTransit(w, lw, n), m, l);
}

void CoreDaylight_Times(int64_t atMs, double lat, double lng, CoreDaylightTime out[CORE_DAYLIGHT_TIMES])
{
    /* the sun's altitude, its morning's phase and its evening's */
    static const struct
    {
        double angle;
        int rise;
        int set;
    } pins[] = { { -0.833, CORE_DAYLIGHT_SUNRISE_START, CORE_DAYLIGHT_SUNSET_END },
                 { -0.3, CORE_DAYLIGHT_SUNRISE_END, CORE_DAYLIGHT_SUNSET_START },
                 { -6, CORE_DAYLIGHT_DAWN, CORE_DAYLIGHT_DUSK },
                 { -12, CORE_DAYLIGHT_NAUTICAL_DAWN, CORE_DAYLIGHT_NAUTICAL_DUSK },
                 { -18, CORE_DAYLIGHT_NIGHT_END, CORE_DAYLIGHT_NIGHT_START },
                 { 6, CORE_DAYLIGHT_GOLDEN_HOUR1, CORE_DAYLIGHT_GOLDEN_HOUR2 } };
    CoreDaylightTime swap;
    double lw = CORE_DAYLIGHT_RAD * -lng;
    double phi = CORE_DAYLIGHT_RAD * lat;
    double d = coreDaylightToDays((double)atMs);
    double n = Pl_Floor(d - CORE_DAYLIGHT_J0 - lw / (2 * CORE_DAYLIGHT_PI) + 0.5);
    double ds = coreDaylightApproxTransit(0, lw, n);
    double m = coreDaylightMeanAnomaly(ds);
    double l = coreDaylightEclipticLongitude(m);
    double dec = coreDaylightDeclination(l);
    double noon = coreDaylightSolarTransit(ds, m, l);
    double set;
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;

    out[count].phase = CORE_DAYLIGHT_SOLAR_NOON;
    out[count].atMs = (int64_t)coreDaylightFromJulian(noon);
    count++;
    out[count].phase = CORE_DAYLIGHT_NADIR;
    out[count].atMs = (int64_t)coreDaylightFromJulian(noon - 0.5);
    count++;

    for (i = 0; i < sizeof(pins) / sizeof(pins[0]); i++)
    {
        set = coreDaylightSetJ(pins[i].angle * CORE_DAYLIGHT_RAD, lw, phi, dec, n, m, l);
        out[count].phase = pins[i].rise;
        out[count].atMs = (int64_t)coreDaylightFromJulian(noon - (set - noon));
        count++;
        out[count].phase = pins[i].set;
        out[count].atMs = (int64_t)coreDaylightFromJulian(set);
        count++;
    }

    for (i = 1; i < CORE_DAYLIGHT_TIMES; i++)
    {
        for (j = i; j > 0 && out[j - 1].atMs > out[j].atMs; j--)
        {
            swap = out[j];
            out[j] = out[j - 1];
            out[j - 1] = swap;
        }
    }
}

/* The Daylight sensor's item of name; 0 for none. */
static ModelItem *coreDaylightItem(Model *model, ModelVirtual *daylight, const char *name)
{
    DcAtom atom = 0;

    if (DcAtoms_Find(model->atoms, DcStr_Bounded(name, 32), &atom) != DC_OK)
        return 0;

    return ModelVirtuals_Item(&model->virtuals, daylight, atom, 0);
}

/* An item set to a number or a bool only when it holds another, as legacy sets them. */
static void coreDaylightSet(Model *model, ModelVirtual *daylight, const char *name, uint8_t kind, double value)
{
    ModelItem *item = coreDaylightItem(model, daylight, name);
    ModelValue set;
    DcAtom atom = 0;

    if (!item || (item->isSet && (double)item->number == value))
        return;

    Dc_memset(&set, 0, sizeof(set));
    set.kind = kind;
    set.number = value;
    (void)DcAtoms_Find(model->atoms, DcStr_Bounded(name, 32), &atom);
    (void)Model_SetVirtualItem(model, daylight->id, atom, &set);
}

/* A time item set to atMs, as UTC text, only when it holds another. */
static void coreDaylightSetTime(Model *model, ModelVirtual *daylight, const char *name, int64_t atMs)
{
    char text[DC_TIME_TEXT_LENGTH + 2];
    ModelItem *item = coreDaylightItem(model, daylight, name);
    ModelValue set;
    DcAtom atom = 0;

    if (!item || atMs <= 0 || (item->isSet && item->number / 1000 == atMs / 1000))
        return;

    DcTime_UtcText((uint64_t)atMs, text);
    text[DC_TIME_TEXT_LENGTH] = 'Z';
    Dc_memset(&set, 0, sizeof(set));
    set.kind = MODEL_VALUE_STRING;
    set.text = DcStr_Make(text, DC_TIME_TEXT_LENGTH + 1);
    (void)DcAtoms_Find(model->atoms, DcStr_Bounded(name, 32), &atom);
    (void)Model_SetVirtualItem(model, daylight->id, atom, &set);
}

/* a text item's number: 0 when it holds none */
static int coreDaylightNumber(const ModelItem *item, double *out)
{
    DcStr text;
    uint32_t used = 0;

    if (!item || !item->isSet || item->type != MODEL_ITEM_STRING)
        return 0;

    text = DC_TEXT_GET(item->text);
    return text.length > 0 && Pl_ParseDecimal(text.text, text.length, out, &used) == DC_OK && used == text.length;
}

/* The Daylight sensor, made as legacy's rest_configuration.cpp makes it when none is. */
static ModelVirtual *coreDaylightSensor(Model *model)
{
    char uniqueId[MODEL_UID_MAX];
    const ModelVirtualSpec *spec;
    DcAtom type = 0;
    uint16_t id;
    uint32_t i;

    if (DcAtoms_Find(model->atoms, DC_STR("Daylight"), &type) != DC_OK)
        return 0;

    spec = ModelVirtuals_Spec(&model->virtuals, type);

    if (!spec)
        return 0;

    for (i = 0; i < MODEL_VIRTUAL_MAX; i++)
    {
        if (model->virtuals.entries[i].isUsed && model->virtuals.entries[i].type == type)
            return &model->virtuals.entries[i];
    }

    if (model->coordinator == 0)
        return 0;

    ModelUid_SubDevice(model->coordinator, 0x01, 0, 0, uniqueId);
    id = Model_AddVirtual(model, type, DcStr_Bounded(uniqueId, sizeof(uniqueId)), DC_STR("Daylight"),
                          DcAtoms_Text(model->atoms, spec->modelId), DcAtoms_Text(model->atoms, spec->manufacturer),
                          DcAtoms_Text(model->atoms, spec->swVersion));
    return ModelVirtuals_ById(&model->virtuals, id);
}

void CoreDaylight_Turn(Model *model, uint64_t wallMs)
{
    CoreDaylightTime times[CORE_DAYLIGHT_TIMES];
    ModelVirtual *daylight = coreDaylightSensor(model);
    const ModelItem *offset;
    int64_t sunrise = 0;
    int64_t sunset = 0;
    int64_t dawn = 0;
    int64_t dusk = 0;
    int64_t riseOffsetMs = 0;
    int64_t setOffsetMs = 0;
    int64_t nowMs = (int64_t)wallMs;
    double lat = 0;
    double lng = 0;
    int phase = 0;
    int isConfigured;
    uint32_t i;

    if (!daylight || wallMs == 0)
        return;

    isConfigured = coreDaylightNumber(coreDaylightItem(model, daylight, "config/lat"), &lat) &&
                   coreDaylightNumber(coreDaylightItem(model, daylight, "config/long"), &lng);
    coreDaylightSet(model, daylight, "config/configured", MODEL_VALUE_BOOL, isConfigured);

    if (!isConfigured)
        return;

    CoreDaylight_Times(nowMs, lat, lng, times);
    offset = coreDaylightItem(model, daylight, "config/sunriseoffset");

    if (offset && offset->isSet)
        riseOffsetMs = offset->number * CORE_DAYLIGHT_MINUTE_MS;

    offset = coreDaylightItem(model, daylight, "config/sunsetoffset");

    if (offset && offset->isSet)
        setOffsetMs = offset->number * CORE_DAYLIGHT_MINUTE_MS;

    for (i = 0; i < CORE_DAYLIGHT_TIMES; i++)
    {
        if (times[i].atMs <= nowMs)
            phase = times[i].phase;

        if (times[i].phase == CORE_DAYLIGHT_SUNRISE_START)
            sunrise = times[i].atMs;
        else if (times[i].phase == CORE_DAYLIGHT_SUNSET_END)
            sunset = times[i].atMs;
        else if (times[i].phase == CORE_DAYLIGHT_DAWN)
            dawn = times[i].atMs;
        else if (times[i].phase == CORE_DAYLIGHT_DUSK)
            dusk = times[i].atMs;
    }

    coreDaylightSetTime(model, daylight, "state/sunrise", sunrise);
    coreDaylightSetTime(model, daylight, "state/sunset", sunset);
    coreDaylightSet(model, daylight, "state/daylight", MODEL_VALUE_BOOL,
                    sunrise > 0 && sunset > 0 && nowMs > sunrise + riseOffsetMs && nowMs < sunset + setOffsetMs);
    coreDaylightSet(model, daylight, "state/dark", MODEL_VALUE_BOOL,
                    !(dawn > 0 && dusk > 0 && nowMs > dawn + riseOffsetMs && nowMs < dusk + setOffsetMs));

    if (phase != 0)
        coreDaylightSet(model, daylight, "state/status", MODEL_VALUE_NUMBER, phase);
}
