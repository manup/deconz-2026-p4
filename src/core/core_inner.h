/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_INNER_H
#define CORE_INNER_H

#include "core.h"

int64_t Core_WallS(const Core *core);

/* The model, the device layer, zcl_server, groups, schedules, rules and alarm system 1 made, each
   with its sink into the core. */
void CoreEvents_Init(Core *core, DcAtoms *atoms);

void CoreWrite_Init(Core *core);

#endif /* CORE_INNER_H */
