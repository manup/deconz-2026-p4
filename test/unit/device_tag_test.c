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
#include "device_tag.h"

static void testMachines(void)
{
    DeviceTagParts parts;
    uint32_t wrong = 0;
    uint32_t device;
    uint32_t kind;
    uint32_t step;
    uint16_t tag;

    for (device = 0; device < DEVICE_TAG_DEVICE_MAX; device++)
    {
        for (kind = DEVICE_TAG_INTERVIEW; kind <= DEVICE_TAG_CHANGE; kind++)
        {
            for (step = 0; step < 300; step++)
            {
                tag = DeviceTag_Make(device, (DeviceTagKind)kind, step);
                DeviceTag_Read(tag, &parts);

                if (parts.isAnswer || parts.slot != device + 1u || parts.kind != (DeviceTagKind)kind ||
                    parts.step != (step & DEVICE_TAG_STEP_MASK) || !DeviceTag_IsStep(tag, step) ||
                    DeviceTag_IsStep(tag, step + 1u))
                    wrong++;
            }
        }
    }

    CHECK(wrong == 0, "a machine's tag reads back its slot, kind and step, the step's low 7 bits");
    CHECK(DeviceTag_Make(0, DEVICE_TAG_INTERVIEW, 0) == 0x0200 && DeviceTag_Make(2, DEVICE_TAG_READ, 5) == 0x0705 &&
              DeviceTag_Make(63, DEVICE_TAG_CHANGE, 0x85) == 0x8185,
          "the layout as before: slot << 9, kind << 7, step");
}

static void testAnswers(void)
{
    DeviceTagParts parts;
    uint32_t wrong = 0;
    uint32_t device;

    for (device = 0; device < DEVICE_TAG_DEVICE_MAX; device++)
    {
        DeviceTag_Read(DeviceTag_Answer(device), &parts);

        if (!parts.isAnswer || parts.slot != device + 1u)
            wrong++;
    }

    CHECK(wrong == 0, "an answer's tag reads back as an answer to its device");
    CHECK(DeviceTag_Answer(5) == 0xfe05, "the layout as before: 0x7f << 9, the device's index");
    DeviceTag_Read(0x0042, &parts);
    CHECK(!parts.isAnswer && parts.slot == 0, "a tag of no slot: no device");
}

static void testEveryTag(void)
{
    DeviceTagParts parts;
    uint32_t wrong = 0;
    uint32_t tag;
    uint16_t again;

    for (tag = 0; tag <= 0xffffu; tag++)
    {
        DeviceTag_Read((uint16_t)tag, &parts);

        if (parts.isAnswer)
        {
            /* the bits between the slot and the device's index are none of an answer's */
            again = DeviceTag_Answer(parts.slot - 1u);

            if (((uint32_t)again | (tag & 0x0180u)) != tag)
                wrong++;
        }
        else if (parts.slot > 0 && DeviceTag_Make(parts.slot - 1u, parts.kind, parts.step) != tag)
            wrong++;
    }

    CHECK(wrong == 0, "any 16-bit tag read and made again is the same");
}

int main(void)
{
    testMachines();
    testAnswers();
    testEveryTag();
    return Harness_Finish("unit.device_tag");
}
