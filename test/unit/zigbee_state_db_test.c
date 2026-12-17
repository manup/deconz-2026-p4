/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/zigbee_state_db: a full state comes back byte for byte, networks keep apart,
   and rows that are not a state are refused whole. */

#include "dc_mem.h"
#include "harness.h"
#include "zigbee_state_db.h"

static ZigbeeSaved s_saved;
static ZigbeeSaved s_read;

/* A state with every table full and every field away from zero. */
static void testFill(ZigbeeSaved *saved)
{
    Zb_State *s = &saved->state;
    uint32_t i;

    Dc_memset(saved, 0, sizeof(*saved));
    saved->channel = 12;

    for (i = 0; i < ZIGBEE_KEY_OCTETS; i++)
        saved->linkKeySeed[i] = (uint8_t)(0x10 + i);

    s->version = ZB_STATE_VERSION;
    s->ownIeee = 0x00212EFFFF00C5FFu;
    s->trustCenterIeee = 0xF0D1B8BE240AD56Au;
    s->panId = 0x4237;
    s->extendedPanId = 0x00212EFFFF00C5FFu;
    s->channel = 12;
    s->nwkUpdateId = 3;
    s->stackProfile = 2;
    s->nwkSecurityLevel = 5;
    s->nwkActiveKeySeqNumber = 1;
    s->authenticated = 1;
    s->nwkAllFresh = 1;
    s->nwkSequenceNumber = 0xAB;
    s->nwkRoutingSequenceNumber = 0x1234;
    s->macDsn = 0x77;
    s->apsCounter = 0x42;
    s->keyCount = SECURITY_KEY_SET_MAX;
    s->windowCount = SECURITY_INCOMING_MAX;
    s->pairCount = SECURITY_KEYPAIR_MAX;
    s->childCount = NWK_NEIGHBOR_MAX;

    for (i = 0; i < s->keyCount; i++)
    {
        s->keys[i].keySeqNumber = (uint8_t)i;
        s->keys[i].outgoingFrameCounter = 0xFFFF0000u + i;
        s->keys[i].keyPresent = 1;
        Dc_memset(s->keys[i].key, (uint8_t)(0xA0 + i), ZIGBEE_KEY_OCTETS);
    }

    for (i = 0; i < s->windowCount; i++)
    {
        s->windows[i].senderIeee = 0x8000000000000000u + i;
        s->windows[i].keySeqNumber = (uint8_t)i;
        s->windows[i].frameCounter = 1000 + i;
    }

    for (i = 0; i < s->pairCount; i++)
    {
        s->pairs[i].deviceIeee = 0x00124B0000000000u + i;
        s->pairs[i].shortAddress = (uint16_t)(0x1000 + i);
        s->pairs[i].shortKnown = (int)(i & 1);
        s->pairs[i].keyAttributes = 2;
        s->pairs[i].linkKeyType = 1;
        s->pairs[i].outgoingFrameCounter = 50 + i;
        s->pairs[i].featuresCapabilities = 0x0F;
        s->pairs[i].keyPresent = 1;
        Dc_memset(s->pairs[i].linkKey, (uint8_t)i, ZIGBEE_KEY_OCTETS);
    }

    for (i = 0; i < s->childCount; i++)
    {
        s->children[i].extendedAddress = 0x0015BC0000000000u + i;
        s->children[i].networkAddress = (uint16_t)(0x2000 + i);
        s->children[i].endDeviceConfiguration = 0;
        s->children[i].deviceTimeout = 8;
    }
}

static void testRoundTrip(SqlDb *db)
{
    testFill(&s_saved);
    CHECK(ZigbeeStateDb_Read(db, 0, &s_read) == DC_ERR_NOT_FOUND, "an empty database holds no network");
    CHECK(ZigbeeStateDb_Write(db, 0, &s_saved) == DC_OK, "a state with every table full is written");
    CHECK(ZigbeeStateDb_Read(db, 0, &s_read) == DC_OK, "and read");
    CHECK(Dc_memcmp(&s_saved, &s_read, sizeof(s_saved)) == 0, "byte for byte, keys, counters and all");

    s_saved.state.pairCount = 3;
    s_saved.state.panId = 0x1111;
    CHECK(ZigbeeStateDb_Write(db, 0, &s_saved) == DC_OK, "a smaller state replaces it");
    ZigbeeStateDb_Read(db, 0, &s_read);
    CHECK(s_read.state.pairCount == 3 && s_read.state.panId == 0x1111, "leaving nothing of the old one");

    CHECK(ZigbeeStateDb_Read(db, 1, &s_read) == DC_ERR_NOT_FOUND, "network 1 is not network 0");
}

static void testVersionOne(SqlDb *db)
{
    testFill(&s_saved);
    s_saved.state.version = 1;
    s_saved.state.channel = 0;
    ZigbeeStateDb_Write(db, 2, &s_saved);
    ZigbeeStateDb_Read(db, 2, &s_read);
    CHECK(s_read.channel == 12 && s_read.state.channel == 0,
          "a version 1 state keeps the channel as configuration only, as prototype 3 did");
}

/* Writes network 3, spoils it with sql, and expects the read refused and empty. */
static void testRefused(SqlDb *db, const char *sql, const char *what)
{
    testFill(&s_saved);
    s_saved.state.pairCount = 4;
    ZigbeeStateDb_Write(db, 3, &s_saved);
    Sql_Exec(db, sql);
    CHECK(ZigbeeStateDb_Read(db, 3, &s_read) == DC_ERR_INVALID && s_read.state.version == 0, what);
}

static void testUntrusted(SqlDb *db)
{
    testRefused(db, "UPDATE net_network SET value = 70000 WHERE net = 3 AND name = 'pan'",
                "a value beyond its field is refused");
    testRefused(db, "UPDATE net_network SET value = -1 WHERE net = 3 AND name = 'version'",
                "a negative counter is refused");
    testRefused(db, "DELETE FROM net_network WHERE net = 3 AND name = 'aps_counter'",
                "a missing scalar is refused");
    testRefused(db, "DELETE FROM net_network WHERE net = 3 AND name = 'seed'",
                "a missing link-key seed is refused");
    testRefused(db, "UPDATE net_key SET key = x'0102' WHERE net = 3", "a key of the wrong length is refused");
    testRefused(db, "UPDATE net_keypair SET present = 2 WHERE net = 3", "a flag that is neither 0 nor 1 is refused");
    testRefused(db,
                "WITH RECURSIVE n(i) AS (SELECT 4 UNION ALL SELECT i + 1 FROM n WHERE i < 210)"
                " INSERT INTO net_keypair SELECT 3, i, i, 0, 0, 0, 0, 0, 0, 1, zeroblob(16) FROM n",
                "more key pairs than the stack holds (prototype 3 allowed 256) are refused");
    testRefused(db, "DROP TABLE net_child", "a missing table is refused");
}

int main(void)
{
    SqlDb *db;

    Sql_Init();
    Sql_Open(":memory:", &db);
    testRoundTrip(db);
    testVersionOne(db);
    testUntrusted(db);
    Sql_Close(db);
    return Harness_Finish("zigbee_state_db");
}
