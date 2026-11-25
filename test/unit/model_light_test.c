/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_light: legacy's light ids as its getFreeLightId gives them: a kept row's
   id and name by its uniqueid, the lowest id no row holds for a new light, a deleted row's
   id never drawn again, a uniqueid kept twice the first, an id beyond the table counted
   and never drawn, the table full. */

#include "harness.h"
#include "model_light.h"
#include "dc_mem.h"

#define TEST_PLUG 0x00212EFFFF05A888u
#define TEST_BULB 0x000B57FFFE13053Fu

static ModelLights s_lights;

static void testKeptAndNew(void)
{
    const ModelLight *light;
    ModelLight *drawn;

    ModelLights_Init(&s_lights);
    ModelLights_Use(&s_lights, 1);      /* a deleted row's */
    CHECK(ModelLights_Keep(&s_lights, TEST_PLUG, 0x01, 0, 0, 3, DC_STR("Kitchen")) == 1, "a row kept");
    CHECK(ModelLights_Keep(&s_lights, TEST_PLUG, 0x01, 0, 0, 5, DC_STR("Again")) == 0,
          "a uniqueid kept twice: the first row");

    light = ModelLights_ById(&s_lights, 3);
    CHECK(light && light->ieee == TEST_PLUG && !light->isNew && Dc_streq(DC_TEXT_GET(light->name).text, "Kitchen"),
          "found by its id, with its row's name");

    drawn = ModelLights_Assign(&s_lights, TEST_PLUG, 0x01, 0, 0);
    CHECK(drawn && drawn->id == 3 && !drawn->isNew, "a light with a row keeps its id");

    drawn = ModelLights_Assign(&s_lights, TEST_BULB, 0x01, 0, 0);
    CHECK(drawn && drawn->id == 2 && drawn->isNew && DC_TEXT_GET(drawn->name).length == 0,
          "a new light: the lowest id no row holds, 1 a deleted row's");

    drawn = ModelLights_Assign(&s_lights, TEST_BULB, 0x02, 0, 0);
    CHECK(drawn && drawn->id == 4, "the next: 3 a row's");

    drawn = ModelLights_Assign(&s_lights, TEST_BULB, 0x01, 1, 0x0006);
    CHECK(drawn && drawn->id == 5, "a uniqueid with a cluster is another light");
    CHECK(ModelLights_Assign(&s_lights, TEST_BULB, 0x01, 0, 0)->id == 2, "asked again, the same");
    CHECK(!ModelLights_ById(&s_lights, 9), "an id no light has");
}

static void testBounds(void)
{
    uint32_t i;
    int isAll = 1;

    ModelLights_Init(&s_lights);
    ModelLights_Use(&s_lights, MODEL_LIGHT_ID_MAX);
    ModelLights_Use(&s_lights, 0xffff);
    CHECK(s_lights.beyond == 2, "a row's id beyond the table is counted");

    for (i = 0; i < MODEL_LIGHT_MAX; i++)
    {
        if (!ModelLights_Assign(&s_lights, TEST_BULB + i, 0x01, 0, 0))
            isAll = 0;
    }

    CHECK(isAll && s_lights.count == MODEL_LIGHT_MAX, "as many lights as the table holds");
    CHECK(!ModelLights_Assign(&s_lights, TEST_PLUG, 0x01, 0, 0) && s_lights.dropped == 1, "one more is counted");
}

int main(void)
{
    testKeptAndNew();
    testBounds();
    return Harness_Finish("model_light");
}
