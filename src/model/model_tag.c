/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_tag.h"

#define MODEL_TAG_SLOT_SHIFT 9u
#define MODEL_TAG_KIND_SHIFT 7u
#define MODEL_TAG_KIND_MASK 3u

/* the fields fill the 16 bits and no more; a slot below the answer's; a device's index
   of an answer in the step's 7 bits */
typedef char modelTagFits[1 - 2 * ((MODEL_TAG_ANSWER << MODEL_TAG_SLOT_SHIFT) > 0xffffu ||
                                   (MODEL_TAG_KIND_MASK << MODEL_TAG_KIND_SHIFT) >= (1u << MODEL_TAG_SLOT_SHIFT) ||
                                   MODEL_TAG_CHANGE > MODEL_TAG_KIND_MASK ||
                                   MODEL_TAG_DEVICE_MAX + 1u != MODEL_TAG_ANSWER ||
                                   MODEL_TAG_DEVICE_MAX - 1u > MODEL_TAG_STEP_MASK)];

uint16_t ModelTag_Make(uint32_t index, ModelTagKind kind, uint32_t step)
{
    return (uint16_t)(((index + 1u) << MODEL_TAG_SLOT_SHIFT) |
                      (((uint32_t)kind & MODEL_TAG_KIND_MASK) << MODEL_TAG_KIND_SHIFT) | (step & MODEL_TAG_STEP_MASK));
}

uint16_t ModelTag_Answer(uint32_t index)
{
    return (uint16_t)((MODEL_TAG_ANSWER << MODEL_TAG_SLOT_SHIFT) | (index & MODEL_TAG_STEP_MASK));
}

void ModelTag_Read(uint16_t tag, ModelTagParts *out)
{
    out->slot = (uint32_t)tag >> MODEL_TAG_SLOT_SHIFT;
    out->kind = (ModelTagKind)(((uint32_t)tag >> MODEL_TAG_KIND_SHIFT) & MODEL_TAG_KIND_MASK);
    out->step = (uint32_t)tag & MODEL_TAG_STEP_MASK;
    out->isAnswer = out->slot == MODEL_TAG_ANSWER;

    if (out->isAnswer)
    {
        out->slot = out->step + 1u;
        out->kind = MODEL_TAG_INTERVIEW;
        out->step = 0;
    }
}

int ModelTag_IsStep(uint16_t tag, uint32_t step)
{
    return ((uint32_t)tag & MODEL_TAG_STEP_MASK) == (step & MODEL_TAG_STEP_MASK);
}
