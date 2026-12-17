/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The saved-state reader over any rows, as a damaged or foreign zll.db holds them:
   values of any size and sign, blobs of any length, more rows than the stack holds,
   scalars missing or doubled.

   Held: a refused read leaves the state empty; an accepted one is within the stack's
   bounds, and writes back and reads again to the same bytes. */

#include "dc_mem.h"
#include "fuzz.h"
#include "zigbee_state_db.h"

#define FUZZ_NET 0
#define FUZZ_NET_AGAIN 9

static const char *const s_names[] = {
    "channel", "version", "ieee", "device_type", "tc_ieee", "pan", "ext_pan", "nwk", "nwk_update_id",
    "parent_information", "parent_short", "parent_ieee", "stack_profile", "security_level", "active_key_seq",
    "authenticated", "all_fresh", "nwk_seq", "routing_seq", "mac_dsn", "aps_counter", "seed", "unknown"
};

static SqlDb *s_db;
static ZigbeeSaved s_first;
static ZigbeeSaved s_second;

/* A column value: 0 or 1 mostly, which every field takes, so that whole states fit;
   16 bits, which some do not, at times; and any 64-bit one, sign and all, rarely. */
static int64_t fuzzValue(FuzzInput *in)
{
    uint8_t kind = Fuzz_Byte(in);
    uint64_t value = 0;
    uint32_t i;

    if (kind < 236)
        return Fuzz_Byte(in) & 1;

    if (kind < 252)
        return Fuzz_Byte(in) | ((uint32_t)Fuzz_Byte(in) << 8);

    for (i = 0; i < 8; i++)
        value = (value << 8) | Fuzz_Byte(in);

    return (int64_t)value;
}

static void fuzzBindBlob(SqlStatement *statement, uint32_t index, FuzzInput *in)
{
    uint8_t blob[24];
    uint32_t len;
    uint32_t i;

    /* mostly the 16 octets a key has; none, or any length up to the buffer's, at times */
    switch (Fuzz_Byte(in) % 8)
    {
    case 0:
        len = 0;
        break;

    case 1:
        len = Fuzz_Byte(in) % sizeof(blob);
        break;

    default:
        len = ZIGBEE_KEY_OCTETS;
        break;
    }

    for (i = 0; i < len; i++)
        blob[i] = Fuzz_Byte(in);

    Sql_BindBlob(statement, index, blob, len);
}

/* Up to limit + a few rows of a table with columns integer columns and, when hasKey,
   a blob last. */
static void fuzzRows(const char *sql, uint32_t columns, int hasKey, uint32_t limit, FuzzInput *in)
{
    SqlStatement *statement;
    uint32_t count;
    uint32_t row;
    uint32_t i;

    if (Sql_Prepare(s_db, sql, &statement) != DC_OK)
        return;

    count = Fuzz_Byte(in) % (limit + 4);

    for (row = 0; row < count && !Fuzz_AtEnd(in); row++)
    {
        Sql_BindInt64(statement, 1, FUZZ_NET);
        Sql_BindInt64(statement, 2, row);

        for (i = 0; i < columns; i++)
            Sql_BindInt64(statement, 3 + i, fuzzValue(in));

        if (hasKey)
            fuzzBindBlob(statement, 3 + columns, in);

        Sql_Step(statement);
        Sql_Reset(statement);
    }

    Sql_Finalize(statement);
}

static void fuzzScalars(FuzzInput *in)
{
    SqlStatement *statement;
    uint32_t i;

    if (Sql_Prepare(s_db, "INSERT OR REPLACE INTO net_network (net, name, value, data) VALUES (?1, ?2, ?3, ?4)",
                    &statement) != DC_OK)
        return;

    for (i = 0; i < sizeof(s_names) / sizeof(s_names[0]); i++)
    {
        /* each name once at most, and missing at times */
        if (Fuzz_Byte(in) % 64 == 0)
            continue;

        Sql_BindInt64(statement, 1, FUZZ_NET);
        Sql_BindText(statement, 2, s_names[i]);
        Sql_BindInt64(statement, 3, fuzzValue(in));
        fuzzBindBlob(statement, 4, in);
        Sql_Step(statement);
        Sql_Reset(statement);
    }

    Sql_Finalize(statement);
}

static void fuzzRequireEmpty(const ZigbeeSaved *saved)
{
    static const ZigbeeSaved empty;

    FUZZ_REQUIRE(Dc_memcmp(saved, &empty, sizeof(empty)) == 0);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ZigbeeSaved written;
    FuzzInput in;
    DcStatus status;

    if (!s_db)
    {
        FUZZ_REQUIRE(Sql_Init() == DC_OK && Sql_Open(":memory:", &s_db) == DC_OK);
        Dc_memset(&written, 0, sizeof(written));
        FUZZ_REQUIRE(ZigbeeStateDb_Write(s_db, FUZZ_NET, &written) == DC_OK);
    }

    Sql_Exec(s_db, "DELETE FROM net_network; DELETE FROM net_key; DELETE FROM net_window;"
                   " DELETE FROM net_keypair; DELETE FROM net_child");
    Fuzz_Begin(&in, data, size);
    fuzzScalars(&in);
    fuzzRows("INSERT OR REPLACE INTO net_key VALUES (?1, ?2, ?3, ?4, ?5, ?6)", 3, 1, SECURITY_KEY_SET_MAX, &in);
    fuzzRows("INSERT OR REPLACE INTO net_window VALUES (?1, ?2, ?3, ?4, ?5)", 3, 0, 8, &in);
    fuzzRows("INSERT OR REPLACE INTO net_keypair VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)", 8, 1, 8, &in);
    fuzzRows("INSERT OR REPLACE INTO net_child VALUES (?1, ?2, ?3, ?4, ?5, ?6)", 4, 0, 8, &in);

    status = ZigbeeStateDb_Read(s_db, FUZZ_NET, &s_first);

    if (status != DC_OK)
    {
        fuzzRequireEmpty(&s_first);
        return 0;
    }

    FUZZ_REQUIRE(s_first.state.keyCount <= SECURITY_KEY_SET_MAX);
    FUZZ_REQUIRE(s_first.state.windowCount <= SECURITY_INCOMING_MAX);
    FUZZ_REQUIRE(s_first.state.pairCount <= SECURITY_KEYPAIR_MAX);
    FUZZ_REQUIRE(s_first.state.childCount <= NWK_NEIGHBOR_MAX);

    FUZZ_REQUIRE(ZigbeeStateDb_Write(s_db, FUZZ_NET_AGAIN, &s_first) == DC_OK);
    FUZZ_REQUIRE(ZigbeeStateDb_Read(s_db, FUZZ_NET_AGAIN, &s_second) == DC_OK);
    FUZZ_REQUIRE(Dc_memcmp(&s_first, &s_second, sizeof(s_first)) == 0);
    return 0;
}
