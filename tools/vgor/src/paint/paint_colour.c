/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "pl.h"
#include "paint_inner.h"

/* The ramps both themes share, as the browser's dark theme takes the light one's. */
#define PAINT_RAMPS_BOTH                                                                                     \
    { { 0, 0, 0, 0 }, { 0x3b6fb6, 0x5fb0c9, 0xe9c25a, 0xd9572b }, { 0xd8c9a3, 0x7fb2c9, 0x2f6f9f, 0 },          \
      { 0x57554f, 0xc8b25a, 0xffe36e, 0 } },                                                                  \
    { 0, 4, 3, 3 }

static const PaintTheme s_light = {
    { 0x161719, 0x161719, 0x45474c, 0xc4c2bb, 0xf2f1ed, 0xf8c448, 0x1b7340, 0x8a5a00, 0xb3261e, 0xe4e3de },
    PAINT_RAMPS_BOTH,
    1.0
};

static const PaintTheme s_dark = {
    { 0xf4f4f2, 0xf4f4f2, 0xa8aaae, 0x3a3c42, 0x161719, 0xf8c448, 0x4eca7a, 0xf8c448, 0xff6b6b, 0x26272b },
    PAINT_RAMPS_BOTH,
    1.0
};

const PaintTheme *Paint_Theme(int dark)
{
    if (dark)
        return &s_dark;

    return &s_light;
}

void Paint_Ground(const PaintTheme *theme, double rgba[4])
{
    PaintColour_Rgba(theme->colours[PAINT_PAGE], 1.0, rgba);
}

static double paintToLinear(double c)
{
    double v = c / 255.0;

    if (v <= 0.04045)
        return v / 12.92;

    return Pl_Pow((v + 0.055) / 1.055, 2.4);
}

static double paintFromLinear(double v)
{
    double c;

    if (v <= 0.0031308)
        c = 12.92 * v;
    else
        c = 1.055 * Pl_Pow(v, 1.0 / 2.4) - 0.055;

    c *= 255.0;

    if (c > 255.0)
        return 255.0;

    if (!(c > 0.0))
        return 0.0;

    return c;
}

/* sRGB to OKLab, so a ramp's middle is as bright and as clear as its ends. */
static void paintOklab(uint32_t rgb, double lab[3])
{
    double r = paintToLinear((rgb >> 16) & 0xFFu);
    double g = paintToLinear((rgb >> 8) & 0xFFu);
    double b = paintToLinear(rgb & 0xFFu);
    double l = Pl_Cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    double m = Pl_Cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    double s = Pl_Cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);

    lab[0] = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s;
    lab[1] = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
    lab[2] = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
}

static uint32_t paintRound(double c)
{
    double whole = Pl_Floor(c);

    if (c - whole >= 0.5)
        whole += 1.0;

    return (uint32_t)whole;
}

static uint32_t paintRgbOf(const double lab[3])
{
    double l = Pl_Pow(lab[0] + 0.3963377774 * lab[1] + 0.2158037573 * lab[2], 3.0);
    double m = Pl_Pow(lab[0] - 0.1055613458 * lab[1] - 0.0638541728 * lab[2], 3.0);
    double s = Pl_Pow(lab[0] - 0.0894841775 * lab[1] - 1.2914855480 * lab[2], 3.0);
    uint32_t r = paintRound(paintFromLinear(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s));
    uint32_t g = paintRound(paintFromLinear(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s));
    uint32_t b = paintRound(paintFromLinear(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s));

    return (r << 16) | (g << 8) | b;
}

uint32_t Paint_RampColour(const uint32_t *stops, uint32_t count, double place)
{
    double a[3];
    double b[3];
    double mixed[3];
    double at;
    double f;
    uint32_t i;
    uint32_t k;

    if (count == 0)
        return 0;

    if (count == 1)
        return stops[0];

    if (!(place > 0.0))
        place = 0.0;

    if (place > 1.0)
        place = 1.0;

    at = place * (count - 1u);
    i = (uint32_t)Pl_Floor(at);

    if (i > count - 2u)
        i = count - 2u;

    f = at - i;
    paintOklab(stops[i], a);
    paintOklab(stops[i + 1u], b);

    for (k = 0; k < 3; k++)
        mixed[k] = a[k] + (b[k] - a[k]) * f;

    return paintRgbOf(mixed);
}

static uint32_t paintOctet(double c)
{
    if (!(c > 0.0))
        return 0;

    if (c > 255.0)
        return 255;

    return paintRound(c);
}

int PaintColour_Of(const PoseColour *colour, const PaintTheme *theme, uint32_t *rgb)
{
    uint32_t ramp;

    switch (colour->kind)
    {
    case POSE_COLOUR_RGB:
        *rgb = (paintOctet(colour->rgb[0]) << 16) | (paintOctet(colour->rgb[1]) << 8) | paintOctet(colour->rgb[2]);
        return 1;
    case POSE_COLOUR_RAMP:
        if (!(colour->index >= 0.0 && colour->index < PAINT_RAMPS) || Pl_Floor(colour->index) != colour->index)
            return 0;

        ramp = (uint32_t)colour->index;

        if (theme->rampStops[ramp] == 0)
            return 0;

        *rgb = Paint_RampColour(theme->ramps[ramp], theme->rampStops[ramp], colour->place);
        return 1;
    default:
        *rgb = theme->colours[0];

        if (colour->index >= 0.0 && colour->index < PAINT_COLOURS && Pl_Floor(colour->index) == colour->index)
            *rgb = theme->colours[(uint32_t)colour->index];

        return 1;
    }
}

void PaintColour_Rgba(uint32_t rgb, double alpha, double rgba[4])
{
    rgba[0] = ((rgb >> 16) & 0xFFu) / 255.0;
    rgba[1] = ((rgb >> 8) & 0xFFu) / 255.0;
    rgba[2] = (rgb & 0xFFu) / 255.0;
    rgba[3] = alpha;
}
