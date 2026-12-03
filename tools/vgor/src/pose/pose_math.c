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

double PoseMath_NaN(void)
{
    return Pl_Infinity() - Pl_Infinity();
}

double PoseMath_Min(double a, double b)
{
    if (a != a || b != b)
        return PoseMath_NaN();

    if (b < a)
        return b;

    return a;
}

double PoseMath_Max(double a, double b)
{
    if (a != a || b != b)
        return PoseMath_NaN();

    if (b > a)
        return b;

    return a;
}

double PoseMath_Round(double value)
{
    double whole = Pl_Floor(value);

    if (value - whole >= 0.5)
        whole += 1.0;

    return whole;
}

double PoseValue_Number(PoseValue value)
{
    if (value.kind == POSE_VALUE_NUMBER)
        return value.a;

    return PoseMath_NaN();
}

PoseValue PoseValue_Of(double number)
{
    PoseValue value;

    value.kind = POSE_VALUE_NUMBER;
    value.a = number;
    value.b = 0.0;
    return value;
}
