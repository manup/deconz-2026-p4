/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_status.h"
#include "apsde.h"
#include "device_tag.h"

#define DEVICE_TAG_SLOT_SHIFT 9u
#define DEVICE_TAG_KIND_SHIFT 6u
#define DEVICE_TAG_KIND_MASK 7u

DC_STATIC_ASSERT(deviceTagKindsFit, DEVICE_TAG_CHANGE <= DEVICE_TAG_KIND_MASK);
DC_STATIC_ASSERT(deviceTagFieldsApart, (DEVICE_TAG_KIND_MASK << DEVICE_TAG_KIND_SHIFT) < (1u << DEVICE_TAG_SLOT_SHIFT) &&
                                           DEVICE_TAG_STEP_MASK < (1u << DEVICE_TAG_KIND_SHIFT));
DC_STATIC_ASSERT(deviceTagFitsOwnerTag, (DEVICE_TAG_DEVICE_MAX << DEVICE_TAG_SLOT_SHIFT) <= APSDE_OWNER_TAG_MASK);

uint32_t DeviceTag_Make(uint32_t index, DeviceTagKind kind, uint32_t step)
{
    return ((index + 1u) << DEVICE_TAG_SLOT_SHIFT) | (((uint32_t)kind & DEVICE_TAG_KIND_MASK) << DEVICE_TAG_KIND_SHIFT) |
           (step & DEVICE_TAG_STEP_MASK);
}

void DeviceTag_Split(uint32_t tag, DeviceTagParts *out)
{
    out->slot = (tag >> DEVICE_TAG_SLOT_SHIFT) & DEVICE_TAG_DEVICE_MAX;
    out->kind = (DeviceTagKind)((tag >> DEVICE_TAG_KIND_SHIFT) & DEVICE_TAG_KIND_MASK);
    out->step = tag & DEVICE_TAG_STEP_MASK;
}

int DeviceTag_IsStep(uint32_t tag, uint32_t step)
{
    return (tag & DEVICE_TAG_STEP_MASK) == (step & DEVICE_TAG_STEP_MASK);
}
