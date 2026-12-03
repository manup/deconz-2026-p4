/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_PERMIT_H
#define NET_PERMIT_H

/* When the routers are told to permit joining, as deCONZ v2 tells them: a
   Mgmt_Permit_Joining_req broadcast as joining opens, again every NET_PERMIT_RESEND_MS while
   it stays open, each for the seconds left but at most NET_PERMIT_BROADCAST_MAX_S, and one of
   0 when it is closed before its time. So a router that missed a broadcast, or joined since,
   opens at the next, and one that missed the close shuts when its last broadcast runs out.
   Joining that runs out is told nothing: every router's own timer ends with it.

   Pure: the caller asks what is due at its time, sends it, and says it was sent.

     CLOSED --set n--> OPEN --set 0--> CLOSING --sent--> CLOSED
                        |  --run out-------------------> CLOSED */

#include <stdint.h>

#define NET_PERMIT_SECONDS_MAX 254u           /* 255 is a permit with no end */
#define NET_PERMIT_RESEND_MS 60000u
#define NET_PERMIT_BROADCAST_MAX_S (NET_PERMIT_RESEND_MS / 1000u + 5u)

typedef enum NetPermitState
{
    NET_PERMIT_CLOSED = 0,
    NET_PERMIT_OPEN,
    NET_PERMIT_CLOSING          /* closed before its time, the close not yet broadcast */
} NetPermitState;

typedef struct NetPermit
{
    NetPermitState state;
    int isDue;                  /* open, and a broadcast owed */
    uint32_t untilMs;
    uint32_t sentMs;
    uint8_t sequence;           /* the ZDP sequence number of the next broadcast */
} NetPermit;

void NetPermit_Init(NetPermit *permit);
/* Joining open for seconds from nowMs, 1 to NET_PERMIT_SECONDS_MAX; 0 closes it. */
void NetPermit_Set(NetPermit *permit, uint8_t seconds, uint32_t nowMs);
/* 1 when a broadcast is due at nowMs, its PermitDuration in seconds and its sequence number;
   a permit run out by nowMs is closed first. */
int NetPermit_Due(NetPermit *permit, uint32_t nowMs, uint8_t *seconds, uint8_t *sequence);
void NetPermit_Sent(NetPermit *permit, uint32_t nowMs);

#endif /* NET_PERMIT_H */
