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
#include "dc_mem.h"
#include "json_parse.h"
#include "json_write.h"
#include "zcl_spec.h"
#include "u_sstream_ex.h"

#define MODEL_KEEP_MAC_LEN (MODEL_UID_MAC_MAX - 1)
#define MODEL_KEEP_BLOB_MAX 160             /* a simple descriptor of ZDP_CODEC_CLUSTER_MAX clusters each way */
#define MODEL_KEEP_TEXT_MAX 64
#define MODEL_KEEP_MERGE_MAX 32             /* a virtual sensor's row's state or config keys */
#define MODEL_KEEP_MERGE_TOKENS 160         /* their JSON: 32 members and their values */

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
    "CREATE TABLE IF NOT EXISTS rules (rid TEXT PRIMARY KEY, name TEXT, created TEXT, etag TEXT, lasttriggered TEXT, "
    "owner TEXT, status TEXT, timestriggered TEXT, actions TEXT, conditions TEXT, periodic TEXT);"
    "CREATE TABLE IF NOT EXISTS dev_resource_items ( device_id TEXT REFERENCES devices(id) ON DELETE CASCADE, item "
    "STRING NOT NULL, value NOT NULL, timestamp INTEGER NOT NULL, PRIMARY KEY (device_id, item) ON CONFLICT REPLACE);"
    "CREATE TABLE IF NOT EXISTS device_gui ( id INTEGER PRIMARY KEY, device_id INTEGER UNIQUE, flags INTEGER NOT NULL "
    "DEFAULT 0, scene_x REAL NOT NULL, scene_y REAL NOT NULL, FOREIGN KEY(device_id) REFERENCES devices(id) ON DELETE "
    "CASCADE);"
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

/* A statement that is done when stepped once, its result the step's. */
static DcStatus modelKeepStepDone(SqlStatement *statement)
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

/* 1 when the file holds the table, which an older legacy's file may not. */
static int modelKeepHasTable(SqlDb *db, const char *name)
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

    if (!modelKeepHasTable(db, "zcl_values") || (device->hasOtaVersion && device->hasZoneType))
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

/* Its own cascaded items (item-definitions.md §7), their values as text and their times. */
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
static DcStatus modelKeepReadPin(SqlDb *db, ModelKeptDevice *device, int64_t id)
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
            device->isPinned = 1;
            device->pinX = (int32_t)x;
            device->pinY = (int32_t)y;
        }
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE && step != SQL_STEP_ROW)
        return DC_ERR_IO;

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
        modelKeepHasTable(db, "nodes"))
        status = modelKeepReadNames(db, "SELECT manufacturername, modelid FROM nodes WHERE mac LIKE ?1", pattern,
                                    device);

    if (status == DC_OK && (DC_TEXT_GET(device->manufacturer).length == 0 || DC_TEXT_GET(device->model).length == 0) &&
        modelKeepHasTable(db, "sensors"))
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

/* legacy's group load: a gid in hex, a name, and only "deleted" a state that counts */
static void modelKeepGroupText(SqlStatement *statement, uint32_t column, uint8_t *field, uint32_t size)
{
    char text[MODEL_GROUP_LIST_TEXT_MAX + 1];
    uint32_t length = Sql_ColumnText(statement, column, text, sizeof(text));

    if (length < sizeof(text))
        (void)DcText_Set(field, size, DcStr_Make(text, length));
}

static void modelKeepTakeGroup(ModelKept *kept, SqlStatement *statement)
{
    char name[MODEL_GROUP_NAME_MAX + 1];
    char text[MODEL_KEEP_TEXT_MAX];
    ModelGroup *group;
    uint16_t address = 0;
    uint32_t length;
    int isGid;

    if (kept->groupCount >= MODEL_GROUP_MAX)
    {
        kept->groupsDropped++;
        return;
    }

    group = &kept->groups[kept->groupCount];
    Dc_memset(group, 0, sizeof(*group));
    length = Sql_ColumnText(statement, 0, text, sizeof(text));
    isGid = length < sizeof(text) && ModelGroups_ParseGid(text, &address);
    length = Sql_ColumnText(statement, 1, name, sizeof(name));

    /* legacy's load skips a group without a name */
    if (!isGid || length == 0 || length >= sizeof(name) || DC_TEXT_SET(group->name, DcStr_Make(name, length)) != DC_OK)
    {
        kept->unreadable++;
        return;
    }

    group->address = address;
    group->isDeleted = (uint8_t)Sql_ColumnIsText(statement, 2, "deleted");
    length = Sql_ColumnText(statement, 3, text, sizeof(text));

    /* a uniqueid too long for any of a device's is none */
    if (length < sizeof(text))
        (void)DC_TEXT_SET(group->uniqueId, DcStr_Make(text, length));

    /* legacy's columns of a group's REST face, a text too long left out */
    modelKeepGroupText(statement, 4, group->type, sizeof(group->type));
    modelKeepGroupText(statement, 5, group->className, sizeof(group->className));
    group->isHidden = (uint8_t)Sql_ColumnIsText(statement, 6, "true");
    modelKeepGroupText(statement, 7, group->lightSequence, sizeof(group->lightSequence));
    modelKeepGroupText(statement, 8, group->multiDeviceIds, sizeof(group->multiDeviceIds));
    modelKeepGroupText(statement, 9, group->deviceMembership, sizeof(group->deviceMembership));
    kept->groupCount++;
}

static DcStatus modelKeepReadGroups(SqlDb *db, ModelKept *kept)
{
    SqlStatement *statement;
    SqlStep step;

    char text[MODEL_KEEP_TEXT_MAX];
    unsigned long long address;
    const char *end;
    uint32_t length;
    int err;

    if (Sql_Prepare(db, "SELECT gid, name, state, uniqueid, type, class, hidden, lightsequence, mids, devicemembership "
                        "FROM groups",
                    &statement) != DC_OK &&
        Sql_Prepare(db, "SELECT gid, name, state, uniqueid FROM groups", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        modelKeepTakeGroup(kept, statement);
        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    /* legacy's All group, its config's group0 in decimal */
    if (modelKeepHasTable(db, "config2") &&
        Sql_Prepare(db, "SELECT value FROM config2 WHERE key = 'group0'", &statement) == DC_OK)
    {
        if (Sql_Step(statement) == SQL_STEP_ROW)
        {
            length = Sql_ColumnText(statement, 0, text, sizeof(text));
            address = U_strtou64(text, length, 10, &end, &err);

            if (length > 0 && err == 0 && end == text + length && address > 0 && address < 0xfff8)
                kept->allGroup = (uint16_t)address;
        }

        Sql_Finalize(statement);
    }

    return DC_OK;
}

#define MODEL_KEEP_SCENE_TOKENS (MODEL_SCENE_LIGHTS_MAX * 28 + 2)   /* a scene's lights: twelve keys each */
#define MODEL_KEEP_SCENE_JSON_MAX (MODEL_SCENE_LIGHTS_MAX * 200)     /* its lights' text */

static int modelKeepSceneNumber(JsonParse *json, JsonParseRef object, const char *key, long max, long *out)
{
    JsonParseRef ref = JsonParse_Member(json, object, key);

    *out = 0;
    return ref == JSON_PARSE_NONE || (JsonParse_Long(json, ref, out) && *out >= 0 && *out <= max);
}

/* a scene's lights from legacy's text, as jsonToLights reads them; 0 for text it cannot read */
static int modelKeepSceneLights(ModelScene *scene, const char *text, uint32_t length)
{
    JsonParseToken tokens[MODEL_KEEP_SCENE_TOKENS];
    ModelSceneLight *light;
    JsonParseRef object;
    JsonParseRef ref;
    JsonParse json;
    const char *end;
    char lid[8];
    char cm[8];
    unsigned long long id;
    long value;
    int flag;
    int err;
    uint32_t i;

    if (JsonParse_Document(&json, text, length, tokens, MODEL_KEEP_SCENE_TOKENS) != DC_OK || !JsonParse_IsArray(&json, 0))
        return 0;

    for (i = 0; i < JsonParse_Count(&json, 0) && scene->lightCount < MODEL_SCENE_LIGHTS_MAX; i++)
    {
        object = JsonParse_Element(&json, 0, i);
        ref = JsonParse_Member(&json, object, "lid");

        if (!JsonParse_IsObject(&json, object) || ref == JSON_PARSE_NONE || !JsonParse_String(&json, ref, lid, sizeof(lid)))
            return 0;

        id = U_strtou64(lid, Dc_strnlen(lid, sizeof(lid)), 10, &end, &err);

        if (err != 0 || end != lid + Dc_strnlen(lid, sizeof(lid)) || id == 0 || id > 0xffff)
            return 0;

        light = &scene->lights[scene->lightCount++];
        Dc_memset(light, 0, sizeof(*light));
        light->lightId = (uint16_t)id;
        Dc_memcpy(light->colormode, "none", 5);
        ref = JsonParse_Member(&json, object, "on");
        flag = 0;

        if (ref != JSON_PARSE_NONE && JsonParse_Bool(&json, ref, &flag))
            light->on = (uint8_t)(flag != 0);

        ref = JsonParse_Member(&json, object, "cm");

        if (ref != JSON_PARSE_NONE && JsonParse_String(&json, ref, cm, sizeof(cm)) && Dc_strnlen(cm, sizeof(cm)) < 5)
            Dc_memcpy(light->colormode, cm, Dc_strnlen(cm, sizeof(cm)) + 1);

        ref = JsonParse_Member(&json, object, "cl");

        if (ref != JSON_PARSE_NONE && JsonParse_Bool(&json, ref, &flag))
            light->isColorloop = (uint8_t)(flag != 0);

        if (!modelKeepSceneNumber(&json, object, "bri", 255, &value))
            return 0;

        light->bri = (uint8_t)value;

        if (!modelKeepSceneNumber(&json, object, "tt", 0xffff, &value))
            return 0;

        light->tt = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "x", 0xffff, &value))
            return 0;

        light->x = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "y", 0xffff, &value))
            return 0;

        light->y = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "ehue", 0xffff, &value))
            return 0;

        light->ehue = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "sat", 255, &value))
            return 0;

        light->sat = (uint8_t)value;

        if (!modelKeepSceneNumber(&json, object, "ct", 0xffff, &value))
            return 0;

        light->ct = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "clTime", 0xffff, &value))
            return 0;

        light->colorloopTime = (uint16_t)value;
    }

    return 1;
}

/* legacy's scenes: a row by its gid and sid, its name, transition time and lights */
static DcStatus modelKeepReadScenes(SqlDb *db, ModelKept *kept)
{
    static char lights[MODEL_KEEP_SCENE_JSON_MAX];
    char text[MODEL_KEEP_TEXT_MAX];
    char name[MODEL_SCENE_NAME_MAX + 2];
    SqlStatement *statement;
    ModelScene *scene;
    uint16_t group;
    const char *end;
    unsigned long long value;
    uint32_t length;
    uint32_t nameLength;
    SqlStep step;
    int err = 0;

    if (!modelKeepHasTable(db, "scenes"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT gid, sid, name, transitiontime, lights FROM scenes", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    for (; step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));

        if (length >= sizeof(text) || !ModelGroups_ParseGid(text, &group))
        {
            kept->unreadable++;
            continue;
        }

        /* sid "0x%02X" */
        length = Sql_ColumnText(statement, 1, text, sizeof(text));
        value = 256;
        err = 0;

        if (length > 2 && length < sizeof(text) && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
            value = U_strtou64(text + 2, length - 2, 16, &end, &err);

        nameLength = Sql_ColumnText(statement, 2, name, sizeof(name));

        if (value > 255 || err != 0 || nameLength >= sizeof(name))
        {
            kept->unreadable++;
            continue;
        }

        scene = ModelScenes_Add(&kept->scenes, group, (uint8_t)value);

        if (!scene)
            continue;

        (void)DC_TEXT_SET(scene->name, DcStr_Make(name, nameLength));
        length = Sql_ColumnText(statement, 3, text, sizeof(text));
        value = U_strtou64(text, length, 10, &end, &err);

        if (length > 0 && length < sizeof(text) && err == 0 && end == text + length && value <= 0xffff)
            scene->tt = (uint16_t)value;

        length = Sql_ColumnText(statement, 4, lights, sizeof(lights));

        if (length >= sizeof(lights) || (length > 0 && !modelKeepSceneLights(scene, lights, length)))
        {
            Dc_memset(scene, 0, sizeof(*scene));
            kept->unreadable++;
        }
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* a text column into the rules' pool; 0 when it has no room */
static int modelKeepRuleText(ModelKeptRules *rules, SqlStatement *statement, uint32_t column, uint32_t *at,
                             uint32_t *length)
{
    uint32_t room = MODEL_KEEP_RULES_POOL - rules->poolUsed;

    *length = Sql_ColumnText(statement, column, rules->pool + rules->poolUsed, room);

    if (*length >= room)
        return 0;

    *at = rules->poolUsed;
    rules->poolUsed += *length;
    return 1;
}

/* legacy's rules: each row's columns but owner, which holds a key and is never selected */
static DcStatus modelKeepReadRules(SqlDb *db, ModelKept *kept)
{
    ModelKeptRules *rules = &kept->rules;
    char text[MODEL_KEEP_TEXT_MAX];
    SqlStatement *statement;
    ModelKeptRule *row;
    unsigned long long value;
    const char *end;
    uint32_t length;
    SqlStep step;
    int err;

    if (!modelKeepHasTable(db, "rules"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT rid, name, created, status, periodic, timestriggered, conditions, actions FROM rules",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        value = U_strtou64(text, length, 10, &end, &err);

        if (rules->count == MODEL_KEEP_RULES_MAX || length == 0 || length >= sizeof(text) || err != 0 ||
            end != text + length || value == 0 || value > 0xffff)
        {
            rules->dropped++;
            continue;
        }

        row = &rules->rows[rules->count];
        Dc_memset(row, 0, sizeof(*row));
        row->id = (uint16_t)value;

        if (Sql_ColumnText(statement, 1, row->name, sizeof(row->name)) >= sizeof(row->name) ||
            Sql_ColumnText(statement, 2, row->created, sizeof(row->created)) >= sizeof(row->created) ||
            Sql_ColumnText(statement, 3, row->status, sizeof(row->status)) >= sizeof(row->status) ||
            !modelKeepRuleText(rules, statement, 6, &row->conditionsAt, &row->conditionsLength) ||
            !modelKeepRuleText(rules, statement, 7, &row->actionsAt, &row->actionsLength))
        {
            rules->dropped++;
            continue;
        }

        length = Sql_ColumnText(statement, 4, text, sizeof(text));

        if (length > 0 && length < sizeof(text) && text[0] == '-')
            value = 0;
        else
            value = U_strtou64(text, length, 10, &end, &err);

        row->periodicMs = (int32_t)value;
        length = Sql_ColumnText(statement, 5, text, sizeof(text));
        value = U_strtou64(text, length, 10, &end, &err);
        row->timesTriggered = (uint32_t)value;
        rules->count++;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeep_WriteRule(SqlDb *db, const ModelKeepRuleRow *row)
{
    SqlStatement *statement;
    char rid[8];
    char periodic[16];
    char times[12];
    U_SStream ss;

    U_sstream_init(&ss, rid, sizeof(rid));
    U_sstream_put_ulonglong(&ss, row->id);

    if (row->isDeleted)
    {
        if (Sql_Prepare(db, "DELETE FROM rules WHERE rid = ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, rid);
        return modelKeepStepDone(statement);
    }

    U_sstream_init(&ss, periodic, sizeof(periodic));

    if (row->periodicMs < 0)
    {
        U_sstream_put_str(&ss, "-");
        U_sstream_put_ulonglong(&ss, (unsigned long long)(-(int64_t)row->periodicMs));
    }
    else
    {
        U_sstream_put_ulonglong(&ss, (unsigned long long)row->periodicMs);
    }

    U_sstream_init(&ss, times, sizeof(times));
    U_sstream_put_ulonglong(&ss, row->timesTriggered);

    /* a new row with its owner; a kept one's owner left as it is */
    if (row->isNew &&
        Sql_Prepare(db, "INSERT INTO rules (rid, name, created, etag, lasttriggered, owner, status, timestriggered, actions, "
                        "conditions, periodic) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11) ON CONFLICT(rid) DO "
                        "UPDATE SET name = excluded.name, created = excluded.created, etag = excluded.etag, lasttriggered = "
                        "excluded.lasttriggered, owner = excluded.owner, status = excluded.status, timestriggered = "
                        "excluded.timestriggered, actions = excluded.actions, conditions = excluded.conditions, periodic = "
                        "excluded.periodic",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    if (!row->isNew &&
        Sql_Prepare(db, "UPDATE rules SET name = ?2, created = ?3, etag = ?4, lasttriggered = ?5, status = ?7, "
                        "timestriggered = ?8, actions = ?9, conditions = ?10, periodic = ?11 WHERE rid = ?1",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, rid);
    Sql_BindText(statement, 2, row->name);
    Sql_BindText(statement, 3, row->created);
    Sql_BindText(statement, 4, row->etag);
    Sql_BindText(statement, 5, row->lastTriggered);

    if (row->isNew)
        Sql_BindText(statement, 6, row->owner);

    Sql_BindText(statement, 7, row->status);
    Sql_BindText(statement, 8, times);
    Sql_BindText(statement, 9, row->actions);
    Sql_BindText(statement, 10, row->conditions);
    Sql_BindText(statement, 11, periodic);
    return modelKeepStepDone(statement);
}

/* legacy's schedules: each row's id and JSON, into the pool */
static DcStatus modelKeepReadSchedules(SqlDb *db, ModelKept *kept)
{
    ModelKeptSchedules *schedules = &kept->schedules;
    char text[MODEL_KEEP_TEXT_MAX];
    SqlStatement *statement;
    unsigned long long id;
    const char *end;
    uint32_t length;
    uint32_t room;
    SqlStep step;
    int err;

    if (!modelKeepHasTable(db, "schedules"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT id, json FROM schedules", &statement) != DC_OK)
        return DC_ERR_IO;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        id = U_strtou64(text, length, 10, &end, &err);
        room = MODEL_KEEP_SCHEDULES_POOL - schedules->poolUsed;

        if (length == 0 || length >= sizeof(text) || err != 0 || end != text + length || id == 0 || id > 0xffff ||
            schedules->count == MODEL_KEEP_SCHEDULES_MAX)
        {
            schedules->dropped++;
            continue;
        }

        length = Sql_ColumnText(statement, 1, schedules->pool + schedules->poolUsed, room);

        if (length == 0 || length >= room)
        {
            schedules->dropped++;
            continue;
        }

        schedules->ids[schedules->count] = (uint16_t)id;
        schedules->at[schedules->count] = schedules->poolUsed;
        schedules->length[schedules->count] = length;
        schedules->count++;
        schedules->poolUsed += length;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeep_WriteSchedule(SqlDb *db, uint16_t id, const char *json, uint32_t length, int isDeleted)
{
    static char text[2049];
    SqlStatement *statement;
    char key[8];
    U_SStream ss;

    U_sstream_init(&ss, key, sizeof(key));
    U_sstream_put_ulonglong(&ss, id);

    if (isDeleted)
    {
        if (Sql_Prepare(db, "DELETE FROM schedules WHERE id = ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, key);
        return modelKeepStepDone(statement);
    }

    if (length >= sizeof(text) ||
        Sql_Prepare(db, "REPLACE INTO schedules (id, json) VALUES (?1, ?2)", &statement) != DC_OK)
        return DC_ERR_IO;

    Dc_memcpy(text, json, length);
    text[length] = '\0';
    Sql_BindText(statement, 1, key);
    Sql_BindText(statement, 2, text);
    return modelKeepStepDone(statement);
}

uint32_t ModelKeep_SceneLights(const ModelScene *scene, char *out, uint32_t cap)
{
    const ModelSceneLight *light;
    JsonWrite json;
    DcStr text;
    char lid[8];
    U_SStream ss;
    uint32_t i;
    int isColor;

    JsonWrite_Init(&json, out, cap);
    JsonWrite_ArrayBegin(&json);

    /* legacy's QVariantMap: its keys in order */
    for (i = 0; i < scene->lightCount; i++)
    {
        light = &scene->lights[i];
        isColor = !Dc_streq(light->colormode, "none");
        U_sstream_init(&ss, lid, sizeof(lid));
        U_sstream_put_ulonglong(&ss, light->lightId);
        JsonWrite_ObjectBegin(&json);
        JsonWrite_Key(&json, DC_STR("bri"));
        JsonWrite_Int(&json, light->bri);

        if (isColor)
        {
            JsonWrite_Key(&json, DC_STR("cl"));
            JsonWrite_Bool(&json, light->isColorloop);
            JsonWrite_Key(&json, DC_STR("clTime"));
            JsonWrite_Int(&json, light->colorloopTime);
        }

        JsonWrite_Key(&json, DC_STR("cm"));
        JsonWrite_String(&json, DcStr_Bounded(light->colormode, sizeof(light->colormode)));

        if (Dc_streq(light->colormode, "ct"))
        {
            JsonWrite_Key(&json, DC_STR("ct"));
            JsonWrite_Int(&json, light->ct);
        }

        if (Dc_streq(light->colormode, "hs"))
        {
            JsonWrite_Key(&json, DC_STR("ehue"));
            JsonWrite_Int(&json, light->ehue);
        }

        JsonWrite_Key(&json, DC_STR("lid"));
        JsonWrite_String(&json, DcStr_Make(lid, U_sstream_pos(&ss)));
        JsonWrite_Key(&json, DC_STR("on"));
        JsonWrite_Bool(&json, light->on);

        if (Dc_streq(light->colormode, "hs"))
        {
            JsonWrite_Key(&json, DC_STR("sat"));
            JsonWrite_Int(&json, light->sat);
        }

        JsonWrite_Key(&json, DC_STR("tt"));
        JsonWrite_Int(&json, light->tt);

        if (isColor)
        {
            JsonWrite_Key(&json, DC_STR("x"));
            JsonWrite_Int(&json, light->x);
            JsonWrite_Key(&json, DC_STR("y"));
            JsonWrite_Int(&json, light->y);
        }

        JsonWrite_ObjectEnd(&json);
    }

    JsonWrite_ArrayEnd(&json);

    if (JsonWrite_Finish(&json, &text) != DC_OK)
        return 0;

    return text.length;
}

DcStatus ModelKeep_WriteScene(SqlDb *db, const ModelScene *scene)
{
    static char lights[MODEL_KEEP_SCENE_JSON_MAX];
    SqlStatement *statement;
    char gsid[9];
    char gid[7];
    char sid[5];
    char tt[6];
    U_SStream ss;

    /* legacy's "0x" and "%04X%02X", "0x%04X", "0x%02X" */
    U_sstream_init(&ss, gsid, sizeof(gsid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, scene->group, 4, 1);
    U_sstream_put_hex_u64(&ss, scene->id, 2, 1);
    U_sstream_init(&ss, gid, sizeof(gid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, scene->group, 4, 1);
    U_sstream_init(&ss, sid, sizeof(sid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, scene->id, 2, 1);
    U_sstream_init(&ss, tt, sizeof(tt));
    U_sstream_put_ulonglong(&ss, scene->tt);

    if (scene->isDeleted)
    {
        if (Sql_Prepare(db, "DELETE FROM scenes WHERE gsid = ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, gsid);
        return modelKeepStepDone(statement);
    }

    if (ModelKeep_SceneLights(scene, lights, sizeof(lights)) == 0 ||
        Sql_Prepare(db, "REPLACE INTO scenes (gsid, gid, sid, name, transitiontime, lights) VALUES (?1, ?2, ?3, ?4, ?5, ?6)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gsid);
    Sql_BindText(statement, 2, gid);
    Sql_BindText(statement, 3, sid);
    Sql_BindText(statement, 4, DC_TEXT_GET(scene->name).text);
    Sql_BindText(statement, 5, tt);
    Sql_BindText(statement, 6, lights);
    return modelKeepStepDone(statement);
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

/* 1 when sensors has the columns a sensor's row is read by; with write, every column legacy's saveDb
   writes, which its older versions add themselves, as nodes'. */
static int modelKeepHasSensorColumns(SqlDb *db, int write)
{
    SqlStatement *statement;
    const char *sql = "SELECT sid, name, uniqueid, deletedState FROM sensors LIMIT 0";

    if (write)
        sql = "SELECT sid, name, type, modelid, manufacturername, uniqueid, swversion, state, config, fingerprint, "
              "deletedState, mode, lastseen, lastannounced FROM sensors LIMIT 0";

    if (Sql_Prepare(db, sql, &statement) != DC_OK)
        return 0;

    Sql_Finalize(statement);
    return 1;
}

/* 1 for a virtual sensor's type: legacy's CLIP sensors and its Daylight sensor */
static int modelKeepIsVirtualType(const char *type)
{
    return DcStr_StartsWith(DcStr_Bounded(type, MODEL_KEEP_TYPE_MAX), DC_STR("CLIP")) || Dc_streq(type, "Daylight");
}

/* A text column into a DcText field; 0 when it does not fit, the row then left out. */
static int modelKeepTextColumn(SqlStatement *statement, uint32_t column, uint8_t *field, uint32_t size)
{
    char text[MODEL_KEEP_TEXT_MAX + 1];
    uint32_t length = Sql_ColumnText(statement, column, text, sizeof(text));

    return length < sizeof(text) && DcText_Set(field, size, DcStr_Make(text, length)) == DC_OK;
}

/* legacy's virtual sensors (model_virtual.h): each row of a virtual type and deletedState
   "normal", its names, state and config as its JSON is written; a row that does not fit
   counted and left out. */
static DcStatus modelKeepReadVirtuals(SqlDb *db, ModelKept *kept)
{
    ModelKeptVirtual *virtual;
    SqlStatement *statement;
    char text[MODEL_KEEP_TEXT_MAX];
    unsigned long long id;
    const char *end;
    uint32_t length;
    SqlStep step;
    int err;

    if (!modelKeepHasSensorColumns(db, 1))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT sid, type, name, modelid, manufacturername, swversion, uniqueid, state, config FROM "
                        "sensors WHERE deletedState = 'normal' AND (type LIKE 'CLIP%' OR type = 'Daylight')",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        id = U_strtou64(text, length, 10, &end, &err);

        if (kept->virtualCount == MODEL_VIRTUAL_MAX || length == 0 || err != 0 || end != text + length || id == 0 ||
            id > 0xffff)
        {
            kept->virtualsDropped++;
            step = Sql_Step(statement);
            continue;
        }

        virtual = &kept->virtuals[kept->virtualCount];
        Dc_memset(virtual, 0, sizeof(*virtual));
        virtual->id = (uint16_t)id;

        if (!modelKeepTextColumn(statement, 1, virtual->type, sizeof(virtual->type)) ||
            !modelKeepTextColumn(statement, 2, virtual->name, sizeof(virtual->name)) ||
            !modelKeepTextColumn(statement, 3, virtual->modelId, sizeof(virtual->modelId)) ||
            !modelKeepTextColumn(statement, 4, virtual->manufacturer, sizeof(virtual->manufacturer)) ||
            !modelKeepTextColumn(statement, 5, virtual->swVersion, sizeof(virtual->swVersion)) ||
            !modelKeepTextColumn(statement, 6, virtual->uniqueId, sizeof(virtual->uniqueId)) ||
            Sql_ColumnText(statement, 7, virtual->state, sizeof(virtual->state)) >= sizeof(virtual->state) ||
            Sql_ColumnText(statement, 8, virtual->config, sizeof(virtual->config)) >= sizeof(virtual->config))
        {
            kept->virtualsDropped++;
            step = Sql_Step(statement);
            continue;
        }

        kept->virtualCount++;
        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* legacy's sensors (model_rest_id.h): every row's sid, whatever its state, never drawn again,
   as getFreeSensorId reads them; a row of deletedState "normal" kept with its name, by its
   uniqueid, as DB_LoadLegacySensorValue finds one. */
static DcStatus modelKeepReadSensors(SqlDb *db, ModelKept *kept)
{
    char type[MODEL_KEEP_TYPE_MAX + 1];
    char uniqueId[MODEL_KEEP_TEXT_MAX];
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

    if (!modelKeepHasSensorColumns(db, 0))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT sid, uniqueid, deletedState, name, type FROM sensors", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        id = U_strtou64(text, length, 10, &end, &err);

        if (length == 0 || err != 0 || end != text + length || id == 0 || id > 0xffff)
        {
            step = Sql_Step(statement);
            continue;
        }

        ModelRestIds_Use(&kept->sensors, (uint32_t)id);
        (void)Sql_ColumnText(statement, 1, uniqueId, sizeof(uniqueId));
        (void)Sql_ColumnText(statement, 2, text, sizeof(text));
        length = Sql_ColumnText(statement, 3, name, sizeof(name));
        (void)Sql_ColumnText(statement, 4, type, sizeof(type));

        /* a name too long for a sensor's is left out: its type and id then name it */
        if (length > MODEL_REST_NAME_MAX)
            length = 0;

        /* a virtual sensor's is no sub-device's, whatever its uniqueid looks like (the Daylight
           sensor's is the gateway's mac and -01) */
        if (Dc_streq(text, "normal") && !modelKeepIsVirtualType(type) &&
            ModelUid_ParseSubDevice(uniqueId, &ieee, &endpoint, &hasCluster, &cluster) == DC_OK)
            (void)ModelRestIds_Keep(&kept->sensors, ieee, endpoint, hasCluster, cluster, (uint16_t)id,
                                    DcStr_Make(name, length));

        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* The sensor id an address names, /sensors/<id>/...; 0 when it names none or a uniqueid. */
static uint32_t modelKeepRuleSensor(const char *address, uint32_t length)
{
    static const char prefix[] = "/sensors/";
    unsigned long long id;
    const char *end;
    uint32_t digits = 0;
    int err;

    if (length <= sizeof(prefix) - 1 || !DcStr_StartsWith(DcStr_Make(address, length), DC_STR(prefix)))
        return 0;

    address += sizeof(prefix) - 1;
    length -= (uint32_t)(sizeof(prefix) - 1);

    while (digits < length && address[digits] != '/')
        digits++;

    id = U_strtou64(address, digits, 10, &end, &err);

    if (digits == 0 || err != 0 || end != address + digits || id > 0xffff)
        return 0;

    return (uint32_t)id;
}

/* Every sensor id a rule's condition names, never drawn again, as legacy's getFreeSensorId
   counts them: its rule may outlive the sensor, whose row legacy deletes. Only the conditions
   are read; a rule's owner is a key. A row that does not parse is counted. */
static DcStatus modelKeepReadRuleSensors(SqlDb *db, ModelKept *kept)
{
    char text[MODEL_KEEP_RULE_TEXT_MAX];
    char address[MODEL_KEEP_RULE_ADDRESS_MAX];
    cj_token tokens[MODEL_KEEP_RULE_TOKENS];
    SqlStatement *statement;
    cj_token_ref conditions;
    cj_token_ref ref;
    JsonParse json;
    uint32_t length;
    uint32_t id;
    uint32_t i;
    SqlStep step;

    if (Sql_Prepare(db, "SELECT conditions FROM rules", &statement) != DC_OK)
        return DC_OK;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        step = Sql_Step(statement);

        if (length >= sizeof(text) ||
            JsonParse_Document(&json, text, length, tokens, MODEL_KEEP_RULE_TOKENS) != DC_OK ||
            !JsonParse_IsArray(&json, 0))
        {
            kept->rulesUnreadable++;
            continue;
        }

        conditions = 0;

        for (i = 0; i < JsonParse_Count(&json, conditions); i++)
        {
            ref = JsonParse_Member(&json, JsonParse_Element(&json, conditions, i), "address");

            if (ref == JSON_PARSE_NONE || !JsonParse_String(&json, ref, address, sizeof(address)))
                continue;

            id = modelKeepRuleSensor(address, Dc_strnlen(address, sizeof(address)));

            if (id != 0)
                ModelRestIds_Use(&kept->sensors, id);
        }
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

    if (!modelKeepHasTable(db, "net_child") || !modelKeepHasTable(db, "net_keypair"))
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
            status = modelKeepReadPin(db, device, id);

        out->count++;
    }

    Sql_Finalize(statement);

    if (status == DC_OK && step != SQL_STEP_DONE)
        status = DC_ERR_IO;

    if (status == DC_OK)
        status = modelKeepReadGroups(db, out);

    if (status == DC_OK)
        status = modelKeepReadScenes(db, out);

    if (status == DC_OK)
        status = modelKeepReadSchedules(db, out);

    if (status == DC_OK)
        status = modelKeepReadRules(db, out);

    if (status == DC_OK)
        status = modelKeepReadNodes(db, out);

    if (status == DC_OK)
        status = modelKeepReadLights(db, out);

    if (status == DC_OK)
        status = modelKeepReadSensors(db, out);

    if (status == DC_OK)
        status = modelKeepReadRuleSensors(db, out);

    if (status == DC_OK)
        status = modelKeepReadVirtuals(db, out);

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

    if (modelKeepStepDone(statement) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db,
                    "INSERT INTO devices (mac, nwk, timestamp) SELECT ?1, ?2, strftime('%s','now') "
                    "WHERE NOT EXISTS (SELECT 1 FROM devices WHERE mac = ?1)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, mac);
    Sql_BindInt64(statement, 2, networkAddress);
    return modelKeepStepDone(statement);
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

    if (modelKeepStepDone(statement) != DC_OK)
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
    return modelKeepStepDone(statement);
}

/* An item of the device's own, as a row of dev_resource_items: its value in decimal, its
   time in milliseconds as legacy's DB_StoreDeviceItem writes it; none when it holds the same. */
static DcStatus modelKeepWriteDeviceItem(SqlDb *db, const char *mac, const char *item, int64_t value)
{
    SqlStatement *statement;
    char text[24];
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
    return modelKeepStepDone(statement);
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
    return modelKeepStepDone(statement);
}

/* Its device_gui row: inserted where it has none, as legacy's load joins by it, at 0, 0
   unless placed; else p4's bit set or cleared, and the coordinates only of a place, so a
   row of legacy's GUI keeps its own; written only when that changes something. */
static DcStatus modelKeepWritePin(SqlDb *db, const char *mac, const ModelKeptDevice *device)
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

    if (device->isPinned)
    {
        Sql_BindInt64(statement, 2, MODEL_KEEP_GUI_PINNED);
        Sql_BindInt64(statement, 3, device->pinX);
        Sql_BindInt64(statement, 4, device->pinY);
    }

    return modelKeepStepDone(statement);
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
    return modelKeepStepDone(statement);
}

/* A light's nodes row as legacy's saveDb writes one, where none is or where a deleted one
   is: one there is never replaced, as legacy keeps more in it than p4 does (ritems). */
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

    if (modelKeepStepDone(statement) != DC_OK)
        return DC_ERR_IO;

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
    return modelKeepStepDone(statement);
}

DcStatus ModelKeep_WriteGroupRow(SqlDb *db, const ModelGroup *group)
{
    SqlStatement *statement;
    char gid[7];
    U_SStream ss;
    DcStr type = DC_TEXT_GET(group->type);
    DcStr className = DC_TEXT_GET(group->className);

    if (type.length == 0)
        type = DC_STR("LightGroup");

    if (className.length == 0)
        className = DC_STR("Other");

    /* legacy's "0x%04X" */
    U_sstream_init(&ss, gid, sizeof(gid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, group->address, 4, 1);

    if (Sql_Prepare(db,
                    "INSERT INTO groups (gid, name, state, mids, devicemembership, lightsequence, hidden, type, class, "
                    "uniqueid) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10) ON CONFLICT(gid) DO UPDATE SET "
                    "name = excluded.name, state = excluded.state, mids = excluded.mids, devicemembership = "
                    "excluded.devicemembership, lightsequence = excluded.lightsequence, hidden = excluded.hidden, "
                    "type = excluded.type, class = excluded.class, uniqueid = excluded.uniqueid",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->name).text);

    if (group->isDeleted)
        Sql_BindText(statement, 3, "deleted");
    else
        Sql_BindText(statement, 3, "normal");

    Sql_BindText(statement, 4, DC_TEXT_GET(group->multiDeviceIds).text);
    Sql_BindText(statement, 5, DC_TEXT_GET(group->deviceMembership).text);
    Sql_BindText(statement, 6, DC_TEXT_GET(group->lightSequence).text);

    if (group->isHidden)
        Sql_BindText(statement, 7, "true");
    else
        Sql_BindText(statement, 7, "false");

    Sql_BindText(statement, 8, type.text);
    Sql_BindText(statement, 9, className.text);
    Sql_BindText(statement, 10, DC_TEXT_GET(group->uniqueId).text);

    if (modelKeepStepDone(statement) != DC_OK)
        return DC_ERR_IO;

    /* a deleted group's scenes deleted with it, as legacy's saveDb deletes them */
    if (!group->isDeleted || !modelKeepHasTable(db, "scenes"))
        return DC_OK;

    if (Sql_Prepare(db, "DELETE FROM scenes WHERE gid = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    return modelKeepStepDone(statement);
}

/* A sensor's sensors row as legacy's saveDb writes one, where none of deletedState "normal" is:
   one there is never replaced, as legacy keeps more in it than p4 does. Its state and config
   are legacy's older keeping, the items' rows holding them now (keep-parity.md), and mode
   legacy's default, 1. */
static DcStatus modelKeepWriteSensor(SqlDb *db, const ModelKeptDevice *device, const ModelKeptRestId *sensor)
{
    char uniqueId[MODEL_UID_MAX];
    char id[8];
    char name[MODEL_REST_NAME_MAX + 1];
    SqlStatement *statement;
    U_SStream ss;
    DcStr text = DC_TEXT_GET(sensor->entry.name);

    ModelUid_SubDevice(device->ieee, sensor->entry.endpoint, sensor->entry.hasCluster, sensor->entry.cluster,
                       uniqueId);
    U_sstream_init(&ss, id, sizeof(id));
    U_sstream_put_ulonglong(&ss, sensor->entry.id);
    Dc_memcpy(name, text.text, text.length);
    name[text.length] = '\0';

    if (Sql_Prepare(db,
                    "INSERT INTO sensors (sid, name, type, modelid, manufacturername, uniqueid, swversion, state, "
                    "config, fingerprint, deletedState, mode, lastseen, lastannounced) SELECT ?1, ?2, ?3, ?4, ?5, ?6, "
                    "'', '{}', '{}', '', 'normal', '1', '', '' WHERE NOT EXISTS (SELECT 1 FROM sensors WHERE "
                    "uniqueid = ?6 AND deletedState = 'normal') AND NOT EXISTS (SELECT 1 FROM sensors WHERE sid = ?1)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, id);
    Sql_BindText(statement, 2, name);
    Sql_BindText(statement, 3, DC_TEXT_GET(sensor->type).text);
    Sql_BindText(statement, 4, DC_TEXT_GET(device->model).text);
    Sql_BindText(statement, 5, DC_TEXT_GET(device->manufacturer).text);
    Sql_BindText(statement, 6, uniqueId);

    if (modelKeepStepDone(statement) != DC_OK)
        return DC_ERR_IO;

    /* its name, a client's rename, as legacy's saveDb writes it, which legacy reads back */
    if (name[0] == '\0')
        return DC_OK;

    if (Sql_Prepare(db, "UPDATE sensors SET name = ?2 WHERE uniqueid = ?1 AND deletedState = 'normal' AND name IS NOT ?2",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, uniqueId);
    Sql_BindText(statement, 2, name);
    return modelKeepStepDone(statement);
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
    return modelKeepStepDone(statement);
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
        status = modelKeepStepDone(statement);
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
        status = modelKeepStepDone(statement);
    }

    return status;
}

/* A group of the device's, as legacy's REPLACE INTO leaves it: its row when there is none
   of its gid; a deleted row of its gid made normal, with its name and uniqueid; else its
   uniqueid put right. A row's other columns are left as they are. */
static DcStatus modelKeepWriteGroup(SqlDb *db, const ModelGroup *group)
{
    SqlStatement *statement;
    char gid[7];
    U_SStream ss;

    /* legacy's "0x%04X" */
    U_sstream_init(&ss, gid, sizeof(gid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, group->address, 4, 1);

    if (Sql_Prepare(db,
                    "INSERT INTO groups (gid, name, state, mids, devicemembership, lightsequence, hidden, type, class, "
                    "uniqueid) SELECT ?1, ?2, 'normal', '', '', '', 'false', 'LightGroup', 'Other', ?3 "
                    "WHERE NOT EXISTS (SELECT 1 FROM groups WHERE gid = ?1)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->name).text);
    Sql_BindText(statement, 3, DC_TEXT_GET(group->uniqueId).text);

    if (modelKeepStepDone(statement) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db, "UPDATE groups SET state = 'normal', name = ?2 WHERE gid = ?1 AND state = 'deleted'",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->name).text);

    if (modelKeepStepDone(statement) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db, "UPDATE groups SET uniqueid = ?2 WHERE gid = ?1 AND uniqueid IS NOT ?2", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->uniqueId).text);
    return modelKeepStepDone(statement);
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
        status = modelKeepStepDone(statement);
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
        status = modelKeepStepDone(statement);
    }

    /* its sensors' rows, as deleteDeviceDb's DELETE FROM sensors WHERE uniqueid LIKE '<mac>%' */
    if (status == DC_OK && modelKeepHasSensorColumns(db, 0))
    {
        if (Sql_Prepare(db, "DELETE FROM sensors WHERE uniqueid LIKE ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, pattern);
        status = modelKeepStepDone(statement);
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
        status = modelKeepWritePin(db, mac, device);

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
        status = modelKeepWriteGroup(db, &device->groups[i]);

    for (i = 0; i < device->restIdCount && status == DC_OK; i++)
    {
        if (device->restIds[i].isLight && modelKeepHasLightColumns(db))
            status = modelKeepWriteLight(db, device, &device->restIds[i].entry);
        else if (!device->restIds[i].isLight && modelKeepHasSensorColumns(db, 1))
            status = modelKeepWriteSensor(db, device, &device->restIds[i]);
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

/* A row's JSON object, merged: each member it has kept as written but where an item of the
   write takes its key, the write's items of isConfig added, all in a QMap's order of their
   keys, as legacy's Json::serialize writes a QVariantMap. 0 when it does not fit out. */
static int modelKeepMergeJson(const char *json, const ModelKeptVirtualWrite *virtual, int isConfig, char *out,
                              uint32_t cap)
{
    JsonParseToken tokens[MODEL_KEEP_MERGE_TOKENS];
    DcStr keys[MODEL_KEEP_MERGE_MAX];
    DcStr values[MODEL_KEEP_MERGE_MAX];
    JsonParseRef key = JSON_PARSE_NONE;
    JsonParseRef value;
    JsonParse parse;
    JsonWrite write;
    DcStr text;
    DcStr swap;
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;

    if (json[0] != '\0' && JsonParse_Document(&parse, json, Dc_strnlen(json, MODEL_KEEP_VIRTUAL_JSON_MAX), tokens,
                                              MODEL_KEEP_MERGE_TOKENS) == DC_OK &&
        JsonParse_IsObject(&parse, 0))
    {
        while ((key = JsonParse_NextMember(&parse, 0, key, &value)) != JSON_PARSE_NONE && count < MODEL_KEEP_MERGE_MAX)
        {
            keys[count] = JsonParse_Raw(&parse, key);
            values[count] = JsonParse_Extent(&parse, value);
            count++;
        }
    }

    for (i = 0; i < virtual->count; i++)
    {
        if (virtual->items[i].isConfig != (uint8_t)(isConfig != 0))
            continue;

        text = DcStr_Bounded(virtual->items[i].key, MODEL_KEEP_VIRTUAL_KEY_MAX);

        for (j = 0; j < count && !DcStr_Equal(keys[j], text); j++)
        {
        }

        if (j == MODEL_KEEP_MERGE_MAX)
            return 0;

        keys[j] = text;
        values[j] = DcStr_Bounded(virtual->items[i].json, MODEL_KEEP_VIRTUAL_VALUE_MAX);

        if (j == count)
            count++;
    }

    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && JsonWrite_KeyCompare(keys[j - 1], keys[j]) > 0; j--)
        {
            swap = keys[j];
            keys[j] = keys[j - 1];
            keys[j - 1] = swap;
            swap = values[j];
            values[j] = values[j - 1];
            values[j - 1] = swap;
        }
    }

    JsonWrite_Init(&write, out, cap);
    JsonWrite_ObjectBegin(&write);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(&write, keys[i]);
        JsonWrite_Raw(&write, values[i]);
    }

    JsonWrite_ObjectEnd(&write);
    return JsonWrite_Finish(&write, &text) == DC_OK;
}

DcStatus ModelKeep_WriteVirtual(SqlDb *db, const ModelKeptVirtualWrite *virtual)
{
    char before[2][MODEL_KEEP_VIRTUAL_JSON_MAX];
    char after[2][MODEL_KEEP_VIRTUAL_JSON_MAX];
    char id[8];
    SqlStatement *statement;
    U_SStream ss;
    SqlStep step;
    int isRow;

    if (!modelKeepHasSensorColumns(db, 1))
        return DC_OK;

    U_sstream_init(&ss, id, sizeof(id));
    U_sstream_put_ulonglong(&ss, virtual->id);
    before[0][0] = '\0';
    before[1][0] = '\0';

    if (Sql_Prepare(db, "SELECT state, config FROM sensors WHERE sid = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, id);
    step = Sql_Step(statement);
    isRow = step == SQL_STEP_ROW;

    /* JSON longer than a row's room: left as it is rather than cut */
    if (isRow && (Sql_ColumnText(statement, 0, before[0], sizeof(before[0])) >= sizeof(before[0]) ||
                  Sql_ColumnText(statement, 1, before[1], sizeof(before[1])) >= sizeof(before[1])))
    {
        Sql_Finalize(statement);
        return DC_ERR_NO_SPACE;
    }

    Sql_Finalize(statement);

    if (!modelKeepMergeJson(before[0], virtual, 0, after[0], sizeof(after[0])) ||
        !modelKeepMergeJson(before[1], virtual, 1, after[1], sizeof(after[1])))
        return DC_ERR_NO_SPACE;

    if (isRow)
    {
        if (Sql_Prepare(db, "UPDATE sensors SET name = ?2, state = ?3, config = ?4 WHERE sid = ?1", &statement) !=
            DC_OK)
            return DC_ERR_IO;
    }
    else if (Sql_Prepare(db,
                         "INSERT INTO sensors (sid, name, state, config, type, modelid, manufacturername, uniqueid, "
                         "swversion, fingerprint, deletedState, mode, lastseen, lastannounced) VALUES (?1, ?2, ?3, ?4, "
                         "?5, ?6, ?7, ?8, ?9, '', 'normal', '1', '', '')",
                         &statement) != DC_OK)
    {
        return DC_ERR_IO;
    }

    Sql_BindText(statement, 1, id);
    Sql_BindText(statement, 2, DC_TEXT_GET(virtual->name).text);
    Sql_BindText(statement, 3, after[0]);
    Sql_BindText(statement, 4, after[1]);

    if (!isRow)
    {
        Sql_BindText(statement, 5, DC_TEXT_GET(virtual->type).text);
        Sql_BindText(statement, 6, DC_TEXT_GET(virtual->modelId).text);
        Sql_BindText(statement, 7, DC_TEXT_GET(virtual->manufacturer).text);
        Sql_BindText(statement, 8, DC_TEXT_GET(virtual->uniqueId).text);
        Sql_BindText(statement, 9, DC_TEXT_GET(virtual->swVersion).text);
    }

    return modelKeepStepDone(statement);
}

DcStatus ModelKeep_DeleteSensor(SqlDb *db, uint16_t id)
{
    char text[8];
    SqlStatement *statement;
    U_SStream ss;

    if (!modelKeepHasSensorColumns(db, 0))
        return DC_OK;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);

    if (Sql_Prepare(db, "DELETE FROM sensors WHERE sid = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, text);
    return modelKeepStepDone(statement);
}
