/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_SIZES_H
#define DC_SIZES_H

/* The sizes of one memory configuration, named by the system's RAM it is built for. */

#if !defined(DC_SYSTEM_RAM_MB)
#error "DC_SYSTEM_RAM_MB is not set"
#elif DC_SYSTEM_RAM_MB == 64
#include "dc_sizes_64mb.h"
#else
#error "DC_SYSTEM_RAM_MB names no memory configuration"
#endif

#define DC_SIZES_RESOURCES (DC_SIZES_DEVICES * 4)
#define DC_SIZES_ITEMS (DC_SIZES_DEVICES * 32)

#endif /* DC_SIZES_H */
