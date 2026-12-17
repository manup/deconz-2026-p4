/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEVICE_TAG_H
#define DEVICE_TAG_H

/* The owner's tag a machine of the device layer gives its request, under
   APSDE_OWNER_DEVICE_MACHINE, so the confirm finds its device and its machine at once: the
   device's slot (its index + 1) in bits 9 to 24, the machine that asked in bits 6 to 8,
   the low 6 bits of its step below them, so a confirm of an older step is told apart.
   Pure. */

#include <stdint.h>

#define DEVICE_TAG_STEP_MASK 0x3fu
#define DEVICE_TAG_DEVICE_MAX 0xffffu        /* the slots the tag holds */

typedef enum DeviceTagKind
{
    DEVICE_TAG_INTERVIEW = 0,
    DEVICE_TAG_BIND = 1,
    DEVICE_TAG_READ = 2,
    DEVICE_TAG_CHANGE = 3                    /* a request's state change: its writes and its reads */
} DeviceTagKind;

typedef struct DeviceTagParts
{
    uint32_t slot;                          /* the device's index + 1; 0 for none */
    DeviceTagKind kind;
    uint32_t step;                          /* its low 6 bits */
} DeviceTagParts;

/* A machine's request of the device at index, at step. */
uint32_t DeviceTag_Make(uint32_t index, DeviceTagKind kind, uint32_t step);

void DeviceTag_Split(uint32_t tag, DeviceTagParts *out);

/* 1 when tag is of the step's request. */
int DeviceTag_IsStep(uint32_t tag, uint32_t step);

#endif /* DEVICE_TAG_H */
