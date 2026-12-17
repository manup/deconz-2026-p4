/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef TIMER_H
#define TIMER_H

/* The timer actor: timeouts as messages, so no state machine polls a clock.

   An actor arms a one-shot timer with TIMER_M_START and gets TIMER_M_EXPIRED when
   it runs out. A timer is keyed by its owner and the id the owner picked; starting
   it again re-arms it, and stopping a timer that already expired is harmless.
   An owner that stops or re-arms a timer may still find one TIMER_M_EXPIRED of the
   old arming in its queue, so it tells them apart by the id: a state machine puts
   its step counter into the id.

   The actor has its own queue and thread, which looks at the clock every
   TIMER_TICK_MS, as u_threads has no timed wait. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"

#define TIMER_TICK_MS 10
#define TIMER_QUEUE_CAPACITY 64

/* request  tag u16, timerId u32, timeoutMs u32 */
#define TIMER_M_START       AM_MESSAGE_ID_SPECIFIC_REQUEST(1)
/* response tag u16, status u8: AM_RESPONSE_STATUS_OK, or _FAIL when the table is full; timerId u32 */
#define TIMER_M_START_RSP   AM_MESSAGE_ID_SPECIFIC_RESPONSE(1)
/* notify   timerId u32 */
#define TIMER_M_STOP        AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)
/* notify   timerId u32, to the owner */
#define TIMER_M_EXPIRED     AM_MESSAGE_ID_SPECIFIC_NOTIFY(3)

/* Creates the timer queue, registers the actor and starts its thread. */
DcStatus Timer_Init(void);

/* Senders' helpers: TIMER_M_START (its tag the timer id's low 16 bits) and TIMER_M_STOP. */
DcStatus Timer_Start(am_actor_id owner, uint32_t timerId, uint32_t timeoutMs);
DcStatus Timer_Stop(am_actor_id owner, uint32_t timerId);

/* Reads a TIMER_M_EXPIRED; 0 when msg is not one. */
int Timer_IsExpired(struct am_message *msg, uint32_t *timerId);
/* Reads a TIMER_M_START_RSP; 1 and the timer's id when the start was refused. */
int Timer_IsStartRefused(struct am_message *msg, uint32_t *timerId);

#endif /* TIMER_H */
