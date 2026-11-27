/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_rest_id: legacy's light ids as its getFreeLightId gives them: a kept row's
   id and name by its uniqueid, the lowest id no row holds for a new light, a deleted row's
   id never drawn again, a uniqueid kept twice the first, an id beyond the table counted
   and never drawn, the table full; its sensor ids as getFreeSensorId gives them, from the
   largest held below 1000 upwards. */

#include "harness.h"
#include "model_rest_id.h"
#include "dc_mem.h"

#define TEST_PLUG 0x00212EFFFF05A888u
#define TEST_BULB 0x000B57FFFE13053Fu

static ModelRestIds s_lights;

static void testKeptAndNew(void)
{
    const ModelRestId *light;
    ModelRestId *drawn;

    ModelRestIds_Init(&s_lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Use(&s_lights, 1);      /* a deleted row's */
    CHECK(ModelRestIds_Keep(&s_lights, TEST_PLUG, 0x01, 0, 0, 3, DC_STR("Kitchen")) == 1, "a row kept");
    CHECK(ModelRestIds_Keep(&s_lights, TEST_PLUG, 0x01, 0, 0, 5, DC_STR("Again")) == 0,
          "a uniqueid kept twice: the first row");

    light = ModelRestIds_ById(&s_lights, 3);
    CHECK(light && light->ieee == TEST_PLUG && !light->isNew && Dc_streq(DC_TEXT_GET(light->name).text, "Kitchen"),
          "found by its id, with its row's name");

    drawn = ModelRestIds_Assign(&s_lights, TEST_PLUG, 0x01, 0, 0);
    CHECK(drawn && drawn->id == 3 && !drawn->isNew, "a light with a row keeps its id");

    drawn = ModelRestIds_Assign(&s_lights, TEST_BULB, 0x01, 0, 0);
    CHECK(drawn && drawn->id == 2 && drawn->isNew && DC_TEXT_GET(drawn->name).length == 0,
          "a new light: the lowest id no row holds, 1 a deleted row's");

    drawn = ModelRestIds_Assign(&s_lights, TEST_BULB, 0x02, 0, 0);
    CHECK(drawn && drawn->id == 4, "the next: 3 a row's");

    drawn = ModelRestIds_Assign(&s_lights, TEST_BULB, 0x01, 1, 0x0006);
    CHECK(drawn && drawn->id == 5, "a uniqueid with a cluster is another light");
    CHECK(ModelRestIds_Assign(&s_lights, TEST_BULB, 0x01, 0, 0)->id == 2, "asked again, the same");
    CHECK(!ModelRestIds_ById(&s_lights, 9), "an id no light has");
}

static void testBounds(void)
{
    uint32_t i;
    int isAll = 1;

    ModelRestIds_Init(&s_lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Use(&s_lights, MODEL_REST_ID_LIMIT);
    ModelRestIds_Use(&s_lights, 0xffff);
    CHECK(s_lights.beyond == 2, "a row's id beyond the table is counted");

    for (i = 0; i < MODEL_REST_ID_MAX; i++)
    {
        if (!ModelRestIds_Assign(&s_lights, TEST_BULB + i, 0x01, 0, 0))
            isAll = 0;
    }

    CHECK(isAll && s_lights.count == MODEL_REST_ID_MAX, "as many lights as the table holds");
    CHECK(!ModelRestIds_Assign(&s_lights, TEST_PLUG, 0x01, 0, 0) && s_lights.dropped == 1, "one more is counted");
}

static void testSensorDraw(void)
{
    ModelRestIds_Init(&s_lights, MODEL_REST_ID_AFTER_LARGEST);
    CHECK(ModelRestIds_Assign(&s_lights, TEST_PLUG, 0x01, 1, 0x0402)->id == 1, "the first sensor: 1");
    CHECK(ModelRestIds_Assign(&s_lights, TEST_PLUG, 0x01, 1, 0x0405)->id == 2, "the next: 2");

    ModelRestIds_Init(&s_lights, MODEL_REST_ID_AFTER_LARGEST);
    ModelRestIds_Use(&s_lights, 3);
    ModelRestIds_Use(&s_lights, 7);
    ModelRestIds_Use(&s_lights, 1000);  /* the old Daylight sensor's */
    CHECK(ModelRestIds_Assign(&s_lights, TEST_PLUG, 0x01, 1, 0x0402)->id == 8,
          "after the largest below 1000, the gaps below never filled");
    CHECK(ModelRestIds_Assign(&s_lights, TEST_BULB, 0x01, 1, 0x0402)->id == 9, "and on upwards");
}

int main(void)
{
    testKeptAndNew();
    testBounds();
    testSensorDraw();
    return Harness_Finish("model_rest_id");
}
