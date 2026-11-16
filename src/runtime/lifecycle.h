/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef LIFECYCLE_H
#define LIFECYCLE_H

/* What the supervisor and every component say to each other (docs/plan.md A9).

   Starting and stopping can take long (a database to load, a stick to bring up),
   longer than the actor service's response tracking allows a request (400 ms), so
   both directions are notifications and the deadline is the supervisor's timer.
   A component answers each LIFECYCLE_M_START with STARTED or FAILED and each
   LIFECYCLE_M_STOP with STOPPED. One that fails while running reports FAILED, and
   the supervisor stops everything.

   A command carries a tag, the supervisor's step, and the answer carries it back,
   so a late answer to an earlier command is told apart from the one awaited. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"

/* notify, supervisor to component: u16 tag */
#define LIFECYCLE_M_START   AM_MESSAGE_ID_COMMON_NOTIFY(1)
#define LIFECYCLE_M_STOP    AM_MESSAGE_ID_COMMON_NOTIFY(2)
/* notify, component to supervisor: u16 tag of the command answered, u8 state */
#define LIFECYCLE_M_STATE   AM_MESSAGE_ID_COMMON_NOTIFY(3)

typedef enum LifecycleState
{
    LIFECYCLE_STARTED = 1,
    LIFECYCLE_FAILED = 2,
    LIFECYCLE_STOPPED = 3
} LifecycleState;

/* The tag of a LIFECYCLE_M_START or LIFECYCLE_M_STOP; DC_ERR_INVALID when msg carries none. */
DcStatus Lifecycle_ReadCommand(struct am_message *msg, uint16_t *tag);
/* A component's report to the supervisor, answering the command that carried tag. */
DcStatus Lifecycle_Report(am_actor_id component, uint16_t tag, LifecycleState state);

#endif /* LIFECYCLE_H */
