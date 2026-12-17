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

#include <stdint.h>
#include "core_db_sync.h"
#include "dc_log.h"
#include "device.h"
#include "zcl_server.h"

/* The model's counts of refused text, each new count logged once. */
typedef struct CoreLogRefusalsLogged
{
    uint32_t stringsRefused;
    uint32_t groupsOverlong;
    uint32_t groupsRefused;
} CoreLogRefusalsLogged;

/* The line an event makes, without writing it; 0 for an event that makes none. */
int CoreLogLine_ModelEvent(DcLogLine *line, const Devices *devices, const ModelEvent *event);
int CoreLogLine_DeviceEvent(DcLogLine *line, const Devices *devices, const DeviceEvent *event);
/* 0 for a DDF compiled whole. */
int CoreLogLine_DdfTried(DcLogLine *line, const DdfLoad *load, uint32_t entry);

void CoreLog_ModelEvent(const Devices *devices, const ModelEvent *event);
void CoreLog_DeviceEvent(const Devices *devices, const DeviceEvent *event);
void CoreLog_DdfTried(const DdfLoad *load, uint32_t entry);
void CoreLog_DefaultResponse(const ZclServerEvent *event);
void CoreLog_Coordinator(const Model *model);
void CoreLog_DbLoaded(const CoreDbSyncLoadReport *report);
void CoreLog_LoadRefused(void);
void CoreLog_SaveFailed(CoreDbSyncRowKind kind, DcStatus status);
void CoreLog_SavedAgain(void);
void CoreLog_SaveRefusedAtStop(void);
void CoreLog_ForgetLinkKeyNotSent(void);
void CoreLog_TimerRefused(void);
void CoreLog_AlarmPanel(uint8_t panel);
void CoreLog_AlarmRefused(AlarmRefusal refusal);
void CoreLog_KeypadArmRefused(uint8_t armNotification);
void CoreLog_Refusals(const Model *model, CoreLogRefusalsLogged *logged);
void CoreLog_DeviceDeleted(const ModelDevice *device);
void CoreLog_NodeDeleted(uint64_t ieee);
void CoreLog_PermitJoin(uint8_t seconds);
void CoreLog_Stopped(const Model *model);

#endif /* CORE_LOG_H */
