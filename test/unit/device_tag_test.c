/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/device/device_tag: every machine's tag of every slot, kind and step read back as
   made, in its layout and within the owner's part of an APS tag; every slot's tags, with
   every step and kind, read and made again the same. */

#include "harness.h"
#include "apsde.h"
#include "device_tag.h"

static void testMachines(void)
{
    DeviceTagParts parts;
    uint32_t wrong = 0;
    uint32_t device;
    uint32_t kind;
    uint32_t step;
    uint32_t tag;

    for (device = 0; device < DEVICE_TAG_DEVICE_MAX; device++)
    {
        for (kind = DEVICE_TAG_INTERVIEW; kind <= DEVICE_TAG_CHANGE; kind++)
        {
            for (step = 0; step < 130; step++)
            {
                tag = DeviceTag_Make(device, (DeviceTagKind)kind, step);
                DeviceTag_Split(tag, &parts);

                if (parts.slot != device + 1u || (tag & ~APSDE_OWNER_TAG_MASK) != 0 || parts.kind != (DeviceTagKind)kind ||
                    parts.step != (step & DEVICE_TAG_STEP_MASK) || !DeviceTag_IsStep(tag, step) ||
                    DeviceTag_IsStep(tag, step + 1u))
                    wrong++;
            }
        }
    }

    CHECK(wrong == 0, "a machine's tag reads back its slot, kind and step, the step's low 6 bits");
    CHECK(DeviceTag_Make(0, DEVICE_TAG_INTERVIEW, 0) == 0x00000200u &&
              DeviceTag_Make(2, DEVICE_TAG_READ, 5) == 0x00000685u &&
              DeviceTag_Make(511, DEVICE_TAG_CHANGE, 0x85) == 0x000400c5u,
          "the layout: slot << 9, kind << 6 of four kinds, step");
}

static void testEverySlot(void)
{
    DeviceTagParts parts;
    uint32_t wrong = 0;
    uint32_t slot;
    uint32_t low;
    uint32_t tag;
    uint32_t again;

    for (slot = 1; slot <= DEVICE_TAG_DEVICE_MAX; slot++)
    {
        for (low = 0; low < (DEVICE_TAG_CHANGE + 1u) << 6; low++)
        {
            tag = slot << 9 | low;
            DeviceTag_Split(tag, &parts);
            again = DeviceTag_Make(parts.slot - 1u, parts.kind, parts.step);

            if (again != tag)
                wrong++;
        }
    }

    CHECK(wrong == 0, "every slot's tag of a kind and a step read and made again is the same");
}

int main(void)
{
    testMachines();
    testEverySlot();
    return Harness_Finish("unit.device_tag");
}
