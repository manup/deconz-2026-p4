/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_rest_id: deCONZ v2's light ids as its getFreeLightId gives them: a kept
   row's id and name by its uniqueid, the lowest id no row holds for a new light, a deleted row's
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
    CHECK(ModelRestIds_Load(&s_lights, TEST_PLUG, 0x01, 0, 0, 3, DC_STR("Kitchen")) == 1, "a row kept");
    CHECK(ModelRestIds_Load(&s_lights, TEST_PLUG, 0x01, 0, 0, 5, DC_STR("Again")) == 0,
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
    CHECK(ModelRestIds_IdOf(&s_lights, TEST_BULB, 0x01, 1, 0x0006) == 5 &&
              ModelRestIds_IdOf(&s_lights, TEST_BULB, 0x01, 0, 0) == 2 &&
              ModelRestIds_IdOf(&s_lights, TEST_BULB, 0x03, 0, 0) == 0,
          "ModelRestIds_IdOf: the id of a sub-device's uniqueid parts, with or without a cluster; 0 for none");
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

static int testAddress(const char *text, uint8_t kind, uint16_t id, const char *uniqueId, const char *item)
{
    ModelRestAddress named;

    return ModelRestId_ParseAddress(DcStr_Bounded(text, 80), &named) && named.kind == kind && named.id == id &&
           DcStr_EqualText(named.uniqueId, uniqueId) && DcStr_EqualText(named.item, item);
}

static void testAddresses(void)
{
    ModelRestAddress named;

    CHECK(testAddress("/sensors/12/state/buttonevent", MODEL_REST_KIND_SENSORS, 12, "", "state/buttonevent"),
          "a sensor's item by its id");
    CHECK(testAddress("/lights/3/state/on", MODEL_REST_KIND_LIGHTS, 3, "", "state/on"), "a light's");
    CHECK(testAddress("/groups/65520/state/any_on", MODEL_REST_KIND_GROUPS, 65520, "", "state/any_on"), "a group's");
    CHECK(testAddress("/sensors/00:15:8d:00:01:0f:fd:66-01-0402/state/temperature", MODEL_REST_KIND_SENSORS, 0,
                      "00:15:8d:00:01:0f:fd:66-01-0402", "state/temperature"),
          "a sensor by its uniqueid, as deCONZ v2's getSensorNodeForId takes one");
    CHECK(testAddress("/sensors/7", MODEL_REST_KIND_SENSORS, 7, "", ""), "an id alone: no item");
    CHECK(!ModelRestId_ParseAddress(DC_STR("/groups/kitchen/state/any_on"), &named), "a group only by its id");
    CHECK(!ModelRestId_ParseAddress(DC_STR("/sensors/0/state/on"), &named) &&
              !ModelRestId_ParseAddress(DC_STR("/sensors/65536/state/on"), &named) &&
              !ModelRestId_ParseAddress(DC_STR("/sensors/99999999999/state/on"), &named),
          "an id of 0 or beyond 0xffff: none");
    CHECK(!ModelRestId_ParseAddress(DC_STR("/sensors//state/on"), &named) &&
              !ModelRestId_ParseAddress(DC_STR("/config/localtime"), &named) &&
              !ModelRestId_ParseAddress(DC_STR("/schedules/1"), &named),
          "no id, or another resource: none");
}

/* an id read as deCONZ v2's paths name one */
static void testParse(void)
{
    uint16_t id = 9;

    CHECK(ModelRestId_Parse(DC_STR("7"), &id) && id == 7 && ModelRestId_Parse(DC_STR("65535"), &id) &&
              id == 65535 && ModelRestId_Parse(DC_STR("0"), &id) && id == 0,
          "an id's text read, 0 alone among them, deCONZ v2's All group and scene 0");
    id = 9;
    CHECK(!ModelRestId_Parse(DC_STR(""), &id) && !ModelRestId_Parse(DC_STR("07"), &id) &&
              !ModelRestId_Parse(DC_STR("65536"), &id) && !ModelRestId_Parse(DC_STR("123456"), &id) &&
              !ModelRestId_Parse(DC_STR("1a"), &id) && id == 9,
          "none, a leading zero, beyond 65535 or a letter: none, the id left");
}

int main(void)
{
    testParse();
    testKeptAndNew();
    testBounds();
    testSensorDraw();
    testAddresses();
    return Harness_Finish("model_rest_id");
}
