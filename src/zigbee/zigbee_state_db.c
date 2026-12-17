/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "zigbee_state_db.h"

DC_STATIC_ASSERT(net_state_key_octets, ZIGBEE_KEY_OCTETS == SECURITY_KEY_OCTETS);

/* prototype 3's schema */
static const char s_schema[] =
    "CREATE TABLE IF NOT EXISTS net_network (net INTEGER, name TEXT, value INTEGER, data BLOB, PRIMARY KEY(net, name));"
    "CREATE TABLE IF NOT EXISTS net_key (net INTEGER, idx INTEGER, seq INTEGER, counter INTEGER, present INTEGER,"
    " key BLOB, PRIMARY KEY(net, idx));"
    "CREATE TABLE IF NOT EXISTS net_window (net INTEGER, idx INTEGER, sender INTEGER, seq INTEGER, counter INTEGER,"
    " PRIMARY KEY(net, idx));"
    "CREATE TABLE IF NOT EXISTS net_keypair (net INTEGER, idx INTEGER, ieee INTEGER, short INTEGER,"
    " short_known INTEGER, attributes INTEGER, type INTEGER, counter INTEGER, features INTEGER, present INTEGER,"
    " key BLOB, PRIMARY KEY(net, idx));"
    "CREATE TABLE IF NOT EXISTS net_child (net INTEGER, idx INTEGER, ieee INTEGER, nwk INTEGER, config INTEGER,"
    " timeout INTEGER, PRIMARY KEY(net, idx));";

/* The scalars of net_network, by the names prototype 3 gave them, and the most each
   field holds; the link-key seed is the row "seed", its value in data. */
typedef enum ZigbeeScalar
{
    ZIGBEE_SCALAR_CHANNEL,
    ZIGBEE_SCALAR_VERSION,
    ZIGBEE_SCALAR_IEEE,
    ZIGBEE_SCALAR_DEVICE_TYPE,
    ZIGBEE_SCALAR_TC_IEEE,
    ZIGBEE_SCALAR_PAN,
    ZIGBEE_SCALAR_EXT_PAN,
    ZIGBEE_SCALAR_NWK,
    ZIGBEE_SCALAR_NWK_UPDATE_ID,
    ZIGBEE_SCALAR_PARENT_INFORMATION,
    ZIGBEE_SCALAR_PARENT_SHORT,
    ZIGBEE_SCALAR_PARENT_IEEE,
    ZIGBEE_SCALAR_STACK_PROFILE,
    ZIGBEE_SCALAR_SECURITY_LEVEL,
    ZIGBEE_SCALAR_ACTIVE_KEY_SEQ,
    ZIGBEE_SCALAR_AUTHENTICATED,
    ZIGBEE_SCALAR_ALL_FRESH,
    ZIGBEE_SCALAR_NWK_SEQ,
    ZIGBEE_SCALAR_ROUTING_SEQ,
    ZIGBEE_SCALAR_MAC_DSN,
    ZIGBEE_SCALAR_APS_COUNTER,
    ZIGBEE_SCALAR_COUNT
} ZigbeeScalar;

#define ZIGBEE_U8 0xFF
#define ZIGBEE_U16 0xFFFF
#define ZIGBEE_U32 0xFFFFFFFF
#define ZIGBEE_U64 0 /* any value */

typedef struct ZigbeeScalarSpec
{
    const char *name;
    uint64_t max;
} ZigbeeScalarSpec;

static const ZigbeeScalarSpec s_scalars[ZIGBEE_SCALAR_COUNT] = {
    { "channel", ZIGBEE_U32 },
    { "version", ZIGBEE_U32 },
    { "ieee", ZIGBEE_U64 },
    { "device_type", ZIGBEE_U32 },
    { "tc_ieee", ZIGBEE_U64 },
    { "pan", ZIGBEE_U16 },
    { "ext_pan", ZIGBEE_U64 },
    { "nwk", ZIGBEE_U16 },
    { "nwk_update_id", ZIGBEE_U32 },
    { "parent_information", ZIGBEE_U32 },
    { "parent_short", ZIGBEE_U16 },
    { "parent_ieee", ZIGBEE_U64 },
    { "stack_profile", ZIGBEE_U32 },
    { "security_level", ZIGBEE_U32 },
    { "active_key_seq", ZIGBEE_U8 },
    { "authenticated", ZIGBEE_U8 },
    { "all_fresh", ZIGBEE_U8 },
    { "nwk_seq", ZIGBEE_U32 },
    { "routing_seq", ZIGBEE_U32 },
    { "mac_dsn", ZIGBEE_U32 },
    { "aps_counter", ZIGBEE_U32 }
};

static uint64_t zigbeeScalarGet(const ZigbeeSaved *saved, ZigbeeScalar scalar)
{
    const Zb_State *s = &saved->state;

    switch (scalar)
    {
    case ZIGBEE_SCALAR_CHANNEL:
        return saved->channel;

    case ZIGBEE_SCALAR_VERSION:
        return s->version;

    case ZIGBEE_SCALAR_IEEE:
        return s->ownIeee;

    case ZIGBEE_SCALAR_DEVICE_TYPE:
        return s->deviceType;

    case ZIGBEE_SCALAR_TC_IEEE:
        return s->trustCenterIeee;

    case ZIGBEE_SCALAR_PAN:
        return s->panId;

    case ZIGBEE_SCALAR_EXT_PAN:
        return s->extendedPanId;

    case ZIGBEE_SCALAR_NWK:
        return s->networkAddress;

    case ZIGBEE_SCALAR_NWK_UPDATE_ID:
        return s->nwkUpdateId;

    case ZIGBEE_SCALAR_PARENT_INFORMATION:
        return s->parentInformation;

    case ZIGBEE_SCALAR_PARENT_SHORT:
        return s->parentShort;

    case ZIGBEE_SCALAR_PARENT_IEEE:
        return s->parentIeee;

    case ZIGBEE_SCALAR_STACK_PROFILE:
        return s->stackProfile;

    case ZIGBEE_SCALAR_SECURITY_LEVEL:
        return s->nwkSecurityLevel;

    case ZIGBEE_SCALAR_ACTIVE_KEY_SEQ:
        return s->nwkActiveKeySeqNumber;

    case ZIGBEE_SCALAR_AUTHENTICATED:
        return (uint64_t)s->authenticated;

    case ZIGBEE_SCALAR_ALL_FRESH:
        return (uint64_t)s->nwkAllFresh;

    case ZIGBEE_SCALAR_NWK_SEQ:
        return s->nwkSequenceNumber;

    case ZIGBEE_SCALAR_ROUTING_SEQ:
        return s->nwkRoutingSequenceNumber;

    case ZIGBEE_SCALAR_MAC_DSN:
        return s->macDsn;

    default:
        return s->apsCounter;
    }
}

static void zigbeeScalarSet(ZigbeeSaved *saved, ZigbeeScalar scalar, uint64_t value)
{
    Zb_State *s = &saved->state;

    switch (scalar)
    {
    case ZIGBEE_SCALAR_CHANNEL:
        saved->channel = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_VERSION:
        s->version = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_IEEE:
        s->ownIeee = value;
        break;

    case ZIGBEE_SCALAR_DEVICE_TYPE:
        s->deviceType = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_TC_IEEE:
        s->trustCenterIeee = value;
        break;

    case ZIGBEE_SCALAR_PAN:
        s->panId = (uint16_t)value;
        break;

    case ZIGBEE_SCALAR_EXT_PAN:
        s->extendedPanId = value;
        break;

    case ZIGBEE_SCALAR_NWK:
        s->networkAddress = (uint16_t)value;
        break;

    case ZIGBEE_SCALAR_NWK_UPDATE_ID:
        s->nwkUpdateId = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_PARENT_INFORMATION:
        s->parentInformation = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_PARENT_SHORT:
        s->parentShort = (uint16_t)value;
        break;

    case ZIGBEE_SCALAR_PARENT_IEEE:
        s->parentIeee = value;
        break;

    case ZIGBEE_SCALAR_STACK_PROFILE:
        s->stackProfile = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_SECURITY_LEVEL:
        s->nwkSecurityLevel = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_ACTIVE_KEY_SEQ:
        s->nwkActiveKeySeqNumber = (uint8_t)value;
        break;

    case ZIGBEE_SCALAR_AUTHENTICATED:
        s->authenticated = (int)value;
        break;

    case ZIGBEE_SCALAR_ALL_FRESH:
        s->nwkAllFresh = (int)value;
        break;

    case ZIGBEE_SCALAR_NWK_SEQ:
        s->nwkSequenceNumber = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_ROUTING_SEQ:
        s->nwkRoutingSequenceNumber = (uint32_t)value;
        break;

    case ZIGBEE_SCALAR_MAC_DSN:
        s->macDsn = (uint32_t)value;
        break;

    default:
        s->apsCounter = (uint32_t)value;
        break;
    }
}

/* 1 when an integer read from a column fits a field of max (ZIGBEE_U64 any). */
static int zigbeeFits(int64_t value, uint64_t max)
{
    if (max == ZIGBEE_U64)
        return 1;

    return value >= 0 && (uint64_t)value <= max;
}

/* Runs statement once with its bindings, and resets it for the next. */
static DcStatus zigbeeStepDone(SqlStatement *statement)
{
    SqlStep step;

    step = Sql_Step(statement);
    Sql_Reset(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* Prepares sql, binds net to ?1, and runs it once: the deletes. */
static DcStatus zigbeeExecForNet(SqlDb *db, const char *sql, uint32_t net)
{
    SqlStatement *statement;
    DcStatus status;

    if (Sql_Prepare(db, sql, &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindInt64(statement, 1, net);
    status = zigbeeStepDone(statement);
    Sql_Finalize(statement);
    return status;
}

static DcStatus zigbeeWriteScalars(SqlDb *db, uint32_t net, const ZigbeeSaved *saved)
{
    SqlStatement *statement;
    DcStatus status = DC_OK;
    uint32_t i;

    if (Sql_Prepare(db, "INSERT INTO net_network (net, name, value, data) VALUES (?1, ?2, ?3, ?4)", &statement) != DC_OK)
        return DC_ERR_IO;

    for (i = 0; i < ZIGBEE_SCALAR_COUNT && status == DC_OK; i++)
    {
        Sql_BindInt64(statement, 1, net);
        Sql_BindText(statement, 2, s_scalars[i].name);
        Sql_BindInt64(statement, 3, (int64_t)zigbeeScalarGet(saved, (ZigbeeScalar)i));
        status = zigbeeStepDone(statement);
    }

    if (status == DC_OK)
    {
        Sql_BindInt64(statement, 1, net);
        Sql_BindText(statement, 2, "seed");
        Sql_BindInt64(statement, 3, 0);
        Sql_BindBlob(statement, 4, saved->linkKeySeed, ZIGBEE_KEY_OCTETS);
        status = zigbeeStepDone(statement);
    }

    Sql_Finalize(statement);
    return status;
}

static DcStatus zigbeeWriteKeys(SqlDb *db, uint32_t net, const Zb_State *s)
{
    SqlStatement *statement;
    DcStatus status = DC_OK;
    uint32_t i;

    if (Sql_Prepare(db, "INSERT INTO net_key (net, idx, seq, counter, present, key) VALUES (?1, ?2, ?3, ?4, ?5, ?6)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    for (i = 0; i < s->keyCount && status == DC_OK; i++)
    {
        Sql_BindInt64(statement, 1, net);
        Sql_BindInt64(statement, 2, i);
        Sql_BindInt64(statement, 3, s->keys[i].keySeqNumber);
        Sql_BindInt64(statement, 4, s->keys[i].outgoingFrameCounter);
        Sql_BindInt64(statement, 5, s->keys[i].keyPresent);
        Sql_BindBlob(statement, 6, s->keys[i].key, ZIGBEE_KEY_OCTETS);
        status = zigbeeStepDone(statement);
    }

    Sql_Finalize(statement);
    return status;
}

static DcStatus zigbeeWriteWindows(SqlDb *db, uint32_t net, const Zb_State *s)
{
    SqlStatement *statement;
    DcStatus status = DC_OK;
    uint32_t i;

    if (Sql_Prepare(db, "INSERT INTO net_window (net, idx, sender, seq, counter) VALUES (?1, ?2, ?3, ?4, ?5)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    for (i = 0; i < s->windowCount && status == DC_OK; i++)
    {
        Sql_BindInt64(statement, 1, net);
        Sql_BindInt64(statement, 2, i);
        Sql_BindInt64(statement, 3, (int64_t)s->windows[i].senderIeee);
        Sql_BindInt64(statement, 4, s->windows[i].keySeqNumber);
        Sql_BindInt64(statement, 5, s->windows[i].frameCounter);
        status = zigbeeStepDone(statement);
    }

    Sql_Finalize(statement);
    return status;
}

static DcStatus zigbeeWritePairs(SqlDb *db, uint32_t net, const Zb_State *s)
{
    const Zb_StatePair *pair;
    SqlStatement *statement;
    DcStatus status = DC_OK;
    uint32_t i;

    if (Sql_Prepare(db, "INSERT INTO net_keypair (net, idx, ieee, short, short_known, attributes, type, counter,"
                        " features, present, key) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    for (i = 0; i < s->pairCount && status == DC_OK; i++)
    {
        pair = &s->pairs[i];
        Sql_BindInt64(statement, 1, net);
        Sql_BindInt64(statement, 2, i);
        Sql_BindInt64(statement, 3, (int64_t)pair->deviceIeee);
        Sql_BindInt64(statement, 4, pair->shortAddress);
        Sql_BindInt64(statement, 5, pair->shortKnown);
        Sql_BindInt64(statement, 6, pair->keyAttributes);
        Sql_BindInt64(statement, 7, pair->linkKeyType);
        Sql_BindInt64(statement, 8, pair->outgoingFrameCounter);
        Sql_BindInt64(statement, 9, pair->featuresCapabilities);
        Sql_BindInt64(statement, 10, pair->keyPresent);
        Sql_BindBlob(statement, 11, pair->linkKey, ZIGBEE_KEY_OCTETS);
        status = zigbeeStepDone(statement);
    }

    Sql_Finalize(statement);
    return status;
}

static DcStatus zigbeeWriteChildren(SqlDb *db, uint32_t net, const Zb_State *s)
{
    SqlStatement *statement;
    DcStatus status = DC_OK;
    uint32_t i;

    if (Sql_Prepare(db, "INSERT INTO net_child (net, idx, ieee, nwk, config, timeout) VALUES (?1, ?2, ?3, ?4, ?5, ?6)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    for (i = 0; i < s->childCount && status == DC_OK; i++)
    {
        Sql_BindInt64(statement, 1, net);
        Sql_BindInt64(statement, 2, i);
        Sql_BindInt64(statement, 3, (int64_t)s->children[i].extendedAddress);
        Sql_BindInt64(statement, 4, s->children[i].networkAddress);
        Sql_BindInt64(statement, 5, s->children[i].endDeviceConfiguration);
        Sql_BindInt64(statement, 6, s->children[i].deviceTimeout);
        status = zigbeeStepDone(statement);
    }

    Sql_Finalize(statement);
    return status;
}

DcStatus ZigbeeStateDb_Write(SqlDb *db, uint32_t net, const ZigbeeSaved *saved)
{
    static const char *const deletes[] = {
        "DELETE FROM net_network WHERE net = ?1",
        "DELETE FROM net_key WHERE net = ?1",
        "DELETE FROM net_window WHERE net = ?1",
        "DELETE FROM net_keypair WHERE net = ?1",
        "DELETE FROM net_child WHERE net = ?1"
    };
    DcStatus status;
    uint32_t i;

    if (saved->state.keyCount > SECURITY_KEY_SET_MAX || saved->state.windowCount > SECURITY_INCOMING_MAX ||
        saved->state.pairCount > SECURITY_KEYPAIR_MAX || saved->state.childCount > NWK_NEIGHBOR_MAX)
        return DC_ERR_INVALID;

    status = Sql_Exec(db, s_schema);

    for (i = 0; i < sizeof(deletes) / sizeof(deletes[0]) && status == DC_OK; i++)
        status = zigbeeExecForNet(db, deletes[i], net);

    if (status == DC_OK)
        status = zigbeeWriteScalars(db, net, saved);

    if (status == DC_OK)
        status = zigbeeWriteKeys(db, net, &saved->state);

    if (status == DC_OK)
        status = zigbeeWriteWindows(db, net, &saved->state);

    if (status == DC_OK)
        status = zigbeeWritePairs(db, net, &saved->state);

    if (status == DC_OK)
        status = zigbeeWriteChildren(db, net, &saved->state);

    return status;
}

/* ---- reading: every row is checked before it is taken */

/* Prepares sql with net bound to ?1; DC_ERR_NOT_FOUND when the table does not exist. */
static DcStatus zigbeePrepareForNet(SqlDb *db, const char *sql, uint32_t net, SqlStatement **statement)
{
    if (Sql_Prepare(db, sql, statement) != DC_OK)
        return DC_ERR_NOT_FOUND;

    Sql_BindInt64(*statement, 1, net);
    return DC_OK;
}

static int zigbeeScalarByName(SqlStatement *statement, ZigbeeScalar *scalar)
{
    uint32_t i;

    for (i = 0; i < ZIGBEE_SCALAR_COUNT; i++)
    {
        if (Sql_ColumnIsText(statement, 0, s_scalars[i].name))
        {
            *scalar = (ZigbeeScalar)i;
            return 1;
        }
    }

    return 0;
}

static DcStatus zigbeeReadScalars(SqlDb *db, uint32_t net, ZigbeeSaved *saved)
{
    SqlStatement *statement;
    ZigbeeScalar scalar;
    DcStatus status = DC_OK;
    uint32_t found = 0;
    int hasSeed = 0;
    int64_t value;

    if (zigbeePrepareForNet(db, "SELECT name, value, data FROM net_network WHERE net = ?1", net, &statement) != DC_OK)
        return DC_ERR_NOT_FOUND;

    while (status == DC_OK && Sql_Step(statement) == SQL_STEP_ROW)
    {
        if (Sql_ColumnIsText(statement, 0, "seed"))
        {
            hasSeed = 1;

            if (Sql_ColumnBlob(statement, 2, saved->linkKeySeed, ZIGBEE_KEY_OCTETS) != ZIGBEE_KEY_OCTETS)
                status = DC_ERR_INVALID;
        }
        else if (zigbeeScalarByName(statement, &scalar))
        {
            value = Sql_ColumnInt64(statement, 1);
            found++;

            if (zigbeeFits(value, s_scalars[scalar].max))
                zigbeeScalarSet(saved, scalar, (uint64_t)value);
            else
                status = DC_ERR_INVALID;
        }
    }

    Sql_Finalize(statement);

    if (status != DC_OK)
        return status;

    if (found == 0 && !hasSeed)
        return DC_ERR_NOT_FOUND;

    if (found != ZIGBEE_SCALAR_COUNT || !hasSeed)
        return DC_ERR_INVALID;

    return DC_OK;
}

static DcStatus zigbeeReadKeys(SqlDb *db, uint32_t net, Zb_State *s)
{
    SqlStatement *statement;
    Zb_StateKey *key;
    DcStatus status = DC_OK;

    if (zigbeePrepareForNet(db, "SELECT seq, counter, present, key FROM net_key WHERE net = ?1 ORDER BY idx", net,
                         &statement) != DC_OK)
        return DC_ERR_INVALID;

    while (status == DC_OK && Sql_Step(statement) == SQL_STEP_ROW)
    {
        if (s->keyCount == SECURITY_KEY_SET_MAX)
        {
            status = DC_ERR_INVALID;
            break;
        }

        key = &s->keys[s->keyCount];
        s->keyCount++;

        if (!zigbeeFits(Sql_ColumnInt64(statement, 0), ZIGBEE_U8) || !zigbeeFits(Sql_ColumnInt64(statement, 1), ZIGBEE_U32) ||
            !zigbeeFits(Sql_ColumnInt64(statement, 2), 1) ||
            Sql_ColumnBlob(statement, 3, key->key, ZIGBEE_KEY_OCTETS) != ZIGBEE_KEY_OCTETS)
        {
            status = DC_ERR_INVALID;
            break;
        }

        key->keySeqNumber = (uint8_t)Sql_ColumnInt64(statement, 0);
        key->outgoingFrameCounter = (uint32_t)Sql_ColumnInt64(statement, 1);
        key->keyPresent = (int)Sql_ColumnInt64(statement, 2);
    }

    Sql_Finalize(statement);
    return status;
}

static DcStatus zigbeeReadWindows(SqlDb *db, uint32_t net, Zb_State *s)
{
    SqlStatement *statement;
    Zb_StateWindow *window;
    DcStatus status = DC_OK;

    if (zigbeePrepareForNet(db, "SELECT sender, seq, counter FROM net_window WHERE net = ?1 ORDER BY idx", net,
                         &statement) != DC_OK)
        return DC_ERR_INVALID;

    while (status == DC_OK && Sql_Step(statement) == SQL_STEP_ROW)
    {
        if (s->windowCount == SECURITY_INCOMING_MAX || !zigbeeFits(Sql_ColumnInt64(statement, 1), ZIGBEE_U8) ||
            !zigbeeFits(Sql_ColumnInt64(statement, 2), ZIGBEE_U32))
        {
            status = DC_ERR_INVALID;
            break;
        }

        window = &s->windows[s->windowCount];
        s->windowCount++;
        window->senderIeee = (uint64_t)Sql_ColumnInt64(statement, 0);
        window->keySeqNumber = (uint8_t)Sql_ColumnInt64(statement, 1);
        window->frameCounter = (uint32_t)Sql_ColumnInt64(statement, 2);
    }

    Sql_Finalize(statement);
    return status;
}

/* 1 when the columns of a net_keypair row from 1 on fit their fields */
static int zigbeePairFits(SqlStatement *statement)
{
    return zigbeeFits(Sql_ColumnInt64(statement, 1), ZIGBEE_U16) && zigbeeFits(Sql_ColumnInt64(statement, 2), 1) &&
           zigbeeFits(Sql_ColumnInt64(statement, 3), ZIGBEE_U32) && zigbeeFits(Sql_ColumnInt64(statement, 4), ZIGBEE_U32) &&
           zigbeeFits(Sql_ColumnInt64(statement, 5), ZIGBEE_U32) && zigbeeFits(Sql_ColumnInt64(statement, 6), ZIGBEE_U8) &&
           zigbeeFits(Sql_ColumnInt64(statement, 7), 1);
}

static DcStatus zigbeeReadPairs(SqlDb *db, uint32_t net, Zb_State *s)
{
    SqlStatement *statement;
    Zb_StatePair *pair;
    DcStatus status = DC_OK;

    if (zigbeePrepareForNet(db, "SELECT ieee, short, short_known, attributes, type, counter, features, present, key"
                             " FROM net_keypair WHERE net = ?1 ORDER BY idx", net, &statement) != DC_OK)
        return DC_ERR_INVALID;

    while (status == DC_OK && Sql_Step(statement) == SQL_STEP_ROW)
    {
        if (s->pairCount == SECURITY_KEYPAIR_MAX || !zigbeePairFits(statement))
        {
            status = DC_ERR_INVALID;
            break;
        }

        pair = &s->pairs[s->pairCount];
        s->pairCount++;

        if (Sql_ColumnBlob(statement, 8, pair->linkKey, ZIGBEE_KEY_OCTETS) != ZIGBEE_KEY_OCTETS)
        {
            status = DC_ERR_INVALID;
            break;
        }

        pair->deviceIeee = (uint64_t)Sql_ColumnInt64(statement, 0);
        pair->shortAddress = (uint16_t)Sql_ColumnInt64(statement, 1);
        pair->shortKnown = (int)Sql_ColumnInt64(statement, 2);
        pair->keyAttributes = (uint32_t)Sql_ColumnInt64(statement, 3);
        pair->linkKeyType = (uint32_t)Sql_ColumnInt64(statement, 4);
        pair->outgoingFrameCounter = (uint32_t)Sql_ColumnInt64(statement, 5);
        pair->featuresCapabilities = (uint8_t)Sql_ColumnInt64(statement, 6);
        pair->keyPresent = (int)Sql_ColumnInt64(statement, 7);
    }

    Sql_Finalize(statement);
    return status;
}

static DcStatus zigbeeReadChildren(SqlDb *db, uint32_t net, Zb_State *s)
{
    SqlStatement *statement;
    Zb_StateChild *child;
    DcStatus status = DC_OK;

    if (zigbeePrepareForNet(db, "SELECT ieee, nwk, config, timeout FROM net_child WHERE net = ?1 ORDER BY idx", net,
                         &statement) != DC_OK)
        return DC_ERR_INVALID;

    while (status == DC_OK && Sql_Step(statement) == SQL_STEP_ROW)
    {
        if (s->childCount == NWK_NEIGHBOR_MAX || !zigbeeFits(Sql_ColumnInt64(statement, 1), ZIGBEE_U16) ||
            !zigbeeFits(Sql_ColumnInt64(statement, 2), ZIGBEE_U32) || !zigbeeFits(Sql_ColumnInt64(statement, 3), ZIGBEE_U32))
        {
            status = DC_ERR_INVALID;
            break;
        }

        child = &s->children[s->childCount];
        s->childCount++;
        child->extendedAddress = (uint64_t)Sql_ColumnInt64(statement, 0);
        child->networkAddress = (uint16_t)Sql_ColumnInt64(statement, 1);
        child->endDeviceConfiguration = (uint32_t)Sql_ColumnInt64(statement, 2);
        child->deviceTimeout = (uint32_t)Sql_ColumnInt64(statement, 3);
    }

    Sql_Finalize(statement);
    return status;
}

DcStatus ZigbeeStateDb_Read(SqlDb *db, uint32_t net, ZigbeeSaved *saved)
{
    DcStatus status;

    Dc_memset(saved, 0, sizeof(*saved));
    status = zigbeeReadScalars(db, net, saved);

    if (status == DC_OK)
        status = zigbeeReadKeys(db, net, &saved->state);

    if (status == DC_OK)
        status = zigbeeReadWindows(db, net, &saved->state);

    if (status == DC_OK)
        status = zigbeeReadPairs(db, net, &saved->state);

    if (status == DC_OK)
        status = zigbeeReadChildren(db, net, &saved->state);

    /* a version 1 state names no channel of its own: the configuration's is the one kept */
    if (status == DC_OK && saved->state.version >= 2)
        saved->state.channel = saved->channel;

    if (status != DC_OK)
        Dc_memset(saved, 0, sizeof(*saved));

    return status;
}
