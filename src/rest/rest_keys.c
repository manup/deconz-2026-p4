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
#include "rest_keys.h"

int RestKeys_Has(const RestKeys *keys, DcStr key)
{
    uint32_t i;

    for (i = 0; key.length > 0 && i < keys->count; i++)
    {
        if (DcStr_Equal(DcStr_Bounded(keys->keys[i].apikey, REST_KEY_TEXT_MAX), key))
            return 1;
    }

    return 0;
}

void RestKeys_Make(const uint8_t random[5], char *out)
{
    static const char hex[] = "0123456789ABCDEF";
    uint32_t i;

    for (i = 0; i < 5; i++)
    {
        out[2 * i] = hex[random[i] >> 4];
        out[2 * i + 1] = hex[random[i] & 0x0f];
    }

    out[REST_KEY_MADE_LENGTH] = '\0';
}

static int restKeysCopy(char *out, uint32_t cap, DcStr text)
{
    if (text.length >= cap)
        return 0;

    Dc_memcpy(out, text.text, text.length);
    out[text.length] = '\0';
    return 1;
}

DcStatus RestKeys_Add(RestKeys *keys, DcStr key, DcStr devicetype, DcStr createdate)
{
    RestKey *added;

    if (key.length == 0)
        return DC_ERR_INVALID;

    if (keys->count == REST_KEYS_MAX)
        return DC_ERR_NO_SPACE;

    added = &keys->keys[keys->count];

    if (!restKeysCopy(added->apikey, REST_KEY_TEXT_MAX, key) ||
        !restKeysCopy(added->devicetype, REST_KEY_TYPE_MAX, devicetype) ||
        !restKeysCopy(added->createdate, REST_KEY_DATE_MAX, createdate))
        return DC_ERR_NO_SPACE;

    keys->count++;
    return DC_OK;
}

DcStatus RestKeys_Read(SqlDb *db, RestKeys *keys)
{
    char apikey[REST_KEY_TEXT_MAX];
    char devicetype[REST_KEY_TYPE_MAX];
    char createdate[REST_KEY_DATE_MAX];
    SqlStatement *statement = 0;
    SqlStep step;

    Dc_memset(keys, 0, sizeof(*keys));

    /* a zll.db legacy never wrote has no such table: no keys */
    if (Sql_Prepare(db, "SELECT apikey, devicetype, createdate FROM auth", &statement) != DC_OK)
        return DC_OK;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        apikey[0] = '\0';
        devicetype[0] = '\0';
        createdate[0] = '\0';
        Sql_ColumnText(statement, 0, apikey, sizeof(apikey));
        Sql_ColumnText(statement, 1, devicetype, sizeof(devicetype));
        Sql_ColumnText(statement, 2, createdate, sizeof(createdate));

        if (RestKeys_Add(keys, DcStr_Bounded(apikey, sizeof(apikey)), DcStr_Bounded(devicetype, sizeof(devicetype)),
                         DcStr_Bounded(createdate, sizeof(createdate))) != DC_OK)
            keys->refused++;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_INVALID;

    return DC_OK;
}

DcStatus RestKeys_Write(SqlDb *db, const RestKey *key)
{
    SqlStatement *statement = 0;
    DcStatus status = DC_OK;

    if (Sql_Exec(db, "CREATE TABLE IF NOT EXISTS auth (apikey TEXT PRIMARY KEY, devicetype TEXT, createdate TEXT, "
                     "lastusedate TEXT, useragent TEXT)") != DC_OK ||
        Sql_Prepare(db, "INSERT OR IGNORE INTO auth (apikey, devicetype, createdate, lastusedate, useragent) "
                        "VALUES (?1, ?2, ?3, ?3, '')", &statement) != DC_OK)
        return DC_ERR_INVALID;

    if (Sql_BindText(statement, 1, key->apikey) != DC_OK || Sql_BindText(statement, 2, key->devicetype) != DC_OK ||
        Sql_BindText(statement, 3, key->createdate) != DC_OK || Sql_Step(statement) != SQL_STEP_DONE)
        status = DC_ERR_INVALID;

    Sql_Finalize(statement);
    return status;
}
