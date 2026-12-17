/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_LOG_H
#define CORE_LOG_H

/* The core actor's log lines, one for each thing the layers report: a device found,
   interviewed, bound, an item changed, a request ended, what was kept. They hold no key. */

#include <stdint.h>
#include "dc_status.h"
#include "core_db_sync.h"
#include "device.h"
#include "zcl_server.h"

/* The model's refusals of text logged so far, so that each new count is logged once, and
   the DDFs whose compile was told. */
typedef struct CoreLogRefusals
{
    uint32_t names;
    uint32_t groupsOverlong;
    uint32_t groupsRefused;
    uint32_t ddfsLogged;            /* of the DDFs tried, those told */
} CoreLogRefusals;

void CoreLog_ModelEvent(const Devices *devices, const ModelEvent *event);
void CoreLog_DeviceEvent(const Devices *devices, const DeviceEvent *event);
void CoreLog_DefaultResponse(const ZclServerEvent *event);   /* a device's first of a status in the run */
void CoreLog_Coordinator(const Model *model);                /* binding rounds start once it is known */
void CoreLog_DbLoaded(const CoreDbLoadReport *report);
void CoreLog_LoadRefused(void);
void CoreLog_JobFailed(CoreDbSyncResult result);
void CoreLog_SaveRefusedAtStop(void);
void CoreLog_ForgetLinkKeyNotSent(void);
void CoreLog_TimerRefused(void);
void CoreLog_AlarmPanel(uint8_t panel);
void CoreLog_AlarmRefused(AlarmRefusal refusal);
void CoreLog_KeypadArmRefused(uint8_t armNotification);
void CoreLog_Refusals(const Model *model, CoreLogRefusals *logged);
/* Each DDF tried since: one refused, or compiled with a script or function it lacks. */
void CoreLog_Compiles(const DdfLoad *load, CoreLogRefusals *logged);
void CoreLog_Deleted(const ModelDevice *device, uint64_t ieee); /* device 0: known to the network alone */
void CoreLog_PermitJoin(uint8_t seconds);
void CoreLog_Stopped(const Model *model);                    /* the run's items kept, polls and Default Responses */

#endif /* CORE_LOG_H */
