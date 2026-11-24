/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HARNESS_DEVICE_H
#define HARNESS_DEVICE_H

/* The device's own resource for a suite whose generic items are its own: the built-in
   item files it names that generic lacks, then the built-in resource file
   (DdfItems_LoadDevice), so a matchexpr reads the device as the program's does. */

#include "arena.h"
#include "ddf_compile.h"

DcStatus Harness_DeviceResource(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax);

#endif /* HARNESS_DEVICE_H */
