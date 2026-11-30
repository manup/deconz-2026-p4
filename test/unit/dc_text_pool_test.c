/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/base/dc_text_pool: texts kept in their slots, a text kept again or freed leaving its room
   unused until a text does not fit, then the live texts moved together, each slot's in place. */

#include "harness.h"
#include "dc_text_pool.h"

static char s_bytes[16];
static DcTextSlot s_slots[4];
static DcTextPool s_pool;

static int testIs(uint32_t slot, const char *text)
{
    return DcStr_EqualText(DcTextPool_Text(&s_pool, slot), text);
}

int main(void)
{
    DcTextPool_Init(&s_pool, s_bytes, sizeof(s_bytes), s_slots, 4);
    CHECK(testIs(0, "") && testIs(3, ""), "every slot empty");

    CHECK(DcTextPool_Keep(&s_pool, 2, DC_STR("abcde")) && DcTextPool_Keep(&s_pool, 0, DC_STR("fgh")) &&
              DcTextPool_Keep(&s_pool, 1, DC_STR("ijkl")) && testIs(2, "abcde") && testIs(0, "fgh") &&
              testIs(1, "ijkl") && s_pool.used == 12,
          "three texts kept, each in its slot");

    CHECK(DcTextPool_Keep(&s_pool, 2, DC_STR("xy")) && s_pool.used == 14 && testIs(2, "xy"),
          "a text kept again: after the others, its old room unused");

    DcTextPool_Free(&s_pool, 0);
    CHECK(testIs(0, "") && s_pool.used == 14, "a slot freed: empty, its room unused yet");

    CHECK(DcTextPool_Keep(&s_pool, 3, DC_STR("mnopqrs")) && s_pool.used == 13 && testIs(1, "ijkl") &&
              testIs(2, "xy") && testIs(3, "mnopqrs") && testIs(0, ""),
          "a text that does not fit: the live ones moved together in their order, then it kept");

    CHECK(!DcTextPool_Keep(&s_pool, 1, DC_STR("0123456789abc")) && testIs(1, "ijkl") && testIs(2, "xy") &&
              testIs(3, "mnopqrs"),
          "one too long even then: refused, its slot's own text and the others kept");

    CHECK(DcTextPool_Keep(&s_pool, 0, DC_STR("")) && testIs(0, ""), "an empty text: the slot empty");
    return Harness_Finish("unit.dc_text_pool");
}
