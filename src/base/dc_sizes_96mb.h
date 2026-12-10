/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_SIZES_96MB_H
#define DC_SIZES_96MB_H

#define DC_SIZES_DEVICES 512
#define DC_SIZES_GROUPS 256
#define DC_SIZES_SCENES 256
#define DC_SIZES_RULES 2000
#define DC_SIZES_RULE_TEXT_BYTES (768u * 1024u)
#define DC_SIZES_SCHEDULES 500
#define DC_SIZES_SCHEDULE_TEXT_BYTES (128u * 1024u)
#define DC_SIZES_RESOURCELINKS 1000
#define DC_SIZES_VIRTUAL_SENSORS 64
#define DC_SIZES_ALARM_DEVICES 64
#define DC_SIZES_API_KEYS 256
#define DC_SIZES_CORE_QUEUE 128

#define DC_SIZES_DDF_ARENA_BYTES (8u * 1024 * 1024)
#define DC_SIZES_SQL_HEAP_BYTES (8 * 1024 * 1024)
#define DC_SIZES_RUNTIME_BYTES (2 * 1024 * 1024)
#define DC_SIZES_HTTP_STORE_BYTES (6u * 1024 * 1024)
#define DC_SIZES_ATOM_SLOTS 65536
#define DC_SIZES_ATOM_POOL_BYTES (1024 * 1024)

#endif /* DC_SIZES_96MB_H */
