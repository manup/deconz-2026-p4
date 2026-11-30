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
#include "u_sstream_ex.h"

#define MODEL_KEEP_CONFIG_VALUE_MAX 24

/* config2's value of key as a number of digits in base, 0 when there is none or it is no such number */
static uint64_t modelKeepConfigNumber(SqlDb *db, const char *key, unsigned base, uint32_t digits)
{
    char text[MODEL_KEEP_CONFIG_VALUE_MAX];
    SqlStatement *statement;
    unsigned long long value = 0;
    const char *end = text;
    uint32_t length;
    int err = 1;

    if (Sql_Prepare(db, "SELECT value FROM config2 WHERE key = ?1", &statement) != DC_OK)
        return 0;

    Sql_BindText(statement, 1, key);

    if (Sql_Step(statement) == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));

        if (length > 0 && length < sizeof(text) && (digits == 0 || length == digits))
            value = U_strtou64(text, length, base, &end, &err);

        if (err != 0 || end != text + length)
            value = 0;
    }

    Sql_Finalize(statement);
    return value;
}

DcStatus ModelKeepInner_ReadConfig(SqlDb *db, ModelKept *kept)
{
    uint64_t allGroup;

    if (!ModelKeepInner_HasTable(db, "config2"))
        return DC_OK;

    allGroup = modelKeepConfigNumber(db, "group0", 10, 0);

    if (allGroup > 0 && allGroup < 0xfff8)
        kept->allGroup = (uint16_t)allGroup;

    kept->bridgeId = modelKeepConfigNumber(db, "bridgeid", 16, 16);
    return DC_OK;
}
