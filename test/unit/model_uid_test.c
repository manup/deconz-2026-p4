/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_uid: deCONZ v2's uniqueids written in its lower case, and read back, a
   mac in either case; and what is none: too short, too long, a digit that is no hex, a
   separator out of place. */

#include "harness.h"
#include "model_uid.h"
#include "dc_mem.h"

#define TEST_PLUG 0xF0D1B8BE240AD56Au

static void testWrite(void)
{
    char out[MODEL_UID_MAX];

    ModelUid_Mac(TEST_PLUG, out);
    CHECK(Dc_streq(out, "f0:d1:b8:be:24:0a:d5:6a"), "a mac in deCONZ v2's lower case");
    ModelUid_SubDevice(TEST_PLUG, 0x0b, 1, 0x0B04, out);
    CHECK(Dc_streq(out, "f0:d1:b8:be:24:0a:d5:6a-0b-0b04"), "a sub-device's, with its cluster");
    ModelUid_SubDevice(TEST_PLUG, 0x01, 0, 0, out);
    CHECK(Dc_streq(out, "f0:d1:b8:be:24:0a:d5:6a-01"), "and without");
    ModelUid_Group(TEST_PLUG, 0, out);
    CHECK(Dc_streq(out, "f0:d1:b8:be:24:0a:d5:6a"), "a group's first entry: the mac alone");
    ModelUid_Group(TEST_PLUG, 3, out);
    CHECK(Dc_streq(out, "f0:d1:b8:be:24:0a:d5:6a-3"), "a later one: the mac and -i");
    ModelUid_Group(TEST_PLUG, 12, out);
    CHECK(Dc_streq(out, "f0:d1:b8:be:24:0a:d5:6a-12"), "two digits past nine");
}

static void testRead(void)
{
    uint64_t ieee = 0;
    uint16_t cluster = 0;
    uint8_t endpoint = 0;
    int hasCluster = 0;

    CHECK(ModelUid_ParseMac("F0:D1:B8:BE:24:0A:D5:6A", &ieee) == DC_OK && ieee == TEST_PLUG, "a mac read in either case");
    CHECK(ModelUid_ParseMac("f0:d1:b8:be:24:0a:d5", &ieee) != DC_OK, "one too short is none");
    CHECK(ModelUid_ParseMac("f0:d1:b8:be:24:0a:d5:6a:", &ieee) != DC_OK, "nor one too long");
    CHECK(ModelUid_ParseMac("f0:d1:b8:be:24:0a:d5:6g", &ieee) != DC_OK, "nor one with a digit that is no hex");
    CHECK(ModelUid_ParseMac("f0-d1:b8:be:24:0a:d5:6a", &ieee) != DC_OK, "nor one with another separator");

    CHECK(ModelUid_DeviceOf(DC_STR("F0:D1:B8:BE:24:0A:D5:6A"), &ieee) == DC_OK && ieee == TEST_PLUG &&
              ModelUid_DeviceOf(DC_STR("f0:d1:b8:be:24:0a:d5:6a-01-0702"), &ieee) == DC_OK && ieee == TEST_PLUG,
          "the device a uniqueid names, as deCONZ v2 reads it: either case, a sub-device's its device");
    CHECK(ModelUid_DeviceOf(DC_STR("f0d1b8be240ad56a:::::::"), &ieee) == DC_OK && ieee == TEST_PLUG,
          "colons skipped wherever they are");
    CHECK(ModelUid_DeviceOf(DC_STR("f0d1b8be240ad56a"), &ieee) != DC_OK &&
              ModelUid_DeviceOf(DC_STR("f0:d1:b8:be:24:0a:d5:6g"), &ieee) != DC_OK &&
              ModelUid_DeviceOf(DC_STR("f0:d1:b8:be:24:0a:d5:-01-0702"), &ieee) != DC_OK,
          "none of fewer than 23 characters, nor of a digit that is no hex before the sixteenth");

    CHECK(ModelUid_ParseSubDevice("f0:d1:b8:be:24:0a:d5:6a-01-0702", &ieee, &endpoint, &hasCluster, &cluster) == DC_OK &&
          ieee == TEST_PLUG && endpoint == 0x01 && hasCluster && cluster == 0x0702, "a sub-device's, its cluster too");
    CHECK(ModelUid_ParseSubDevice("f0:d1:b8:be:24:0a:d5:6a-f2", &ieee, &endpoint, &hasCluster, &cluster) == DC_OK &&
          endpoint == 0xf2 && !hasCluster, "one without a cluster");
    CHECK(ModelUid_ParseSubDevice("f0:d1:b8:be:24:0a:d5:6a", &ieee, &endpoint, &hasCluster, &cluster) != DC_OK,
          "a mac alone is no sub-device's");
    CHECK(ModelUid_ParseSubDevice("f0:d1:b8:be:24:0a:d5:6a01-0702", &ieee, &endpoint, &hasCluster, &cluster) != DC_OK &&
          ModelUid_ParseSubDevice("f0:d1:b8:be:24:0a:d5:6a-01:0702", &ieee, &endpoint, &hasCluster, &cluster) != DC_OK,
          "nor one with a separator missing or out of place");
    CHECK(ModelUid_ParseSubDevice("f0:d1:b8:be:24:0a:d5:6a-01-07020", &ieee, &endpoint, &hasCluster, &cluster) != DC_OK &&
          ModelUid_ParseSubDevice("f0:d1:b8:be:24:0a:d5:6a-0x-0702", &ieee, &endpoint, &hasCluster, &cluster) != DC_OK,
          "nor one too long, or with an endpoint that is no hex");
}

int main(void)
{
    testWrite();
    testRead();
    return Harness_Finish("unit.model_uid");
}
