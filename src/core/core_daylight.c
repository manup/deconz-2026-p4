/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_daylight.h"
#include "dc_deadline.h"
#include "dc_mem.h"
#include "dc_time.h"
#include "model_uid.h"
#include "pl.h"
#include "sun.h"

#define CORE_DAYLIGHT_MINUTE_MS 60000
#define CORE_DAYLIGHT_LAT_MAX_DEG 90.0
#define CORE_DAYLIGHT_LNG_MAX_DEG 180.0
#define CORE_DAYLIGHT_UNIQUEID_ENDPOINT 0x01

static const CoreDaylightStatus s_statusOfEvent[SUN_EVENT_COUNT] = {
    CORE_DAYLIGHT_NADIR,         CORE_DAYLIGHT_NIGHT_END,     CORE_DAYLIGHT_NAUTICAL_DAWN, CORE_DAYLIGHT_DAWN,
    CORE_DAYLIGHT_SUNRISE_START, CORE_DAYLIGHT_SUNRISE_END,   CORE_DAYLIGHT_GOLDEN_HOUR1,  CORE_DAYLIGHT_SOLAR_NOON,
    CORE_DAYLIGHT_GOLDEN_HOUR2,  CORE_DAYLIGHT_SUNSET_START,  CORE_DAYLIGHT_SUNSET_END,    CORE_DAYLIGHT_DUSK,
    CORE_DAYLIGHT_NAUTICAL_DUSK, CORE_DAYLIGHT_NIGHT_START
};

typedef struct CoreDaylightPlace
{
    double latDeg;
    double lngDeg;
    int64_t sunriseOffsetMs;
    int64_t sunsetOffsetMs;
} CoreDaylightPlace;

static DcAtom coreDaylightType(const Model *model)
{
    DcAtom type = 0;

    (void)DcAtoms_Find(model->atoms, DC_STR("Daylight"), &type);
    return type;
}

void CoreDaylight_Make(Model *model)
{
    char uniqueId[MODEL_UID_MAX];
    DcAtom type = coreDaylightType(model);
    const ModelVirtualSpec *spec = ModelVirtuals_Spec(&model->virtuals, type);

    if (!spec || model->coordinator == 0)
        return;

    if (ModelVirtuals_ByType(&model->virtuals, type))
        return;

    ModelUid_SubDevice(model->coordinator, CORE_DAYLIGHT_UNIQUEID_ENDPOINT, 0, 0, uniqueId);
    (void)Model_AddVirtual(model, type, DcStr_Bounded(uniqueId, sizeof(uniqueId)), DcAtoms_Text(model->atoms, type),
                           DcAtoms_Text(model->atoms, spec->modelId), DcAtoms_Text(model->atoms, spec->manufacturer),
                           DcAtoms_Text(model->atoms, spec->swVersion));
}

static ModelItem *coreDaylightItem(Model *model, ModelVirtual *sensor, DcStr name)
{
    DcAtom atom = 0;

    if (DcAtoms_Find(model->atoms, name, &atom) != DC_OK)
        return 0;

    return ModelVirtuals_Item(&model->virtuals, sensor, atom, 0);
}

static void coreDaylightSetNumber(Model *model, ModelVirtual *sensor, DcStr name, ModelValueKind kind, double number)
{
    ModelItem *item = coreDaylightItem(model, sensor, name);
    ModelValue value;

    if (!item)
        return;

    if (item->isSet && (double)item->number == number)
        return;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = kind;
    value.number = number;
    (void)Model_SetVirtualItem(model, sensor->id, item->def->name, &value);
}

static void coreDaylightSetTime(Model *model, ModelVirtual *sensor, DcStr name, int64_t atMs)
{
    char text[DC_TIME_TEXT_Z_LENGTH + 1];
    ModelItem *item = coreDaylightItem(model, sensor, name);
    ModelValue value;

    if (!item)
        return;

    if (item->isSet && item->number / 1000 == atMs / 1000)
        return;

    DcTime_UtcTextZ((uint64_t)atMs, text);
    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = DcStr_Make(text, DC_TIME_TEXT_Z_LENGTH);
    (void)Model_SetVirtualItem(model, sensor->id, item->def->name, &value);
}

static int coreDaylightParseItemDecimal(const ModelItem *item, double *out)
{
    DcStr text;
    uint32_t used = 0;

    if (!item || !item->isSet)
        return 0;

    if (item->type != MODEL_ITEM_STRING)
        return 0;

    text = DC_TEXT_GET(item->text);

    if (text.length == 0)
        return 0;

    if (Pl_ParseDecimal(text.text, text.length, out, &used) != DC_OK)
        return 0;

    return used == text.length;
}

static int coreDaylightIsWithin(double value, double max)
{
    return value >= -max && value <= max;
}

static int64_t coreDaylightOffsetMs(Model *model, ModelVirtual *sensor, DcStr name)
{
    const ModelItem *offset = coreDaylightItem(model, sensor, name);

    if (!offset || !offset->isSet)
        return 0;

    return offset->number * CORE_DAYLIGHT_MINUTE_MS;
}

static int coreDaylightPlace(Model *model, ModelVirtual *sensor, CoreDaylightPlace *place)
{
    if (!coreDaylightParseItemDecimal(coreDaylightItem(model, sensor, DC_STR("config/lat")), &place->latDeg))
        return 0;

    if (!coreDaylightParseItemDecimal(coreDaylightItem(model, sensor, DC_STR("config/long")), &place->lngDeg))
        return 0;

    if (!coreDaylightIsWithin(place->latDeg, CORE_DAYLIGHT_LAT_MAX_DEG))
        return 0;

    if (!coreDaylightIsWithin(place->lngDeg, CORE_DAYLIGHT_LNG_MAX_DEG))
        return 0;

    place->sunriseOffsetMs = coreDaylightOffsetMs(model, sensor, DC_STR("config/sunriseoffset"));
    place->sunsetOffsetMs = coreDaylightOffsetMs(model, sensor, DC_STR("config/sunsetoffset"));
    return 1;
}

/* the sun above the rise's altitude between its rise and its set, offset; all day when it never sets */
static int coreDaylightIsAbove(const SunTimes *times, SunEvent rise, SunEvent set, const CoreDaylightPlace *place,
                               int64_t nowMs)
{
    if (!times->isReached[rise] || !times->isReached[set])
        return times->isAbove[rise];

    if (nowMs <= times->epochMs[rise] + place->sunriseOffsetMs)
        return 0;

    return nowMs < times->epochMs[set] + place->sunsetOffsetMs;
}

static int coreDaylightStatus(const SunTimes *times, int64_t nowMs, CoreDaylightStatus *status)
{
    int64_t latestMs = 0;
    int hasOne = 0;
    uint32_t i;

    for (i = 0; i < SUN_EVENT_COUNT; i++)
    {
        if (!times->isReached[i] || times->epochMs[i] > nowMs)
            continue;

        if (hasOne && times->epochMs[i] < latestMs)
            continue;

        hasOne = 1;
        latestMs = times->epochMs[i];
        *status = s_statusOfEvent[i];
    }

    return hasOne;
}

static void coreDaylightReckon(Model *model, ModelVirtual *sensor, const CoreDaylightPlace *place, int64_t nowMs)
{
    CoreDaylightStatus status;
    SunTimes times;

    Sun_Times(nowMs, place->latDeg, place->lngDeg, &times);

    if (times.isReached[SUN_SUNRISE])
        coreDaylightSetTime(model, sensor, DC_STR("state/sunrise"), times.epochMs[SUN_SUNRISE]);

    if (times.isReached[SUN_SUNSET])
        coreDaylightSetTime(model, sensor, DC_STR("state/sunset"), times.epochMs[SUN_SUNSET]);

    coreDaylightSetNumber(model, sensor, DC_STR("state/daylight"), MODEL_VALUE_BOOL,
                          coreDaylightIsAbove(&times, SUN_SUNRISE, SUN_SUNSET, place, nowMs));
    coreDaylightSetNumber(model, sensor, DC_STR("state/dark"), MODEL_VALUE_BOOL,
                          !coreDaylightIsAbove(&times, SUN_DAWN, SUN_DUSK, place, nowMs));

    if (coreDaylightStatus(&times, nowMs, &status))
        coreDaylightSetNumber(model, sensor, DC_STR("state/status"), MODEL_VALUE_NUMBER, status);
}

void CoreDaylight_Start(CoreDaylight *daylight, uint32_t nowMs)
{
    daylight->turnAtMs = nowMs;
}

int CoreDaylight_NextDeadline(const CoreDaylight *daylight, const Model *model, uint32_t *atMs)
{
    if (!ModelVirtuals_HasType(&model->virtuals, coreDaylightType(model)))
        return 0;

    *atMs = daylight->turnAtMs;
    return 1;
}

void CoreDaylight_Turn(CoreDaylight *daylight, Model *model, uint32_t nowMs, uint64_t wallMs)
{
    ModelVirtual *sensor = ModelVirtuals_ByType(&model->virtuals, coreDaylightType(model));
    CoreDaylightPlace place;
    int isConfigured;

    if (!DcDeadline_IsReached(daylight->turnAtMs, nowMs))
        return;

    daylight->turnAtMs = nowMs + CORE_DAYLIGHT_TURN_INTERVAL_MS;

    if (!sensor || wallMs == 0)
        return;

    isConfigured = coreDaylightPlace(model, sensor, &place);
    coreDaylightSetNumber(model, sensor, DC_STR("config/configured"), MODEL_VALUE_BOOL, isConfigured);

    if (isConfigured)
        coreDaylightReckon(model, sensor, &place, (int64_t)wallMs);
}
