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
#include "device_tag.h"

#define DEVICE_TAG_SLOT_SHIFT 16u
#define DEVICE_TAG_KIND_SHIFT 6u
#define DEVICE_TAG_KIND_MASK 7u
#define DEVICE_TAG_INDEX_MASK 0xffffu

DC_STATIC_ASSERT(deviceTagKindsFit, DEVICE_TAG_NEIGHBORS <= DEVICE_TAG_KIND_MASK);
DC_STATIC_ASSERT(deviceTagFieldsApart, (DEVICE_TAG_KIND_MASK << DEVICE_TAG_KIND_SHIFT) < (1u << DEVICE_TAG_SLOT_SHIFT) &&
                                           DEVICE_TAG_STEP_MASK < (1u << DEVICE_TAG_KIND_SHIFT));
DC_STATIC_ASSERT(deviceTagAnswerAboveSlots, DEVICE_TAG_DEVICE_MAX + 1u == DEVICE_TAG_ANSWER &&
                                                DEVICE_TAG_DEVICE_MAX - 1u <= DEVICE_TAG_INDEX_MASK);

uint32_t DeviceTag_Make(uint32_t index, DeviceTagKind kind, uint32_t step)
{
    return ((index + 1u) << DEVICE_TAG_SLOT_SHIFT) | (((uint32_t)kind & DEVICE_TAG_KIND_MASK) << DEVICE_TAG_KIND_SHIFT) |
           (step & DEVICE_TAG_STEP_MASK);
}

uint32_t DeviceTag_Answer(uint32_t index)
{
    return (DEVICE_TAG_ANSWER << DEVICE_TAG_SLOT_SHIFT) | (index & DEVICE_TAG_INDEX_MASK);
}

void DeviceTag_Read(uint32_t tag, DeviceTagParts *out)
{
    out->slot = tag >> DEVICE_TAG_SLOT_SHIFT;
    out->kind = (DeviceTagKind)((tag >> DEVICE_TAG_KIND_SHIFT) & DEVICE_TAG_KIND_MASK);
    out->step = tag & DEVICE_TAG_STEP_MASK;
    out->isAnswer = out->slot == DEVICE_TAG_ANSWER;

    if (out->isAnswer)
    {
        out->slot = (tag & DEVICE_TAG_INDEX_MASK) + 1u;
        out->kind = DEVICE_TAG_INTERVIEW;
        out->step = 0;
    }
}

int DeviceTag_IsStep(uint32_t tag, uint32_t step)
{
    return (tag & DEVICE_TAG_STEP_MASK) == (step & DEVICE_TAG_STEP_MASK);
}
