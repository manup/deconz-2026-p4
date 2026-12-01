/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_keep.h"
#include "model_keep_inner.h"
#include "dc_mem.h"
#include "zcl_spec.h"
#include "u_sstream_ex.h"

#define MODEL_KEEP_MAC_LEN (MODEL_UID_MAC_MAX - 1)
#define MODEL_KEEP_BLOB_MAX 160             /* a simple descriptor of ZDP_CODEC_CLUSTER_MAX clusters each way */

/* legacy's database.cpp, as it creates them; the stored schema of a zll.db it made */
static const char s_schema[] =
    "CREATE TABLE IF NOT EXISTS devices (id INTEGER PRIMARY KEY, mac TEXT UNIQUE, timestamp INTEGER NOT NULL, nwk INTEGER);"
    "CREATE TABLE IF NOT EXISTS device_descriptors ( id INTEGER PRIMARY KEY, device_id INTEGER REFERENCES devices(id) "
    "ON DELETE CASCADE, flags INTEGER NOT NULL DEFAULT 0, endpoint INTEGER NOT NULL, type INTEGER NOT NULL, data BLOB "
    "NOT NULL, timestamp INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS sub_devices ( id INTEGER PRIMARY KEY, uniqueid TEXT NOT NULL, device_id INTEGER "
    "REFERENCES devices(id) ON DELETE CASCADE, timestamp INTEGER NOT NULL, UNIQUE(uniqueid) ON CONFLICT IGNORE);"
    "CREATE TABLE IF NOT EXISTS resource_items ( sub_device_id TEXT REFERENCES sub_devices(id) ON DELETE CASCADE, item "
    "STRING NOT NULL, value NOT NULL, source STRING NOT NULL, timestamp INTEGER NOT NULL, PRIMARY KEY (sub_device_id, "
    "item) ON CONFLICT REPLACE);"
    "CREATE TABLE IF NOT EXISTS groups (gid TEXT PRIMARY KEY, name TEXT, state TEXT, mids TEXT, devicemembership TEXT, "
    "lightsequence TEXT, hidden TEXT, type TEXT, class TEXT, uniqueid TEXT);"
    "CREATE TABLE IF NOT EXISTS scenes (gsid TEXT PRIMARY KEY, gid TEXT, sid TEXT, name TEXT, transitiontime TEXT, "
    "lights TEXT);"
    "CREATE TABLE IF NOT EXISTS schedules (id TEXT PRIMARY KEY, json TEXT);"
    "CREATE TABLE IF NOT EXISTS resourcelinks (id TEXT PRIMARY KEY, json TEXT);"
    "CREATE TABLE IF NOT EXISTS rules (rid TEXT PRIMARY KEY, name TEXT, created TEXT, etag TEXT, lasttriggered TEXT, "
    "owner TEXT, status TEXT, timestriggered TEXT, actions TEXT, conditions TEXT, periodic TEXT);"
    "CREATE TABLE IF NOT EXISTS dev_resource_items ( device_id TEXT REFERENCES devices(id) ON DELETE CASCADE, item "
    "STRING NOT NULL, value NOT NULL, timestamp INTEGER NOT NULL, PRIMARY KEY (device_id, item) ON CONFLICT REPLACE);"
    "CREATE TABLE IF NOT EXISTS device_gui ( id INTEGER PRIMARY KEY, device_id INTEGER UNIQUE, flags INTEGER NOT NULL "
    "DEFAULT 0, scene_x REAL NOT NULL, scene_y REAL NOT NULL, FOREIGN KEY(device_id) REFERENCES devices(id) ON DELETE "
    "CASCADE);"
    "CREATE TABLE IF NOT EXISTS alarm_systems (id INTEGER PRIMARY KEY ON CONFLICT IGNORE, timestamp INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS alarm_systems_ritems ( suffix TEXT PRIMARY KEY ON CONFLICT REPLACE, as_id INTEGER, "
    "value TEXT NOT NULL, timestamp INTEGER NOT NULL, FOREIGN KEY(as_id) REFERENCES alarm_systems(id) ON DELETE "
    "CASCADE);"
    "CREATE TABLE IF NOT EXISTS alarm_systems_devices ( uniqueid TEXT PRIMARY KEY ON CONFLICT REPLACE, as_id INTEGER, "
    "flags INTEGER NOT NULL, timestamp INTEGER NOT NULL, FOREIGN KEY(as_id) REFERENCES alarm_systems(id) ON DELETE "
    "CASCADE);"
    "CREATE TABLE IF NOT EXISTS secrets (uniqueid TEXT PRIMARY KEY, secret TEXT, state INTEGER);"
    "CREATE TABLE IF NOT EXISTS zcl_values (id INTEGER PRIMARY KEY, device_id INTEGER REFERENCES devices(id) ON DELETE "
    "CASCADE, endpoint INTEGER NOT NULL, cluster INTEGER NOT NULL, attribute INTEGER NOT NULL, data INTEGER NOT NULL, "
    "timestamp INTEGER NOT NULL);"
    /* with the columns its later versions add, which it adds where they are not */
    "CREATE TABLE IF NOT EXISTS nodes (mac TEXT PRIMARY KEY, id TEXT, state TEXT, name TEXT, groups TEXT, endpoint TEXT, "
    "modelid TEXT, manufacturername TEXT, swbuildid TEXT, ritems TEXT);"
    "CREATE TABLE IF NOT EXISTS sensors (sid TEXT PRIMARY KEY, name TEXT, type TEXT, modelid TEXT, manufacturername TEXT, "
    "uniqueid TEXT, swversion TEXT, state TEXT, config TEXT, fingerprint TEXT, deletedState TEXT, mode TEXT, lastseen "
    "TEXT, lastannounced TEXT);";

DcStatus ModelKeep_Create(SqlDb *db)
{
    return Sql_Exec(db, s_schema);
}

DcStatus ModelKeepInner_StepDone(SqlStatement *statement)
{
    SqlStep step = Sql_Step(statement);

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* A descriptor row of the device: the node descriptor or a simple one. */
static void modelKeepTakeDescriptor(ModelKept *kept, ModelKeptDevice *device, uint32_t endpoint, uint32_t type,
                                    const uint8_t *data, uint32_t length)
{
    ZdpSimpleDesc desc;

    if (type == MODEL_KEEP_NODE_DESC && endpoint == 0)
    {
        if (length != ZDP_CODEC_NODE_DESC_LEN)
        {
            kept->unreadable++;
            return;
        }

        Dc_memcpy(device->nodeDesc, data, ZDP_CODEC_NODE_DESC_LEN);
        device->hasNodeDesc = 1;
        return;
    }

    if (type != MODEL_KEEP_SIMPLE_DESC)
        return;

    if (length > MODEL_KEEP_BLOB_MAX || ZdpCodec_ParseSimpleBody(data, length, &desc) != DC_OK ||
        desc.endpoint != endpoint)
    {
        kept->unreadable++;
        return;
    }

    /* rows come by endpoint, the newest last: a later row of an endpoint is the one kept */
    if (device->simpleCount > 0 && device->simple[device->simpleCount - 1].endpoint == desc.endpoint)
    {
        device->simple[device->simpleCount - 1] = desc;
        return;
    }

    if (device->simpleCount >= ZDP_CODEC_ENDPOINT_MAX)
    {
        kept->unreadable++;
        return;
    }

    device->simple[device->simpleCount] = desc;
    device->simpleCount++;
}

static DcStatus modelKeepReadDescriptors(SqlDb *db, ModelKept *kept, ModelKeptDevice *device, int64_t id)
{
    uint8_t data[MODEL_KEEP_BLOB_MAX];
    SqlStatement *statement;
    SqlStep step;
    uint32_t length;

    if (Sql_Prepare(db, "SELECT endpoint, type, data FROM device_descriptors WHERE device_id = ?1 ORDER BY endpoint, id",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindInt64(statement, 1, id);
    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnBlob(statement, 2, data, sizeof(data));
        modelKeepTakeDescriptor(kept, device, (uint32_t)Sql_ColumnInt64(statement, 0),
                                (uint32_t)Sql_ColumnInt64(statement, 1), data, length);
        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* The first non-empty value the query gives for each column, as manufacturer and model;
   ?1 is bound to pattern. */
static DcStatus modelKeepReadNames(SqlDb *db, const char *sql, const char *pattern, ModelKeptDevice *device)
{
    char name[MODEL_KEEP_NAME_MAX + 1];
    SqlStatement *statement;
    SqlStep step;
    uint32_t length;

    if (Sql_Prepare(db, sql, &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, pattern);
    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        /* the first of each its sub-devices have; one longer than a name is left out */
        length = Sql_ColumnText(statement, 0, name, sizeof(name));

        if (DC_TEXT_GET(device->manufacturer).length == 0 && length < sizeof(name))
            (void)DC_TEXT_SET(device->manufacturer, DcStr_Make(name, length));

        length = Sql_ColumnText(statement, 1, name, sizeof(name));

        if (DC_TEXT_GET(device->model).length == 0 && length < sizeof(name))
            (void)DC_TEXT_SET(device->model, DcStr_Make(name, length));

        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

int ModelKeepInner_HasTable(SqlDb *db, const char *name)
{
    SqlStatement *statement;
    SqlStep step;

    if (Sql_Prepare(db, "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?1", &statement) != DC_OK)
        return 0;

    Sql_BindText(statement, 1, name);
    step = Sql_Step(statement);
    Sql_Finalize(statement);
    return step == SQL_STEP_ROW;
}

/* Its sub-devices' items, as legacy's DB_LoadSubDeviceItems reads them: each row's value as
   text and its time, a sub-device by its uniqueid. A row that does not fit is counted. */
static DcStatus modelKeepReadItems(SqlDb *db, ModelKept *kept, ModelKeptDevice *device, const char *mac)
{
    char pattern[MODEL_KEEP_MAC_LEN + 3];
    char uniqueId[MODEL_UID_MAX];
    char name[MODEL_KEEP_ITEM_NAME_MAX];
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    SqlStatement *statement;
    ModelKeptItem *item;
    SqlStep step;
    uint64_t ieee;
    uint32_t nameLength;
    uint32_t valueLength;
    int hasCluster;

    Dc_memcpy(pattern, mac, MODEL_KEEP_MAC_LEN);
    pattern[MODEL_KEEP_MAC_LEN] = '-';
    pattern[MODEL_KEEP_MAC_LEN + 1] = '%';
    pattern[MODEL_KEEP_MAC_LEN + 2] = '\0';

    if (Sql_Prepare(db,
                    "SELECT s.uniqueid, r.item, CAST(r.value AS TEXT), r.timestamp FROM resource_items r JOIN "
                    "sub_devices s ON s.id = r.sub_device_id WHERE s.uniqueid LIKE ?1 ORDER BY s.id, r.item",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, pattern);
    step = Sql_Step(statement);
    device->items = &kept->items[kept->itemCount];

    while (step == SQL_STEP_ROW)
    {
        (void)Sql_ColumnText(statement, 0, uniqueId, sizeof(uniqueId));
        nameLength = Sql_ColumnText(statement, 1, name, sizeof(name));
        valueLength = Sql_ColumnText(statement, 2, value, sizeof(value));
        item = &kept->items[kept->itemCount];

        if (kept->itemCount >= MODEL_KEEP_ITEM_MAX || nameLength >= sizeof(name) || valueLength >= sizeof(value) ||
            ModelUid_ParseSubDevice(uniqueId, &ieee, &item->endpoint, &hasCluster, &item->cluster) != DC_OK ||
            ieee != device->ieee)
        {
            kept->itemsDropped++;
            step = Sql_Step(statement);
            continue;
        }

        item->hasCluster = (uint8_t)hasCluster;
        item->timestampS = Sql_ColumnInt64(statement, 3);
        (void)DC_TEXT_SET(item->name, DcStr_Make(name, nameLength));
        (void)DC_TEXT_SET(item->value, DcStr_Make(value, valueLength));
        kept->itemCount++;
        device->itemCount++;
        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* Its OTA version and IAS zone type where dev_resource_items has none, as legacy's
   DEV_InitDeviceBasic loads them from zcl_values with DB_LoadZclValue: of any endpoint,
   the last row's, none when that is 0; a row that is no integer fails the load. A file
   without the table has none. */
static DcStatus modelKeepReadZclValues(SqlDb *db, ModelKeptDevice *device, int64_t id)
{
    SqlStatement *statement;
    SqlStep step;
    int64_t values[2] = { 0, 0 };
    int isRead[2] = { 1, 1 };
    uint32_t which;

    if (!ModelKeepInner_HasTable(db, "zcl_values") || (device->hasOtaVersion && device->hasZoneType))
        return DC_OK;

    if (Sql_Prepare(db,
                    "SELECT cluster = 1280, data, typeof(data) = 'integer' FROM zcl_values WHERE device_id = ?1 AND "
                    "((cluster = 25 AND attribute = 2) OR (cluster = 1280 AND attribute = 1)) ORDER BY id",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindInt64(statement, 1, id);
    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        which = Sql_ColumnInt64(statement, 0) != 0;
        values[which] = Sql_ColumnInt64(statement, 1);

        if (Sql_ColumnInt64(statement, 2) == 0)
            isRead[which] = 0;

        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    if (isRead[0] && !device->hasOtaVersion)
        device->otaVersion = (uint32_t)values[0];

    if (isRead[1] && !device->hasZoneType)
        device->zoneType = (uint16_t)values[1];

    return DC_OK;
}

/* The device's own attr/otaversion and attr/zonetype, as p4 keeps them in legacy's table of
   a device's own items: a value in decimal; one that is no integer is none. */
static DcStatus modelKeepReadDeviceItems(SqlDb *db, ModelKeptDevice *device, int64_t id)
{
    SqlStatement *statement;
    SqlStep step;
    int64_t value;

    if (Sql_Prepare(db,
                    "SELECT item = 'attr/zonetype', CAST(value AS INTEGER), CAST(CAST(value AS INTEGER) AS TEXT) = "
                    "CAST(value AS TEXT) FROM dev_resource_items WHERE device_id = ?1 AND item IN ('attr/otaversion', "
                    "'attr/zonetype')",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindInt64(statement, 1, id);
    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        value = Sql_ColumnInt64(statement, 1);

        if (Sql_ColumnInt64(statement, 2) != 0 && Sql_ColumnInt64(statement, 0) != 0)
        {
            device->zoneType = (uint16_t)value;
            device->hasZoneType = 1;
        }
        else if (Sql_ColumnInt64(statement, 2) != 0)
        {
            device->otaVersion = (uint32_t)value;
            device->hasOtaVersion = 1;
        }

        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* Its own cascaded items, their values as text and their times. */
static DcStatus modelKeepReadOwn(SqlDb *db, ModelKeptDevice *device, int64_t id)
{
    char name[MODEL_KEEP_ITEM_NAME_MAX];
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    SqlStatement *statement;
    ModelKeptItem *own;
    uint32_t nameLength;
    uint32_t valueLength;
    SqlStep step;

    if (Sql_Prepare(db,
                    "SELECT item, value, timestamp FROM dev_resource_items WHERE device_id = ?1 AND item IN "
                    "('attr/lastseen', 'attr/lastannounced', 'attr/swversion')",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindInt64(statement, 1, id);
    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW && device->ownCount < MODEL_KEEP_OWN_MAX)
    {
        nameLength = Sql_ColumnText(statement, 0, name, sizeof(name));
        valueLength = Sql_ColumnText(statement, 1, value, sizeof(value));

        if (nameLength < sizeof(name) && valueLength < sizeof(value))
        {
            own = &device->own[device->ownCount];
            Dc_memset(own, 0, sizeof(*own));
            own->timestampS = Sql_ColumnInt64(statement, 2) / 1000;
            (void)DC_TEXT_SET(own->name, DcStr_Make(name, nameLength));
            (void)DC_TEXT_SET(own->value, DcStr_Make(value, valueLength));
            device->ownCount++;
        }

        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE && step != SQL_STEP_ROW)
        return DC_ERR_IO;

    return DC_OK;
}

/* Its place on the map: a device_gui row with p4's bit, its scene's coordinates whole and in range. */
static DcStatus modelKeepReadPin(SqlDb *db, int64_t id, uint8_t *isPinned, int32_t *pinX, int32_t *pinY)
{
    SqlStatement *statement;
    SqlStep step;
    int64_t x;
    int64_t y;

    if (Sql_Prepare(db, "SELECT flags, scene_x, scene_y FROM device_gui WHERE device_id = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindInt64(statement, 1, id);
    step = Sql_Step(statement);

    if (step == SQL_STEP_ROW && (Sql_ColumnInt64(statement, 0) & MODEL_KEEP_GUI_PINNED) != 0)
    {
        x = Sql_ColumnInt64(statement, 1);
        y = Sql_ColumnInt64(statement, 2);

        if (x >= -MODEL_KEEP_PIN_MAX && x <= MODEL_KEEP_PIN_MAX && y >= -MODEL_KEEP_PIN_MAX && y <= MODEL_KEEP_PIN_MAX)
        {
            *isPinned = 1;
            *pinX = (int32_t)x;
            *pinY = (int32_t)y;
        }
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE && step != SQL_STEP_ROW)
        return DC_ERR_IO;

    return DC_OK;
}

/* The coordinator's place on the map: the device_gui row with p4's bit of the devices row of
   the network's own IEEE address, net_network's (net_state_db.h), so an older stick's row is
   never taken for it; none while the network keeps no address. */
static DcStatus modelKeepReadCoordinatorPin(SqlDb *db, ModelKept *kept)
{
    char mac[MODEL_KEEP_MAC_LEN + 1];
    SqlStatement *statement;
    SqlStep step;
    uint64_t ieee = 0;
    uint8_t isPinned = 0;
    int64_t id = 0;

    if (!ModelKeepInner_HasTable(db, "net_network"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT value FROM net_network WHERE net = 0 AND name = 'ieee'", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    if (step == SQL_STEP_ROW)
        ieee = (uint64_t)Sql_ColumnInt64(statement, 0);

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE && step != SQL_STEP_ROW)
        return DC_ERR_IO;

    if (ieee == 0)
        return DC_OK;

    ModelUid_Mac(ieee, mac);

    if (Sql_Prepare(db, "SELECT id FROM devices WHERE mac = ?1 AND nwk = 0", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    step = Sql_Step(statement);

    if (step == SQL_STEP_ROW)
        id = Sql_ColumnInt64(statement, 0);

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE && step != SQL_STEP_ROW)
        return DC_ERR_IO;

    if (id == 0)
        return DC_OK;

    if (modelKeepReadPin(db, id, &isPinned, &kept->coordinatorPinX, &kept->coordinatorPinY) != DC_OK)
        return DC_ERR_IO;

    if (isPinned)
        kept->pinnedCoordinator = ieee;

    return DC_OK;
}

/* Its manufacturer and model as legacy keeps them: its sub-devices' items, else the
   older tables of lights and sensors, each row by a uniqueid that starts with the mac. */
static DcStatus modelKeepReadStrings(SqlDb *db, ModelKeptDevice *device, const char *mac)
{
    char pattern[MODEL_KEEP_MAC_LEN + 3];
    DcStatus status;

    Dc_memcpy(pattern, mac, MODEL_KEEP_MAC_LEN);
    pattern[MODEL_KEEP_MAC_LEN] = '-';
    pattern[MODEL_KEEP_MAC_LEN + 1] = '%';
    pattern[MODEL_KEEP_MAC_LEN + 2] = '\0';

    status = modelKeepReadNames(db,
                                "SELECT max(CASE WHEN r.item = 'attr/manufacturername' THEN r.value END), "
                                "max(CASE WHEN r.item = 'attr/modelid' THEN r.value END) FROM resource_items r "
                                "JOIN sub_devices s ON s.id = r.sub_device_id WHERE s.uniqueid LIKE ?1 GROUP BY s.id "
                                "ORDER BY s.id",
                                pattern, device);

    if (status == DC_OK && (DC_TEXT_GET(device->manufacturer).length == 0 || DC_TEXT_GET(device->model).length == 0) &&
        ModelKeepInner_HasTable(db, "nodes"))
        status = modelKeepReadNames(db, "SELECT manufacturername, modelid FROM nodes WHERE mac LIKE ?1", pattern,
                                    device);

    if (status == DC_OK && (DC_TEXT_GET(device->manufacturer).length == 0 || DC_TEXT_GET(device->model).length == 0) &&
        ModelKeepInner_HasTable(db, "sensors"))
        status = modelKeepReadNames(db, "SELECT manufacturername, modelid FROM sensors WHERE uniqueid LIKE ?1",
                                    pattern, device);

    return status;
}

/* Each sub-device's config/group, by its uniqueid. */
static DcStatus modelKeepReadConfigGroups(SqlDb *db, ModelKept *kept, ModelKeptDevice *device, const char *mac)
{
    char pattern[MODEL_KEEP_MAC_LEN + 3];
    char uniqueId[MODEL_KEEP_TEXT_MAX];
    char value[MODEL_KEEP_TEXT_MAX];
    SqlStatement *statement;
    ModelKeptSub *sub;
    SqlStep step;
    uint64_t ieee;
    uint32_t length;
    int hasCluster;

    Dc_memcpy(pattern, mac, MODEL_KEEP_MAC_LEN);
    pattern[MODEL_KEEP_MAC_LEN] = '-';
    pattern[MODEL_KEEP_MAC_LEN + 1] = '%';
    pattern[MODEL_KEEP_MAC_LEN + 2] = '\0';

    if (Sql_Prepare(db,
                    "SELECT s.uniqueid, r.value FROM resource_items r JOIN sub_devices s ON s.id = r.sub_device_id "
                    "WHERE r.item = 'config/group' AND s.uniqueid LIKE ?1 ORDER BY s.id",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, pattern);
    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        (void)Sql_ColumnText(statement, 0, uniqueId, sizeof(uniqueId));
        length = Sql_ColumnText(statement, 1, value, sizeof(value));
        sub = &device->subs[device->subCount];
        step = Sql_Step(statement);

        if (device->subCount >= MODEL_KEEP_SUB_MAX || length >= MODEL_GROUP_TEXT_MAX ||
            ModelUid_ParseSubDevice(uniqueId, &ieee, &sub->endpoint, &hasCluster, &sub->cluster) != DC_OK ||
            ieee != device->ieee)
        {
            kept->unreadable++;
            continue;
        }

        sub->hasCluster = (uint8_t)hasCluster;
        (void)DC_TEXT_SET(sub->configGroup, DcStr_Make(value, length));
        device->subCount++;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* 1 when nodes has the columns a light's row is read and written by: legacy's older versions
   made it without them and add them themselves, which p4 leaves to them. */
static int modelKeepHasLightColumns(SqlDb *db)
{
    SqlStatement *statement;

    if (Sql_Prepare(db, "SELECT mac, id, state, name, endpoint, modelid, manufacturername, swbuildid, ritems FROM nodes "
                        "LIMIT 0",
                    &statement) != DC_OK)
        return 0;

    Sql_Finalize(statement);
    return 1;
}

/* legacy's lights, nodes (model_rest_id.h): every row's id, whatever its state, never drawn
   again; a row not deleted kept with its name, by its uniqueid. */
static DcStatus modelKeepReadLights(SqlDb *db, ModelKept *kept)
{
    char groups[MODEL_REST_GROUPS_MAX * 6 + 1];
    char mac[MODEL_KEEP_TEXT_MAX];
    char text[MODEL_KEEP_TEXT_MAX];
    char name[MODEL_REST_NAME_MAX + 2];
    SqlStatement *statement;
    unsigned long long id;
    const char *end;
    uint64_t ieee;
    uint8_t endpoint;
    uint16_t cluster;
    int hasCluster;
    uint32_t length;
    SqlStep step;
    int err;

    if (!modelKeepHasLightColumns(db))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT mac, id, state, name, groups FROM nodes", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        (void)Sql_ColumnText(statement, 0, mac, sizeof(mac));
        length = Sql_ColumnText(statement, 1, text, sizeof(text));
        id = U_strtou64(text, length, 10, &end, &err);

        if (length == 0 || err != 0 || end != text + length || id == 0 || id > 0xffff)
        {
            step = Sql_Step(statement);
            continue;
        }

        ModelRestIds_Use(&kept->lights, (uint32_t)id);
        (void)Sql_ColumnText(statement, 2, text, sizeof(text));
        length = Sql_ColumnText(statement, 3, name, sizeof(name));

        /* a name too long for a light's is left out: its type and id then name it */
        if (length > MODEL_REST_NAME_MAX)
            length = 0;

        if (!Dc_streq(text, "deleted") &&
            ModelUid_ParseSubDevice(mac, &ieee, &endpoint, &hasCluster, &cluster) == DC_OK &&
            ModelRestIds_Keep(&kept->lights, ieee, endpoint, hasCluster, cluster, (uint16_t)id,
                              DcStr_Make(name, length)))
        {
            /* its groups, decimal ids as legacy's saveDb lists them */
            length = Sql_ColumnText(statement, 4, groups, sizeof(groups));

            if (length < sizeof(groups))
                ModelRestIds_SetGroupsText(&kept->lights, (uint16_t)id, DcStr_Make(groups, length));
        }

        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* The IEEE addresses of the nodes the network's own tables keep, where it has them. */
static DcStatus modelKeepReadNodes(SqlDb *db, ModelKept *kept)
{
    SqlStatement *statement;
    SqlStep step;
    int64_t ieee;

    if (!ModelKeepInner_HasTable(db, "net_child") || !ModelKeepInner_HasTable(db, "net_keypair"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT ieee FROM net_child UNION SELECT ieee FROM net_keypair", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        ieee = Sql_ColumnInt64(statement, 0);
        step = Sql_Step(statement);

        if (ieee == 0)
            continue;

        if (kept->nodeCount >= MODEL_KEEP_NODE_MAX)
        {
            kept->nodesDropped++;
            continue;
        }

        kept->nodes[kept->nodeCount] = (uint64_t)ieee;
        kept->nodeCount++;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeep_Read(SqlDb *db, ModelKept *out)
{
    char mac[MODEL_KEEP_TEXT_MAX];
    ModelKeptDevice *device;
    SqlStatement *statement;
    DcStatus status = DC_OK;
    SqlStep step;
    uint64_t ieee;
    int64_t nwk;
    int64_t id;

    Dc_memset(out, 0, sizeof(*out));
    ModelRestIds_Init(&out->sensors, MODEL_REST_ID_AFTER_LARGEST);

    if (ModelKeep_Create(db) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db, "SELECT id, mac, nwk FROM devices WHERE nwk IS NOT NULL AND nwk != 0 ORDER BY id",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW && status == DC_OK)
    {
        id = Sql_ColumnInt64(statement, 0);
        nwk = Sql_ColumnInt64(statement, 2);
        (void)Sql_ColumnText(statement, 1, mac, sizeof(mac));
        step = Sql_Step(statement);

        if (ModelUid_ParseMac(mac, &ieee) != DC_OK || nwk < 0 || nwk > 0xfff7)
        {
            out->unreadable++;
            continue;
        }

        if (out->count >= MODEL_KEEP_DEVICE_MAX)
        {
            out->dropped++;
            continue;
        }

        device = &out->devices[out->count];
        Dc_memset(device, 0, sizeof(*device));
        device->ieee = ieee;
        device->networkAddress = (uint16_t)nwk;
        status = modelKeepReadDescriptors(db, out, device, id);

        if (status == DC_OK)
            status = modelKeepReadStrings(db, device, mac);

        if (status == DC_OK)
            status = modelKeepReadConfigGroups(db, out, device, mac);

        if (status == DC_OK)
            status = modelKeepReadItems(db, out, device, mac);

        if (status == DC_OK)
            status = modelKeepReadDeviceItems(db, device, id);

        if (status == DC_OK)
            status = modelKeepReadOwn(db, device, id);

        if (status == DC_OK)
            status = modelKeepReadZclValues(db, device, id);

        if (status == DC_OK)
            status = modelKeepReadPin(db, id, &device->isPinned, &device->pinX, &device->pinY);

        out->count++;
    }

    Sql_Finalize(statement);

    if (status == DC_OK && step != SQL_STEP_DONE)
        status = DC_ERR_IO;

    if (status == DC_OK)
        status = ModelKeepInner_ReadGroups(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadConfig(db, out);

    if (status == DC_OK)
        status = modelKeepReadCoordinatorPin(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadScenes(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadSchedules(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadRules(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadResourceLinks(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadAlarm(db, out);

    if (status == DC_OK)
        status = modelKeepReadNodes(db, out);

    if (status == DC_OK)
        status = modelKeepReadLights(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadSensors(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadRuleSensors(db, out);

    if (status == DC_OK)
        status = ModelKeepInner_ReadVirtuals(db, out);

    return status;
}

/* legacy's pushDeviceDb: a row inserted with the clock's time, else only its address updated */
static DcStatus modelKeepWriteRow(SqlDb *db, const char *mac, uint16_t networkAddress)
{
    SqlStatement *statement;

    if (Sql_Prepare(db, "UPDATE devices SET nwk = ?2 WHERE mac = ?1 AND (nwk IS NULL OR nwk != ?2)", &statement) !=
        DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindInt64(statement, 2, networkAddress);

    if (ModelKeepInner_StepDone(statement) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db,
                    "INSERT INTO devices (mac, nwk, timestamp) SELECT ?1, ?2, strftime('%s','now') "
                    "WHERE NOT EXISTS (SELECT 1 FROM devices WHERE mac = ?1)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindInt64(statement, 2, networkAddress);
    return ModelKeepInner_StepDone(statement);
}

/* legacy's pushZdpDescriptorDb: nothing when the row holds the same, else updated in place, else inserted */
static DcStatus modelKeepWriteDescriptor(SqlDb *db, const char *mac, uint32_t endpoint, uint32_t type,
                                         const uint8_t *data, uint32_t length)
{
    SqlStatement *statement;

    if (Sql_Prepare(db,
                    "UPDATE device_descriptors SET data = ?4, timestamp = strftime('%s','now') "
                    "WHERE device_id = (SELECT id FROM devices WHERE mac = ?1) AND endpoint = ?2 AND type = ?3 "
                    "AND data != ?4",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindInt64(statement, 2, endpoint);
    Sql_BindInt64(statement, 3, type);
    Sql_BindBlob(statement, 4, data, length);

    if (ModelKeepInner_StepDone(statement) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db,
                    "INSERT INTO device_descriptors (device_id, endpoint, type, data, timestamp) "
                    "SELECT id, ?2, ?3, ?4, strftime('%s','now') FROM devices WHERE mac = ?1 AND NOT EXISTS "
                    "(SELECT 1 FROM device_descriptors WHERE device_id = devices.id AND endpoint = ?2 AND type = ?3)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindInt64(statement, 2, endpoint);
    Sql_BindInt64(statement, 3, type);
    Sql_BindBlob(statement, 4, data, length);
    return ModelKeepInner_StepDone(statement);
}

/* An item of the device's own, as a row of dev_resource_items: its value in decimal, its
   time in milliseconds as legacy's DB_StoreDeviceItem writes it; none when it holds the same. */
static DcStatus modelKeepWriteDeviceItem(SqlDb *db, const char *mac, const char *item, int64_t value)
{
    SqlStatement *statement;
    char text[DC_INT_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_longlong(&ss, value);

    if (Sql_Prepare(db,
                    "INSERT INTO dev_resource_items (device_id, item, value, timestamp) SELECT id, ?2, ?3, "
                    "strftime('%s','now') * 1000 FROM devices WHERE mac = ?1 AND NOT EXISTS (SELECT 1 FROM "
                    "dev_resource_items d WHERE d.device_id = devices.id AND d.item = ?2 AND d.value = ?3)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindText(statement, 2, item);
    Sql_BindText(statement, 3, text);
    return ModelKeepInner_StepDone(statement);
}

/* A value of the device's as legacy's DB_StoreZclValue writes one: a row inserted when the
   last of its endpoint, cluster and attribute holds another, never updated. */
static DcStatus modelKeepWriteZclValue(SqlDb *db, const char *mac, uint32_t endpoint, uint32_t cluster,
                                       uint32_t attribute, int64_t data)
{
    SqlStatement *statement;

    if (Sql_Prepare(db,
                    "INSERT INTO zcl_values (device_id, endpoint, cluster, attribute, data, timestamp) "
                    "SELECT id, ?2, ?3, ?4, ?5, strftime('%s','now') FROM devices WHERE mac = ?1 AND ?5 IS NOT "
                    "(SELECT data FROM zcl_values WHERE device_id = devices.id AND endpoint = ?2 AND cluster = ?3 "
                    "AND attribute = ?4 ORDER BY id DESC LIMIT 1)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindInt64(statement, 2, endpoint);
    Sql_BindInt64(statement, 3, cluster);
    Sql_BindInt64(statement, 4, attribute);
    Sql_BindInt64(statement, 5, data);
    return ModelKeepInner_StepDone(statement);
}

/* Its device_gui row: inserted where it has none, as legacy's load joins by it, at 0, 0
   unless placed; else p4's bit set or cleared, and the coordinates only of a place, so a
   row of legacy's GUI keeps its own; written only when that changes something. */
static DcStatus modelKeepWritePin(SqlDb *db, const char *mac, int isPinned, int32_t x, int32_t y)
{
    SqlStatement *statement;

    if (Sql_Prepare(db,
                    "INSERT INTO device_gui (device_id, flags, scene_x, scene_y) SELECT id, ?2, ?3, ?4 FROM devices "
                    "WHERE mac = ?1 ON CONFLICT(device_id) DO UPDATE SET flags = (flags & ~?5) | excluded.flags, "
                    "scene_x = CASE WHEN excluded.flags != 0 THEN excluded.scene_x ELSE scene_x END, "
                    "scene_y = CASE WHEN excluded.flags != 0 THEN excluded.scene_y ELSE scene_y END "
                    "WHERE (flags & ?5) != excluded.flags OR (excluded.flags != 0 AND (scene_x != excluded.scene_x OR "
                    "scene_y != excluded.scene_y))",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindInt64(statement, 2, 0);
    Sql_BindInt64(statement, 3, 0);
    Sql_BindInt64(statement, 4, 0);
    Sql_BindInt64(statement, 5, MODEL_KEEP_GUI_PINNED);

    if (isPinned)
    {
        Sql_BindInt64(statement, 2, MODEL_KEEP_GUI_PINNED);
        Sql_BindInt64(statement, 3, x);
        Sql_BindInt64(statement, 4, y);
    }

    return ModelKeepInner_StepDone(statement);
}

/* legacy's sub-device row, then an item of it, written only when its value changed, source "dev" */
static DcStatus modelKeepWriteSub(SqlDb *db, const char *mac, const char *uniqueId)
{
    SqlStatement *statement;

    if (Sql_Prepare(db,
                    "INSERT INTO sub_devices (device_id, uniqueid, timestamp) SELECT id, ?2, strftime('%s','now') "
                    "FROM devices WHERE mac = ?1",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindText(statement, 2, uniqueId);
    return ModelKeepInner_StepDone(statement);
}

/* A light's nodes row as deCONZ v2's saveDb writes one, where none is or where a deleted one
   is: one there is never replaced, as deCONZ v2 keeps more in it than p4 does (ritems), but
   its name made the light's and its groups updated. */
static DcStatus modelKeepWriteLight(SqlDb *db, const ModelKeptDevice *device, const ModelRestId *light)
{
    char groups[MODEL_REST_GROUPS_MAX * 6 + 1];
    uint32_t i;
    char uniqueId[MODEL_UID_MAX];
    char id[8];
    char endpoint[4];
    char name[MODEL_REST_NAME_MAX + 1];
    SqlStatement *statement;
    U_SStream ss;
    DcStr text = DC_TEXT_GET(light->name);

    ModelUid_SubDevice(device->ieee, light->endpoint, light->hasCluster, light->cluster, uniqueId);
    U_sstream_init(&ss, id, sizeof(id));
    U_sstream_put_ulonglong(&ss, light->id);
    U_sstream_init(&ss, endpoint, sizeof(endpoint));
    U_sstream_put_ulonglong(&ss, light->endpoint);
    Dc_memcpy(name, text.text, text.length);
    name[text.length] = '\0';

    if (Sql_Prepare(db,
                    "INSERT INTO nodes (id, state, mac, name, groups, endpoint, modelid, manufacturername, swbuildid, "
                    "ritems) VALUES (?1, 'normal', ?2, ?3, '', ?4, ?5, ?6, '', '') ON CONFLICT(mac) DO UPDATE SET "
                    "id = excluded.id, state = 'normal', name = excluded.name WHERE nodes.state = 'deleted'",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, id);
    Sql_BindText(statement, 2, uniqueId);
    Sql_BindText(statement, 3, name);
    Sql_BindText(statement, 4, endpoint);
    Sql_BindText(statement, 5, DC_TEXT_GET(device->model).text);
    Sql_BindText(statement, 6, DC_TEXT_GET(device->manufacturer).text);

    if (ModelKeepInner_StepDone(statement) != DC_OK)
        return DC_ERR_IO;

    /* its name, a client's rename, which deCONZ v2 reads back from this row alone */
    if (name[0] != '\0')
    {
        if (Sql_Prepare(db, "UPDATE nodes SET name = ?2 WHERE mac = ?1 AND name IS NOT ?2", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, uniqueId);
        Sql_BindText(statement, 2, name);

        if (ModelKeepInner_StepDone(statement) != DC_OK)
            return DC_ERR_IO;
    }

    /* its groups, decimal ids as legacy's saveDb lists them, only when they changed in this run:
       a row's own the light did not change is never rewritten */
    if (!light->isGroupsChanged)
        return DC_OK;

    U_sstream_init(&ss, groups, sizeof(groups));

    for (i = 0; i < light->groupCount; i++)
    {
        if (i > 0)
            U_sstream_put_char(&ss, ',');

        U_sstream_put_ulonglong(&ss, light->groups[i]);
    }

    if (Sql_Prepare(db, "UPDATE nodes SET groups = ?2 WHERE mac = ?1 AND groups IS NOT ?2", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, uniqueId);
    Sql_BindText(statement, 2, groups);
    return ModelKeepInner_StepDone(statement);
}

static DcStatus modelKeepWriteItem(SqlDb *db, const char *uniqueId, const char *item, const char *value)
{
    SqlStatement *statement;

    if (value[0] == '\0')
        return DC_OK;

    if (Sql_Prepare(db,
                    "INSERT INTO resource_items (sub_device_id, item, value, source, timestamp) "
                    "SELECT id, ?2, ?3, 'dev', strftime('%s','now') FROM sub_devices s WHERE uniqueid = ?1 "
                    "AND NOT EXISTS (SELECT 1 FROM resource_items WHERE sub_device_id = s.id AND item = ?2 "
                    "AND value = ?3)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, uniqueId);
    Sql_BindText(statement, 2, item);
    Sql_BindText(statement, 3, value);
    return ModelKeepInner_StepDone(statement);
}

DcStatus ModelKeep_WriteItems(SqlDb *db, const ModelKeptItems *items)
{
    char uniqueId[MODEL_UID_MAX];
    char mac[MODEL_KEEP_MAC_LEN + 1];
    SqlStatement *statement;
    const ModelKeptItem *item;
    DcStatus status = DC_OK;
    uint32_t i;

    for (i = 0; i < items->count && status == DC_OK; i++)
    {
        item = &items->items[i];
        ModelUid_SubDevice(items->ieee, item->endpoint, item->hasCluster, item->cluster, uniqueId);

        if (Sql_Prepare(db,
                        "INSERT INTO resource_items (sub_device_id, item, value, source, timestamp) "
                        "SELECT id, ?2, ?3, 'dev', ?4 FROM sub_devices WHERE uniqueid = ?1",
                        &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, uniqueId);
        Sql_BindText(statement, 2, (const char *)DC_TEXT_GET(item->name).text);
        Sql_BindText(statement, 3, (const char *)DC_TEXT_GET(item->value).text);
        Sql_BindInt64(statement, 4, item->timestampS);
        status = ModelKeepInner_StepDone(statement);
    }

    /* the device's own cascaded items, a row each, its time in milliseconds as legacy's are */
    ModelUid_Mac(items->ieee, mac);

    for (i = 0; i < items->ownCount && status == DC_OK; i++)
    {
        item = &items->own[i];

        if (Sql_Prepare(db,
                        "INSERT INTO dev_resource_items (device_id, item, value, timestamp) "
                        "SELECT id, ?2, ?3, ?4 * 1000 FROM devices WHERE mac = ?1",
                        &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, mac);
        Sql_BindText(statement, 2, (const char *)DC_TEXT_GET(item->name).text);
        Sql_BindText(statement, 3, (const char *)DC_TEXT_GET(item->value).text);
        Sql_BindInt64(statement, 4, item->timestampS);
        status = ModelKeepInner_StepDone(statement);
    }

    return status;
}

DcStatus ModelKeep_Delete(SqlDb *db, uint64_t ieee)
{
    static const char *const sql[] = {
        ("DELETE FROM resource_items WHERE sub_device_id IN (SELECT sub_devices.id FROM sub_devices JOIN devices ON "
         "devices.id = sub_devices.device_id WHERE devices.mac = ?1)"),
        "DELETE FROM sub_devices WHERE device_id IN (SELECT id FROM devices WHERE mac = ?1)",
        "DELETE FROM device_descriptors WHERE device_id IN (SELECT id FROM devices WHERE mac = ?1)",
        "DELETE FROM device_gui WHERE device_id IN (SELECT id FROM devices WHERE mac = ?1)",
        "DELETE FROM dev_resource_items WHERE device_id IN (SELECT id FROM devices WHERE mac = ?1)",
        "DELETE FROM zcl_values WHERE device_id IN (SELECT id FROM devices WHERE mac = ?1)",
        "DELETE FROM devices WHERE mac = ?1",
    };
    char mac[MODEL_KEEP_MAC_LEN + 1];
    char pattern[MODEL_KEEP_MAC_LEN + 3];
    SqlStatement *statement;
    DcStatus status;
    uint32_t i;

    ModelUid_Mac(ieee, mac);
    status = ModelKeep_Create(db);

    for (i = 0; i < sizeof(sql) / sizeof(sql[0]) && status == DC_OK; i++)
    {
        if (Sql_Prepare(db, sql[i], &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, mac);
        status = ModelKeepInner_StepDone(statement);
    }

    /* its lights' rows, by a uniqueid that starts with the mac, of either case */
    Dc_memcpy(pattern, mac, MODEL_KEEP_MAC_LEN);
    pattern[MODEL_KEEP_MAC_LEN] = '-';
    pattern[MODEL_KEEP_MAC_LEN + 1] = '%';
    pattern[MODEL_KEEP_MAC_LEN + 2] = '\0';

    if (status == DC_OK && modelKeepHasLightColumns(db))
    {
        if (Sql_Prepare(db, "UPDATE nodes SET state = 'deleted' WHERE mac LIKE ?1 AND state != 'deleted'", &statement) !=
            DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, pattern);
        status = ModelKeepInner_StepDone(statement);
    }

    /* its sensors' rows, as deleteDeviceDb's DELETE FROM sensors WHERE uniqueid LIKE '<mac>%' */
    if (status == DC_OK && ModelKeepInner_HasSensorColumns(db, 0))
    {
        if (Sql_Prepare(db, "DELETE FROM sensors WHERE uniqueid LIKE ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, pattern);
        status = ModelKeepInner_StepDone(statement);
    }

    return status;
}

DcStatus ModelKeep_Write(SqlDb *db, const ModelKeptDevice *device)
{
    char uniqueId[MODEL_UID_MAX];
    char mac[MODEL_KEEP_MAC_LEN + 1];
    uint8_t data[MODEL_KEEP_BLOB_MAX];
    DcStatus status;
    uint32_t length;
    uint32_t i;

    ModelUid_Mac(device->ieee, mac);
    status = ModelKeep_Create(db);

    if (status == DC_OK)
        status = modelKeepWriteRow(db, mac, device->networkAddress);

    if (status == DC_OK)
        status = modelKeepWritePin(db, mac, device->isPinned, device->pinX, device->pinY);

    if (status == DC_OK && device->hasNodeDesc)
        status = modelKeepWriteDescriptor(db, mac, 0, MODEL_KEEP_NODE_DESC, device->nodeDesc, ZDP_CODEC_NODE_DESC_LEN);

    for (i = 0; i < device->simpleCount && status == DC_OK; i++)
    {
        length = ZdpCodec_PutSimpleBody(&device->simple[i], data, sizeof(data));

        if (length == 0)
            return DC_ERR_INVALID;

        status = modelKeepWriteDescriptor(db, mac, device->simple[i].endpoint, MODEL_KEEP_SIMPLE_DESC, data, length);
    }

    for (i = 0; i < device->subCount && status == DC_OK; i++)
    {
        ModelUid_SubDevice(device->ieee, device->subs[i].endpoint, device->subs[i].hasCluster, device->subs[i].cluster, uniqueId);
        status = modelKeepWriteSub(db, mac, uniqueId);

        if (status == DC_OK)
            status = modelKeepWriteItem(db, uniqueId, "attr/manufacturername", DC_TEXT_GET(device->manufacturer).text);

        if (status == DC_OK)
            status = modelKeepWriteItem(db, uniqueId, "attr/modelid", DC_TEXT_GET(device->model).text);

        if (status == DC_OK)
            status = modelKeepWriteItem(db, uniqueId, "config/group", DC_TEXT_GET(device->subs[i].configGroup).text);
    }

    for (i = 0; i < device->groupCount && status == DC_OK; i++)
        status = ModelKeepInner_WriteGroup(db, &device->groups[i]);

    for (i = 0; i < device->restIdCount && status == DC_OK; i++)
    {
        if (device->restIds[i].isLight && modelKeepHasLightColumns(db))
            status = modelKeepWriteLight(db, device, &device->restIds[i].entry);
        else if (!device->restIds[i].isLight && ModelKeepInner_HasSensorColumns(db, 1))
            status = ModelKeepInner_WriteSensor(db, device, &device->restIds[i]);
    }

    /* only a value read in this run, and none of 0, which legacy's load takes for none */
    if (status == DC_OK && device->zoneTypeEndpoint != 0 && device->zoneType != 0)
        status = modelKeepWriteDeviceItem(db, mac, "attr/zonetype", device->zoneType);

    /* in zcl_values too, legacy's only place for them, while a switch back to it is kept */
    if (status == DC_OK && device->zoneTypeEndpoint != 0 && device->zoneType != 0)
        status = modelKeepWriteZclValue(db, mac, device->zoneTypeEndpoint, ZCL_CLUSTER_IAS_ZONE,
                                        ZCL_ATTR_IAS_ZONE_ZONE_TYPE, device->zoneType);

    if (status == DC_OK && device->otaVersionEndpoint != 0 && device->otaVersion != 0)
        status = modelKeepWriteDeviceItem(db, mac, "attr/otaversion", device->otaVersion);

    /* in zcl_values too, legacy's only place for them, while a switch back to it is kept */
    if (status == DC_OK && device->otaVersionEndpoint != 0 && device->otaVersion != 0)
        status = modelKeepWriteZclValue(db, mac, device->otaVersionEndpoint, ZCL_CLUSTER_OTA_UPGRADE,
                                        ZCL_ATTR_OTA_CURRENT_FILE_VERSION, device->otaVersion);

    return status;
}

DcStatus ModelKeep_WriteCoordinatorPin(SqlDb *db, uint64_t ieee, int isPinned, int32_t x, int32_t y)
{
    char mac[MODEL_KEEP_MAC_LEN + 1];
    DcStatus status;

    if (ieee == 0)
        return DC_ERR_INVALID;

    ModelUid_Mac(ieee, mac);
    status = ModelKeep_Create(db);

    if (status == DC_OK)
        status = modelKeepWriteRow(db, mac, 0);

    if (status == DC_OK)
        status = modelKeepWritePin(db, mac, isPinned, x, y);

    return status;
}
