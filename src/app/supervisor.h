/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef SUPERVISOR_H
#define SUPERVISOR_H

/* The supervisor actor: runs Sup (sup.h) over the lifecycle messages
   (lifecycle.h) and the timer's deadlines, and logs every step. It lives on the
   core queue. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"

#define SUPERVISOR_COMPONENT_MAX 16

/* notify, from the process to the supervisor: u16 tag, 0 */
#define SUPERVISOR_M_START  AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)
#define SUPERVISOR_M_STOP   AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)

typedef struct SupervisorComponent
{
    const char *name;
    am_actor_id actor;
    uint32_t startDeadlineMs;
    uint32_t stopDeadlineMs;
} SupervisorComponent;

/* Called on the core thread once every component stopped; hasFailed 1 when one
   failed to start, or failed while running. */
typedef void (*SupervisorDone)(int hasFailed);

/* components in startup order; the array must outlive the supervisor. The core
   queue must exist. */
DcStatus Supervisor_Init(const SupervisorComponent *components, uint32_t count, SupervisorDone onDone);

/* The process's commands; a stop is idempotent. */
DcStatus Supervisor_RequestStart(void);
DcStatus Supervisor_RequestStop(void);

#endif /* SUPERVISOR_H */
