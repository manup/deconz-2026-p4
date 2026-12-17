/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A port of suncalc's getTimes (https://github.com/mourner/suncalc, suncalc.js), as deCONZ v2's
   daylight.cpp ports it; suncalc is (c) 2011-2015, Vladimir Agafonkin, under the BSD 2-Clause
   licence, and its formulas are those of http://aa.quae.nl/en/reken/zonpositie.html. */

#include "dc_mem.h"
#include "pl.h"
#include "sun.h"

#define SUN_PI 3.14159265358979323846
#define SUN_DAY_MS (1000.0 * 60.0 * 60.0 * 24.0)
#define SUN_J1970 2440588.0
#define SUN_J2000 2451545.0
#define SUN_J0 0.0009
#define SUN_RAD (SUN_PI / 180.0)
#define SUN_OBLIQUITY (SUN_RAD * 23.4397)

typedef struct SunDay
{
    double lw;
    double phi;
    double n;
    double m;
    double l;
    double dec;
    double noon;
} SunDay;

typedef struct SunAltitude
{
    double altitudeDeg;
    SunEvent rise;
    SunEvent set;
} SunAltitude;

static const SunAltitude s_altitudes[] = { { -0.833, SUN_SUNRISE, SUN_SUNSET },
                                           { -0.3, SUN_SUNRISE_END, SUN_SUNSET_START },
                                           { -6, SUN_DAWN, SUN_DUSK },
                                           { -12, SUN_NAUTICAL_DAWN, SUN_NAUTICAL_DUSK },
                                           { -18, SUN_NIGHT_END, SUN_NIGHT },
                                           { 6, SUN_GOLDEN_HOUR_END, SUN_GOLDEN_HOUR } };

static double sunToDays(double ms)
{
    return ms / SUN_DAY_MS - 0.5 + SUN_J1970 - SUN_J2000;
}

static int64_t sunMsOfJulian(double j)
{
    return (int64_t)((j + 0.5 - SUN_J1970) * SUN_DAY_MS);
}

static double sunDeclination(double l)
{
    return Pl_Asin(Pl_Sin(SUN_OBLIQUITY) * Pl_Sin(l));
}

static double sunMeanAnomaly(double d)
{
    return SUN_RAD * (357.5291 + 0.98560028 * d);
}

static double sunEclipticLongitude(double m)
{
    double center = SUN_RAD * (1.9148 * Pl_Sin(m) + 0.02 * Pl_Sin(2 * m) + 0.0003 * Pl_Sin(3 * m));

    return m + center + SUN_RAD * 102.9372 + SUN_PI;
}

static double sunApproxTransit(double ht, double lw, double n)
{
    return SUN_J0 + (ht + lw) / (2 * SUN_PI) + n;
}

static double sunSolarTransit(double ds, double m, double l)
{
    return SUN_J2000 + ds + 0.0053 * Pl_Sin(m) - 0.0069 * Pl_Sin(2 * l);
}

static void sunDay(int64_t atMs, double latDeg, double lngDeg, SunDay *day)
{
    double ds;

    day->lw = SUN_RAD * -lngDeg;
    day->phi = SUN_RAD * latDeg;
    day->n = Pl_Floor(sunToDays((double)atMs) - SUN_J0 - day->lw / (2 * SUN_PI) + 0.5);
    ds = sunApproxTransit(0, day->lw, day->n);
    day->m = sunMeanAnomaly(ds);
    day->l = sunEclipticLongitude(day->m);
    day->dec = sunDeclination(day->l);
    day->noon = sunSolarTransit(ds, day->m, day->l);
}

static void sunAltitudeTimes(const SunDay *day, const SunAltitude *altitude, SunTimes *out)
{
    double h = altitude->altitudeDeg * SUN_RAD;
    double hourAngleCos = (Pl_Sin(h) - Pl_Sin(day->phi) * Pl_Sin(day->dec)) / (Pl_Cos(day->phi) * Pl_Cos(day->dec));
    double set;

    if (hourAngleCos < -1.0)
    {
        out->isAbove[altitude->rise] = 1;
        out->isAbove[altitude->set] = 1;
        return;
    }

    if (hourAngleCos > 1.0)
        return;

    set = sunSolarTransit(sunApproxTransit(Pl_Acos(hourAngleCos), day->lw, day->n), day->m, day->l);
    out->isReached[altitude->rise] = 1;
    out->epochMs[altitude->rise] = sunMsOfJulian(day->noon - (set - day->noon));
    out->isReached[altitude->set] = 1;
    out->epochMs[altitude->set] = sunMsOfJulian(set);
}

void Sun_Times(int64_t atMs, double latDeg, double lngDeg, SunTimes *out)
{
    SunDay day;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    sunDay(atMs, latDeg, lngDeg, &day);
    out->isReached[SUN_SOLAR_NOON] = 1;
    out->epochMs[SUN_SOLAR_NOON] = sunMsOfJulian(day.noon);
    out->isReached[SUN_NADIR] = 1;
    out->epochMs[SUN_NADIR] = sunMsOfJulian(day.noon - 0.5);

    for (i = 0; i < sizeof(s_altitudes) / sizeof(s_altitudes[0]); i++)
        sunAltitudeTimes(&day, &s_altitudes[i], out);
}
