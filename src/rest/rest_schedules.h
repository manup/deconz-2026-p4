/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_SCHEDULES_H
#define REST_SCHEDULES_H

/* /schedules' objects as legacy's rest_schedules.cpp writes them, from the schedules
   (schedule.h); each row against legacy's in docs/internal/http-parity.md. Pure. */

#include <stdint.h>
#include "json_write.h"
#include "rest_api.h"
#include "schedule.h"

/* GET /schedules/<id> as legacy's getScheduleAttributes: activation, autodelete, command,
   created when it has one, description, etag, localtime when it has one, name, starttime of a
   timer, status, time. 0 for no such schedule. */
int RestSchedules_Schedule(const Schedules *schedules, uint16_t id, JsonWrite *out);

/* GET /schedules: each schedule by its id, a QMap's order of the ids' text; {} for none. */
void RestSchedules_List(const Schedules *schedules, JsonWrite *out);

/* POST /schedules' refusal as legacy's errorToMap names it: invalid JSON (2), a command or time
   missing (5), a bad command or time (7); p4's list full, which legacy has not, 502. */
void RestSchedules_MakeError(const ScheduleFault *fault, RestAnswer *answer);

/* PUT /schedules/<id>'s answer as legacy's setScheduleAttributes writes it: each key's success
   at /schedules/<id>/<key>, its value as given, or its error (7), 400 with one; a time refused
   last, at /schedules; 503 when the schedule had no room. */
void RestSchedules_SetAnswer(uint16_t id, const ScheduleSetResult *result, RestAnswer *answer);

#endif /* REST_SCHEDULES_H */
