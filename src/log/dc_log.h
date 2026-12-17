/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_LOG_H
#define DC_LOG_H

/* The process log.

   Any thread writes a line; it is copied into the ring under a short lock and the
   writer thread puts it on the console. A caller never waits for the console, and
   a line that finds the ring full is dropped and counted; the writer reports the
   count. Lines are built with U_SStream into a DcLogLine on the caller's stack, so
   formatting holds no lock.

   One instance per process, by nature of a log: DcLog_Init before the first line,
   DcLog_Shutdown after the last. */

#include <stdint.h>
#include "u_sstream.h"
#include "dc_status.h"
#include "dc_log_ring.h"

typedef enum DcLogLevel
{
    DC_LOG_LEVEL_ERROR = 0,
    DC_LOG_LEVEL_WARN = 1,
    DC_LOG_LEVEL_INFO = 2,
    DC_LOG_LEVEL_DEBUG = 3
} DcLogLevel;

/* One per module that logs; the writer prints its name (dc_log.c). */
typedef enum DcLogComponent
{
    DC_LOG_COMP_APP = 0,
    DC_LOG_COMP_RT = 1,
    DC_LOG_COMP_TIMER = 2,
    DC_LOG_COMP_ZIGBEE = 3,
    DC_LOG_COMP_STORE = 4,
    DC_LOG_COMP_CORE = 5,
    DC_LOG_COMP_HTTP = 6,
    DC_LOG_COMP_REST = 7,
    DC_LOG_COMP_ZCL_SERVER = 8,
    DC_LOG_COMP_COUNT
} DcLogComponent;

typedef struct DcLogLine
{
    DcLogLevel level;
    DcLogComponent component;
    U_SStream ss;
    char text[DC_LOG_TEXT_MAX];
} DcLogLine;

/* Lines up to threshold are kept; they wait in the ring until the writer starts. */
DcStatus DcLog_Init(DcLogLevel threshold);
DcStatus DcLog_StartWriter(void);
/* Stops the writer after it wrote every waiting line. */
void DcLog_Shutdown(void);

int DcLog_Enabled(DcLogLevel level);
void DcLog_Text(DcLogLevel level, DcLogComponent component, const char *text);

/* DcLog_LineBegin, then U_sstream_put_* on line->ss, then DcLog_LineEnd. */
void DcLog_LineBegin(DcLogLine *line, DcLogLevel level, DcLogComponent component);
void DcLog_LineEnd(DcLogLine *line);

#endif /* DC_LOG_H */
