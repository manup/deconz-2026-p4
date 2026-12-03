/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "jsjson.h"
#include "pose_inner.h"
#include "u_sstream.h"

#define POSE_FIXED_DECIMALS_MAX 6
#define POSE_FIXED_EXACT 1e21   /* toFixed's digits below it, String()'s from it */

/* A whole number up to 2^128, as two halves. */
typedef struct PoseWide
{
    uint64_t high;
    uint64_t low;
} PoseWide;

static PoseWide poseWideTimes(PoseWide a, uint32_t factor)
{
    uint64_t lowLow = (a.low & 0xFFFFFFFFu) * factor;
    uint64_t lowHigh = (a.low >> 32) * factor + (lowLow >> 32);
    PoseWide out;

    out.low = (lowLow & 0xFFFFFFFFu) | (lowHigh << 32);
    out.high = a.high * factor + (lowHigh >> 32);
    return out;
}

static PoseWide poseWideShift(PoseWide a, int32_t bits)
{
    PoseWide out = a;

    if (bits >= 128 || bits <= -128)
    {
        out.high = 0;
        out.low = 0;
    }
    else if (bits >= 64)
    {
        out.high = a.low << (bits - 64);
        out.low = 0;
    }
    else if (bits > 0)
    {
        out.high = (a.high << bits) | (a.low >> (64 - bits));
        out.low = a.low << bits;
    }
    else if (bits <= -64)
    {
        out.low = a.high >> (-bits - 64);
        out.high = 0;
    }
    else if (bits < 0)
    {
        out.low = (a.low >> -bits) | (a.high << (64 + bits));
        out.high = a.high >> -bits;
    }

    return out;
}

static int poseWideBit(PoseWide a, uint32_t bit)
{
    if (bit >= 128)
        return 0;

    if (bit >= 64)
        return (int)((a.high >> (bit - 64)) & 1u);

    return (int)((a.low >> bit) & 1u);
}

/* a divided by 10, its remainder the digit. */
static uint32_t poseWideTenth(PoseWide *a)
{
    uint64_t parts[4];
    uint64_t rest = 0;
    uint32_t i;

    parts[0] = a->high >> 32;
    parts[1] = a->high & 0xFFFFFFFFu;
    parts[2] = a->low >> 32;
    parts[3] = a->low & 0xFFFFFFFFu;

    for (i = 0; i < 4; i++)
    {
        rest = (rest << 32) | parts[i];
        parts[i] = rest / 10u;
        rest = rest % 10u;
    }

    a->high = (parts[0] << 32) | parts[1];
    a->low = (parts[2] << 32) | parts[3];
    return (uint32_t)rest;
}

/* The integer n with n / 10^decimals nearest value, the greater of two as near: value
   exactly, as its double holds it. */
static PoseWide poseNearest(double value, uint32_t decimals)
{
    uint64_t bits;
    uint32_t biased;
    int32_t exponent;
    PoseWide n;
    uint32_t i;

    Dc_memcpy(&bits, &value, sizeof(bits));
    biased = (uint32_t)((bits >> 52) & 0x7FFu);
    n.high = 0;
    n.low = bits & 0xFFFFFFFFFFFFFull;
    exponent = -1074;

    if (biased > 0)
    {
        n.low |= 1ull << 52;
        exponent = (int32_t)biased - 1075;
    }

    for (i = 0; i < decimals; i++)
        n = poseWideTimes(n, 10u);

    if (exponent >= 0)
        return poseWideShift(n, exponent);

    if (-exponent > 128)
    {
        n.high = 0;
        n.low = 0;
        return n;
    }

    i = (uint32_t)poseWideBit(n, (uint32_t)(-exponent - 1));
    n = poseWideShift(n, exponent);
    n.low += i;

    if (n.low < i)
        n.high++;

    return n;
}

uint32_t PoseLabel_Fixed(double value, uint32_t decimals, char *out)
{
    char digits[POSE_FIXED_MAX];
    uint32_t count = 0;
    uint32_t length = 0;
    uint32_t i;
    U_SStream ss;
    PoseWide n;

    if (decimals > POSE_FIXED_DECIMALS_MAX)
        decimals = POSE_FIXED_DECIMALS_MAX;

    if (value != value || value >= POSE_FIXED_EXACT || value <= -POSE_FIXED_EXACT)
    {
        U_sstream_init(&ss, out, POSE_FIXED_MAX);
        JsJson_PutNumber(&ss, value);
        return ss.pos;
    }

    if (value < 0.0)
    {
        out[length] = '-';
        length++;
        value = -value;
    }

    n = poseNearest(value, decimals);

    while (count == 0 || n.high != 0 || n.low != 0)
    {
        digits[count] = (char)('0' + poseWideTenth(&n));
        count++;
    }

    while (count < decimals + 1u)
    {
        digits[count] = '0';
        count++;
    }

    for (i = count; i > 0; i--)
    {
        if (i == decimals && decimals > 0)
        {
            out[length] = '.';
            length++;
        }

        out[length] = digits[i - 1u];
        length++;
    }

    return length;
}

DcStatus PoseLabel_Text(const GrphDoc *doc, const GrphLabel *label, int hasValue, double value, Arena *arena,
                        DcStr *text)
{
    char shown[POSE_FIXED_MAX];
    DcStr pattern = doc->texts[label->text];
    uint32_t shownLength;
    uint32_t at;
    char *out;
    int32_t divisor = label->divisor;

    *text = pattern;

    if (label->input == 0 || !hasValue)
        return DC_OK;

    if (divisor == 0)
        divisor = 1;

    shownLength = PoseLabel_Fixed(value / divisor, label->decimals, shown);

    if (pattern.length == 0)
        pattern = DC_STR("{}");

    for (at = 0; at + 1u < pattern.length; at++)
    {
        if (pattern.text[at] == '{' && pattern.text[at + 1u] == '}')
            break;
    }

    if (at + 1u >= pattern.length)
        return DC_OK;

    out = Arena_Alloc(arena, pattern.length - 2u + shownLength + 1u, 1);

    if (!out)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(out, pattern.text, at);
    Dc_memcpy(out + at, shown, shownLength);
    Dc_memcpy(out + at + shownLength, pattern.text + at + 2u, pattern.length - at - 2u);
    *text = DcStr_Make(out, pattern.length - 2u + shownLength);
    return DC_OK;
}
