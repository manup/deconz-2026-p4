/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_tag: every machine's tag of every slot, kind and step read back as
   made, and every answer's; every 16-bit tag read and made again the same; the layout
   legacy's confirms were matched by in model.c before, octet for octet. */

#include "harness.h"
#include "model_tag.h"

static void testMachines(void)
{
    ModelTagParts parts;
    uint32_t wrong = 0;
    uint32_t device;
    uint32_t kind;
    uint32_t step;
    uint16_t tag;

    for (device = 0; device < MODEL_TAG_DEVICE_MAX; device++)
    {
        for (kind = MODEL_TAG_INTERVIEW; kind <= MODEL_TAG_CHANGE; kind++)
        {
            for (step = 0; step < 300; step++)
            {
                tag = ModelTag_Make(device, (ModelTagKind)kind, step);
                ModelTag_Read(tag, &parts);

                if (parts.isAnswer || parts.slot != device + 1u || parts.kind != (ModelTagKind)kind ||
                    parts.step != (step & MODEL_TAG_STEP_MASK) || !ModelTag_IsStep(tag, step) ||
                    ModelTag_IsStep(tag, step + 1u))
                    wrong++;
            }
        }
    }

    CHECK(wrong == 0, "a machine's tag reads back its slot, kind and step, the step's low 7 bits");
    CHECK(ModelTag_Make(0, MODEL_TAG_INTERVIEW, 0) == 0x0200 && ModelTag_Make(2, MODEL_TAG_READ, 5) == 0x0705 &&
              ModelTag_Make(63, MODEL_TAG_CHANGE, 0x85) == 0x8185,
          "the layout as before: slot << 9, kind << 7, step");
}

static void testAnswers(void)
{
    ModelTagParts parts;
    uint32_t wrong = 0;
    uint32_t device;

    for (device = 0; device < MODEL_TAG_DEVICE_MAX; device++)
    {
        ModelTag_Read(ModelTag_Answer(device), &parts);

        if (!parts.isAnswer || parts.slot != device + 1u)
            wrong++;
    }

    CHECK(wrong == 0, "an answer's tag reads back as an answer to its device");
    CHECK(ModelTag_Answer(5) == 0xfe05, "the layout as before: 0x7f << 9, the device's index");
    ModelTag_Read(0x0042, &parts);
    CHECK(!parts.isAnswer && parts.slot == 0, "a tag of no slot: no device");
}

static void testEveryTag(void)
{
    ModelTagParts parts;
    uint32_t wrong = 0;
    uint32_t tag;
    uint16_t again;

    for (tag = 0; tag <= 0xffffu; tag++)
    {
        ModelTag_Read((uint16_t)tag, &parts);

        if (parts.isAnswer)
        {
            /* the bits between the slot and the device's index are none of an answer's */
            again = ModelTag_Answer(parts.slot - 1u);

            if (((uint32_t)again | (tag & 0x0180u)) != tag)
                wrong++;
        }
        else if (parts.slot > 0 && ModelTag_Make(parts.slot - 1u, parts.kind, parts.step) != tag)
            wrong++;
    }

    CHECK(wrong == 0, "any 16-bit tag read and made again is the same");
}

int main(void)
{
    testMachines();
    testAnswers();
    testEveryTag();
    return Harness_Finish("unit.model_tag");
}
