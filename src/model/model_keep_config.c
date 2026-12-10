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
#include "model_keep.h"
#include "model_keep_inner.h"
#include "u_sstream_ex.h"

#define MODEL_KEEP_BRIDGE_ID_DIGITS 16
#define MODEL_KEEP_UUID_LENGTH (MODEL_UUID_SIZE - 1)

/* config2's value of key into out, its length in *length: 0 when there is no such row or it does
   not fit; DC_ERR_IO when the read failed */
static DcStatus modelKeepConfigValue(SqlDb *db, const char *key, char *out, uint32_t cap, uint32_t *length)
{
    SqlStatement *statement;
    SqlStep step;

    *length = 0;

    if (Sql_Prepare(db, "SELECT value FROM config2 WHERE key = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, key);
    step = Sql_Step(statement);

    if (step == SQL_STEP_ROW)
    {
        *length = Sql_ColumnText(statement, 0, out, cap);

        if (*length >= cap)
            *length = 0;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_ROW && step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* text of length as a number in base, all of it; 0 when it is none */
static uint64_t modelKeepConfigNumber(const char *text, uint32_t length, unsigned base)
{
    unsigned long long value;
    const char *end;
    int err;

    value = U_strtou64(text, length, base, &end, &err);

    if (err != 0 || end != text + length)
        return 0;

    return value;
}

/* a uuid's 36 characters, hex digits and its four dashes, kept into out; braces around it, as
   deCONZ v2 may keep it, left out; out empty when it is none */
static void modelKeepConfigUuid(const char *text, uint32_t length, char *out)
{
    uint32_t i;
    char c;
    int isDash;

    out[0] = '\0';

    if (length == MODEL_KEEP_UUID_LENGTH + 2 && text[0] == '{' && text[length - 1] == '}')
    {
        text++;
        length -= 2;
    }

    if (length != MODEL_KEEP_UUID_LENGTH)
        return;

    for (i = 0; i < length; i++)
    {
        c = text[i];
        isDash = i == 8 || i == 13 || i == 18 || i == 23;

        if (isDash != (c == '-') ||
            (!isDash && !((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))))
            return;
    }

    Dc_memcpy(out, text, length);
    out[length] = '\0';
}

DcStatus ModelKeepInner_ReadConfig(SqlDb *db, ModelKept *kept)
{
    char text[MODEL_KEEP_TEXT_MAX];
    uint64_t allGroup;
    uint32_t length;

    if (!ModelKeepInner_HasTable(db, "config2"))
        return DC_OK;

    if (modelKeepConfigValue(db, "group0", text, sizeof(text), &length) != DC_OK)
        return DC_ERR_IO;

    allGroup = modelKeepConfigNumber(text, length, 10);

    if (allGroup > 0 && allGroup < 0xfff8)
        kept->allGroup = (uint16_t)allGroup;

    if (modelKeepConfigValue(db, "bridgeid", text, sizeof(text), &length) != DC_OK)
        return DC_ERR_IO;

    if (length == MODEL_KEEP_BRIDGE_ID_DIGITS)
        kept->bridgeId = modelKeepConfigNumber(text, length, 16);

    if (modelKeepConfigValue(db, "uuid", text, sizeof(text), &length) != DC_OK)
        return DC_ERR_IO;

    modelKeepConfigUuid(text, length, kept->uuid);
    return DC_OK;
}
