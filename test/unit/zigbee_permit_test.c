/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/zigbee_permit: the routers told as joining opens, again each minute for at most
   65 seconds, told of an early close, and told nothing when it runs out. */

#include "harness.h"
#include "zigbee_permit.h"

static ZigbeePermit s_permit;

/* The broadcast due at nowMs sent; its seconds, or -1 when none was due. */
static int testSend(uint32_t nowMs)
{
    uint8_t seconds;
    uint8_t sequence;

    if (!ZigbeePermit_Due(&s_permit, nowMs, &seconds, &sequence))
        return -1;

    ZigbeePermit_Sent(&s_permit, nowMs);
    return seconds;
}

static void testOpenAndResend(void)
{
    uint8_t seconds;
    uint8_t first;
    uint8_t second;

    ZigbeePermit_Init(&s_permit);
    CHECK(testSend(1000) == -1, "closed: nothing due");

    ZigbeePermit_Set(&s_permit, 200, 1000);
    CHECK(ZigbeePermit_Due(&s_permit, 1000, &seconds, &first) && seconds == 65,
          "opened for 200 s: told at once, for 65 s at most");
    ZigbeePermit_Sent(&s_permit, 1000);
    CHECK(testSend(60999) == -1, "nothing more within the minute");
    CHECK(ZigbeePermit_Due(&s_permit, 61000, &seconds, &second) && seconds == 65 && second == (uint8_t)(first + 1),
          "a minute on, told again, under the next sequence number");
    ZigbeePermit_Sent(&s_permit, 61000);
    CHECK(testSend(121000) == 65, "and again a minute later");
    CHECK(testSend(181000) == 20, "the last broadcast for the seconds left");
    CHECK(testSend(201000) == -1 && s_permit.state == ZIGBEE_PERMIT_CLOSED,
          "run out: nothing told, every router's timer ends with it");

    ZigbeePermit_Set(&s_permit, 30, 300000);
    CHECK(testSend(300000) == 30, "opened again");
    ZigbeePermit_Set(&s_permit, 100, 310000);
    CHECK(testSend(310000) == 65, "opened anew while open: told at once, not a minute after the last");
    CHECK(testSend(370500) == 40, "a part of a second left counts as a whole one");
}

static void testClose(void)
{
    ZigbeePermit_Init(&s_permit);
    ZigbeePermit_Set(&s_permit, 0, 1000);
    CHECK(testSend(1000) == -1, "closed while closed: nothing told");

    ZigbeePermit_Set(&s_permit, 30, 1000);
    CHECK(testSend(1000) == 30, "opened for 30 s: told for 30");
    ZigbeePermit_Set(&s_permit, 0, 5000);
    CHECK(s_permit.state == ZIGBEE_PERMIT_CLOSING, "closed early: the close is owed");
    CHECK(testSend(5000) == 0, "and told as 0");
    CHECK(testSend(70000) == -1 && s_permit.state == ZIGBEE_PERMIT_CLOSED, "nothing after");

    ZigbeePermit_Set(&s_permit, 30, 80000);
    ZigbeePermit_Set(&s_permit, 0, 80000);
    ZigbeePermit_Set(&s_permit, 0, 80000);
    CHECK(testSend(80000) == 0, "opened and closed twice before a turn: the close still told");

    ZigbeePermit_Set(&s_permit, 30, 90000);
    CHECK(testSend(90000) == 30, "opened");
    ZigbeePermit_Set(&s_permit, 0, 91000);
    ZigbeePermit_Set(&s_permit, 20, 91000);
    CHECK(testSend(91000) == 20, "closed and opened again before a turn: the open is told, not the close");

    ZigbeePermit_Set(&s_permit, 10, 200000);
    CHECK(testSend(210000) == -1 && s_permit.state == ZIGBEE_PERMIT_CLOSED,
          "run out before its broadcast went: nothing told");
}

static void testWrap(void)
{
    ZigbeePermit_Init(&s_permit);
    ZigbeePermit_Set(&s_permit, 120, 0xFFFFF000u);
    CHECK(testSend(0xFFFFF000u) == 65, "opened just before the clock wraps");
    CHECK(testSend(0xFFFFF000u + 60000u) == 60, "told again across the wrap, for the 60 s left");
    CHECK(testSend(0xFFFFF000u + 120000u) == -1 && s_permit.state == ZIGBEE_PERMIT_CLOSED, "and run out across it");
}

int main(void)
{
    testOpenAndResend();
    testClose();
    testWrap();
    return Harness_Finish("zigbee_permit");
}
