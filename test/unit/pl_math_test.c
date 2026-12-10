/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/platform/pl_math: the shortest round-trip digits ECMA-262's number to string
   is built on, and decimal parsing, at the values where they go wrong. */

#include "harness.h"
#include "pl.h"
#include "dc_mem.h"

static int testDigits(double value, const char *digits, int32_t exponent)
{
    char out[32];
    uint32_t count = 0;
    int32_t n = 0;
    uint32_t length = Dc_strnlen(digits, 32);

    if (Pl_ShortestDigits(value, out, sizeof(out), &count, &n) != DC_OK)
        return 0;

    return count == length && Dc_memcmp(out, digits, length) == 0 && n == exponent;
}

static void testShortest(void)
{
    char out[32];
    uint32_t count;
    int32_t n;

    CHECK(testDigits(0.1, "1", 0), "0.1 is the one digit 1, at 10^0");
    CHECK(testDigits(1.0, "1", 1), "1 at 10^1");
    CHECK(testDigits(123.0, "123", 3), "an integer is its digits");
    CHECK(testDigits(1e21, "1", 22), "1e21");
    CHECK(testDigits(5e-7, "5", -6), "5e-7");
    CHECK(testDigits(123456789012345680000.0, "12345678901234568", 21),
          "a large integer: no more digits than read back");
    CHECK(testDigits(9007199254740994.0, "9007199254740994", 16), "2^53 + 2, exactly");
    CHECK(testDigits(0.1 + 0.2, "30000000000000004", 0), "0.1 + 0.2 needs all seventeen");
    CHECK(Pl_ShortestDigits(0.0, out, sizeof(out), &count, &n) == DC_ERR_INVALID, "0 is the caller's");
    CHECK(Pl_ShortestDigits(-1.0, out, sizeof(out), &count, &n) == DC_ERR_INVALID, "and so is a sign");
    CHECK(Pl_ShortestDigits(Pl_Infinity(), out, sizeof(out), &count, &n) == DC_ERR_INVALID, "and infinity");
}

static void testParse(void)
{
    double value = 0;
    uint32_t used = 0;

    CHECK(Pl_ParseDecimal("2.54", 4, &value, &used) == DC_OK && value == 2.54 && used == 4, "a decimal is read");
    CHECK(Pl_ParseDecimal("1e3x", 4, &value, &used) == DC_OK && value == 1000.0 && used == 3,
          "with an exponent, to where it ends");
    CHECK(Pl_ParseDecimal(".5", 2, &value, &used) == DC_OK && value == 0.5, "a leading point is a number");
    CHECK(Pl_ParseDecimal("0x10", 4, &value, &used) == DC_ERR_INVALID, "hex is not this reader's");
    CHECK(Pl_ParseDecimal(" 1", 2, &value, &used) == DC_ERR_INVALID, "nor leading space");
    CHECK(Pl_ParseDecimal("inf", 3, &value, &used) == DC_ERR_INVALID, "nor infinity");
}

static void testMath(void)
{
    CHECK(Pl_Fmod(-7.0, 2.0) == -1.0 && Pl_Fmod(7.0, -2.0) == 1.0, "a remainder takes the dividend's sign");
    CHECK(Pl_Floor(-2.5) == -3.0 && Pl_Ceil(-2.5) == -2.0, "floor and ceil");
    CHECK(Pl_Log10(1000.0) == 3.0 && Pl_Sqrt(16.0) == 4.0 && Pl_Pow(2.0, 10.0) == 1024.0, "log10, sqrt, pow");
    CHECK(Pl_Cbrt(-27.0) < -2.9999999 && Pl_Cbrt(-27.0) > -3.0000001 && Pl_Hypot(3.0, 4.0) == 5.0 &&
              Pl_Hypot(3e200, 4e200) > 4.9999999e200 && Pl_Hypot(3e200, 4e200) < 5.0000001e200,
          "cbrt of a negative, hypot without overflow");
    CHECK(Pl_Log(1.0) == 0.0 && Pl_Log(Pl_Pow(2.718281828459045, 3.0)) > 2.999999 &&
              Pl_Log(Pl_Pow(2.718281828459045, 3.0)) < 3.000001,
          "the natural logarithm");
    CHECK(Pl_Atan2(1.0, 0.0) > 1.5707963 && Pl_Atan2(1.0, 0.0) < 1.5707964 && Pl_Atan2(0.0, -1.0) > 3.1415926 &&
              Pl_Atan2(-0.0, 1.0) == 0.0,
          "atan2, y first, the whole circle");
}

int main(void)
{
    testShortest();
    testParse();
    testMath();
    return Harness_Finish("unit.pl_math");
}
