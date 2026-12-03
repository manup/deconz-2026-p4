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

/* The first of octet in text from from, text's length when none. */
static uint32_t poseFind(DcStr text, uint32_t from, char octet)
{
    uint32_t i;

    for (i = from; i < text.length; i++)
    {
        if (text.text[i] == octet)
            return i;
    }

    return text.length;
}

/* A finite decimal number, the whole of text. */
static int poseNumber(DcStr text, double *number)
{
    uint32_t used;

    if (text.length == 0 || Pl_ParseDecimal(text.text, text.length, number, &used) != DC_OK || used != text.length)
        return 0;

    return *number == *number && *number < Pl_Infinity() && *number > -Pl_Infinity();
}

/* count numbers, joined by commas, the whole of text. */
static int poseNumbers(DcStr text, double *numbers, uint32_t count)
{
    uint32_t from = 0;
    uint32_t comma;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        comma = poseFind(text, from, ',');

        if ((i + 1u < count) != (comma < text.length) ||
            !poseNumber(DcStr_Make(text.text + from, comma - from), &numbers[i]))
            return 0;

        from = comma + 1u;
    }

    return 1;
}

static int poseValueOf(DcStr text, PoseValue *value)
{
    uint32_t colon = poseFind(text, 0, ':');
    DcStr kind = DcStr_Make(text.text, colon);
    DcStr rest;
    double numbers[2];

    value->kind = POSE_VALUE_NUMBER;
    value->a = 0.0;
    value->b = 0.0;

    if (DcStr_EqualText(text, "true") || DcStr_EqualText(text, "false"))
    {
        value->a = (double)DcStr_EqualText(text, "true");
        return 1;
    }

    if (colon == text.length)
        return poseNumber(text, &value->a);

    rest = DcStr_Make(text.text + colon + 1u, text.length - colon - 1u);

    if (DcStr_EqualText(kind, "xy") || DcStr_EqualText(kind, "hs"))
    {
        value->kind = POSE_VALUE_XY;

        if (DcStr_EqualText(kind, "hs"))
            value->kind = POSE_VALUE_HS;

        if (!poseNumbers(rest, numbers, 2))
            return 0;

        value->a = numbers[0];
        value->b = numbers[1];
        return 1;
    }

    value->kind = POSE_VALUE_CT;
    return DcStr_EqualText(kind, "ct") && poseNumbers(rest, &value->a, 1);
}

DcStatus Pose_ParseGiven(DcStr text, PoseGiven *given)
{
    uint32_t equals = poseFind(text, 0, '=');
    DcStr left = DcStr_Make(text.text, equals);
    uint32_t colon = poseFind(left, 0, ':');

    given->chained = 0;
    given->chain = DC_STR("");
    given->name = left;

    if (equals == text.length)
        return DC_ERR_INVALID;

    if (colon < left.length)
    {
        given->chained = 1;
        given->chain = DcStr_Make(left.text, colon);
        given->name = DcStr_Make(left.text + colon + 1u, poseFind(left, colon + 1u, ':') - colon - 1u);
    }

    if (given->name.length == 0 ||
        !poseValueOf(DcStr_Make(text.text + equals + 1u, text.length - equals - 1u), &given->value))
        return DC_ERR_INVALID;

    return DC_OK;
}
