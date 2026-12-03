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
#include "pose_inner.h"

/* Linear RGB, its greatest made 1, gamma encoded as sRGB. */
static void poseNormalise(const double linear[3], double rgb[3])
{
    double clipped[3];
    double most = 1e-6;
    double l;
    double g;
    uint32_t i;

    for (i = 0; i < 3; i++)
    {
        clipped[i] = PoseMath_Max(0.0, linear[i]);
        most = PoseMath_Max(most, clipped[i]);
    }

    for (i = 0; i < 3; i++)
    {
        l = clipped[i] / most;

        if (l <= 0.0031308)
            g = 12.92 * l;
        else
            g = 1.055 * Pl_Pow(l, 1.0 / 2.4) - 0.055;

        rgb[i] = PoseMath_Round(PoseMath_Min(1.0, g) * 255.0);
    }
}

/* A black body's colour, Tanner Helland's fit, 1000 K to 40000 K. */
static void poseKelvin(double k, double rgb[3])
{
    double t = PoseMath_Min(40000.0, PoseMath_Max(1000.0, k)) / 100.0;
    double c[3];
    uint32_t i;

    c[0] = 255.0;
    c[2] = 255.0;

    if (t <= 66.0)
    {
        c[1] = 99.4708025861 * Pl_Log(t) - 161.1195681661;
    }
    else
    {
        c[0] = 329.698727446 * Pl_Pow(t - 60.0, -0.1332047592);
        c[1] = 288.1221695283 * Pl_Pow(t - 60.0, -0.0755148492);
    }

    if (t < 66.0)
    {
        if (t <= 19.0)
            c[2] = 0.0;
        else
            c[2] = 138.5177312231 * Pl_Log(t - 10.0) - 305.0447927307;
    }

    for (i = 0; i < 3; i++)
        rgb[i] = PoseMath_Round(PoseMath_Min(255.0, PoseMath_Max(0.0, c[i])));
}

/* Hue and saturation at full value: hue 0 to 65535 round the circle, saturation 0 to 254. */
static int poseHueSaturation(double hue, double saturation, double rgb[3])
{
    static const uint8_t sectors[6][3] = { { 0, 3, 1 }, { 2, 0, 1 }, { 1, 0, 3 }, { 1, 2, 0 }, { 3, 1, 0 }, { 0, 1, 2 } };
    double h = (hue / 65536.0) * 6.0;
    double s = saturation / 254.0;
    double f = h - Pl_Floor(h);
    double v[4];
    double sector = Pl_Fmod(Pl_Floor(h), 6.0);
    uint32_t i;

    if (!(sector >= 0.0))
        return 0;

    v[0] = 1.0;
    v[1] = 1.0 - s;
    v[2] = 1.0 - s * f;
    v[3] = 1.0 - s * (1.0 - f);

    for (i = 0; i < 3; i++)
        rgb[i] = PoseMath_Round(v[sectors[(uint32_t)sector][i]] * 255.0);

    return 1;
}

int Pose_LightColour(PoseValue value, double rgb[3])
{
    double linear[3];
    double x;
    double y;
    double z;

    switch (value.kind)
    {
    case POSE_VALUE_XY:
        if (!(value.b > 0.0))
            return 0;

        x = value.a / value.b;
        z = (1.0 - value.a - value.b) / value.b;
        y = 1.0;
        linear[0] = 3.2406 * x - 1.5372 * y - 0.4986 * z;
        linear[1] = -0.9689 * x + 1.8758 * y + 0.0415 * z;
        linear[2] = 0.0557 * x - 0.2040 * y + 1.0570 * z;
        poseNormalise(linear, rgb);
        return 1;
    case POSE_VALUE_CT:
        if (value.a == 0.0 || value.a != value.a)
            return 0;

        poseKelvin(1e6 / value.a, rgb);
        return 1;
    case POSE_VALUE_HS:
        return poseHueSaturation(value.a, value.b, rgb);
    default:
        return 0;
    }
}
