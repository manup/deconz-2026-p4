/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_zcl.h"
#include "dc_mem.h"
#include "u_bstream_ex.h"

#define MODEL_ZCL_TYPE_OCTET_STRING 0x41
#define MODEL_ZCL_TYPE_LONG_OCTET_STRING 0x43
#define MODEL_ZCL_TYPE_LONG_STRING 0x44
#define MODEL_ZCL_STRING_INVALID 0xff       /* a string's length octet for "no value" (2.6.2.10) */

/* The length a request took, 0 when it did not fit. */
static uint32_t modelZclLength(U_BStream *bs)
{
    if (bs->status != U_BSTREAM_OK)
        return 0;

    return (uint32_t)U_bstream_pos(bs);
}

DcStatus ModelZcl_ParseHeader(const uint8_t *asdu, uint32_t length, ModelZclHeader *header)
{
    U_BStream bs;
    ModelZclHeader read;

    U_bstream_init_read(&bs, asdu, length);
    read.frameControl = U_bstream_get_u8(&bs);
    read.manufacturerCode = 0;

    if (read.frameControl & MODEL_ZCL_FC_MANUFACTURER)
        read.manufacturerCode = U_bstream_get_u16_le(&bs);

    read.sequence = U_bstream_get_u8(&bs);
    read.command = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    read.payloadOffset = (uint32_t)U_bstream_pos(&bs);
    *header = read;
    return DC_OK;
}

uint32_t ModelZcl_ReadAttributes(uint8_t sequence, const uint16_t *ids, uint32_t count, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, 0x00);
    U_bstream_put_u8(&bs, sequence);
    U_bstream_put_u8(&bs, MODEL_ZCL_READ_ATTRIBUTES);

    for (i = 0; i < count; i++)
        U_bstream_put_u16_le(&bs, ids[i]);

    return modelZclLength(&bs);
}

/* a frame's header, client to server, profile-wide, with no default response */
static void modelZclRequestHeader(U_BStream *bs, uint8_t sequence, uint16_t mf, uint8_t command)
{
    if (mf == 0)
    {
        U_bstream_put_u8(bs, MODEL_ZCL_FC_NO_DEFAULT_RESPONSE);
    }
    else
    {
        U_bstream_put_u8(bs, MODEL_ZCL_FC_NO_DEFAULT_RESPONSE | MODEL_ZCL_FC_MANUFACTURER);
        U_bstream_put_u16_le(bs, mf);
    }

    U_bstream_put_u8(bs, sequence);
    U_bstream_put_u8(bs, command);
}

uint32_t ModelZcl_ChangeLength(uint8_t type)
{
    if (type >= 0x20 && type <= 0x2f)
        return (uint32_t)(type & 0x07) + 1;

    if (type == 0x38)
        return 2;

    if (type == 0x39 || (type >= 0xe0 && type <= 0xe2))
        return 4;

    if (type == 0x3a)
        return 8;

    return 0;
}

uint32_t ModelZcl_ReadReportingConfig(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count,
                                      uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    if (count > MODEL_ZCL_REPORTING_MAX)
        return 0;

    U_bstream_init(&bs, out, cap);
    modelZclRequestHeader(&bs, sequence, mf, MODEL_ZCL_READ_REPORTING_CONFIG);

    for (i = 0; i < count; i++)
    {
        U_bstream_put_u8(&bs, 0x00);
        U_bstream_put_u16_le(&bs, ids[i]);
    }

    return modelZclLength(&bs);
}

uint32_t ModelZcl_ConfigureReporting(uint8_t sequence, uint16_t mf, const ModelZclReporting *records,
                                     uint32_t count, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t change;
    uint32_t i;
    uint32_t j;

    if (count > MODEL_ZCL_REPORTING_MAX)
        return 0;

    U_bstream_init(&bs, out, cap);
    modelZclRequestHeader(&bs, sequence, mf, MODEL_ZCL_CONFIGURE_REPORTING);

    for (i = 0; i < count; i++)
    {
        U_bstream_put_u8(&bs, 0x00);
        U_bstream_put_u16_le(&bs, records[i].attributeId);
        U_bstream_put_u8(&bs, records[i].type);
        U_bstream_put_u16_le(&bs, records[i].minInterval);
        U_bstream_put_u16_le(&bs, records[i].maxInterval);
        change = ModelZcl_ChangeLength(records[i].type);

        for (j = 0; j < change; j++)
            U_bstream_put_u8(&bs, (uint8_t)(records[i].change >> (8 * j)));
    }

    return modelZclLength(&bs);
}

uint32_t ModelZcl_ParseReportingConfig(const uint8_t *payload, uint32_t length, ModelZclReporting *out,
                                       uint32_t max)
{
    U_BStream bs;
    ModelZclReporting *record;
    uint32_t count = 0;
    uint32_t change;
    uint32_t i;

    U_bstream_init_read(&bs, payload, length);

    while (count < max && U_bstream_fits(&bs, 4))
    {
        record = &out[count];
        Dc_memset(record, 0, sizeof(*record));
        record->status = U_bstream_get_u8(&bs);
        record->direction = U_bstream_get_u8(&bs);
        record->attributeId = U_bstream_get_u16_le(&bs);

        /* a failed record is its status, direction and identifier only */
        if (record->status != MODEL_ZCL_SUCCESS)
        {
            count++;
            continue;
        }

        if (!U_bstream_fits(&bs, 5))
            break;

        record->type = U_bstream_get_u8(&bs);
        record->minInterval = U_bstream_get_u16_le(&bs);
        record->maxInterval = U_bstream_get_u16_le(&bs);
        change = ModelZcl_ChangeLength(record->type);

        if (!U_bstream_fits(&bs, change))
            break;

        for (i = 0; i < change; i++)
            record->change |= (uint64_t)U_bstream_get_u8(&bs) << (8 * i);

        count++;
    }

    return count;
}

/* Table 2-18's fixed lengths; 0 for a type of no fixed length or none known. */
static uint32_t modelZclFixedLength(uint8_t type)
{
    if (type >= 0x08 && type <= 0x0f)
        return (uint32_t)(type - 0x07);         /* data8 to data64 */

    if (type == 0x10)
        return 1;                               /* boolean */

    if ((type >= 0x18 && type <= 0x1f) || (type >= 0x20 && type <= 0x27) || (type >= 0x28 && type <= 0x2f))
        return (uint32_t)(type & 0x07) + 1;     /* bitmaps, unsigned and signed integers */

    if (type == 0x30 || type == 0x31)
        return (uint32_t)(type - 0x2f);         /* enum8, enum16 */

    if (type == 0x38)
        return 2;

    if (type == 0x39 || (type >= 0xe0 && type <= 0xe2))
        return 4;                               /* single, time of day, date, UTC */

    if (type == 0x3a || type == 0xf0)
        return 8;                               /* double, IEEE address */

    if (type == 0xe8 || type == 0xe9)
        return 2;                               /* cluster and attribute identifiers */

    if (type == 0xea)
        return 4;                               /* BACnet OID */

    if (type == 0xf1)
        return 16;                              /* 128-bit security key */

    return 0;
}

uint32_t ModelZcl_ValueLength(uint8_t type, const uint8_t *value, uint32_t avail)
{
    U_BStream bs;
    uint32_t length = modelZclFixedLength(type);
    uint32_t n;

    U_bstream_init_read(&bs, value, avail);

    if (type == MODEL_ZCL_TYPE_OCTET_STRING || type == MODEL_ZCL_TYPE_STRING)
    {
        n = U_bstream_get_u8(&bs);
        length = 1;

        if (n != MODEL_ZCL_STRING_INVALID)
            length += n;
    }
    else if (type == MODEL_ZCL_TYPE_LONG_OCTET_STRING || type == MODEL_ZCL_TYPE_LONG_STRING)
    {
        n = U_bstream_get_u16_le(&bs);
        length = 2;

        if (n != 0xffff)
            length += n;
    }

    if (bs.status != U_BSTREAM_OK || length == 0 || length > avail)
        return 0;

    return length;
}

DcStatus ModelZcl_ParseReadResponse(const uint8_t *payload, uint32_t length, ModelZclRecord *out, uint32_t max,
                                    uint32_t *count)
{
    U_BStream bs;
    ModelZclRecord record;
    uint32_t records = 0;
    uint32_t valueLength;

    U_bstream_init_read(&bs, payload, length);

    while (U_bstream_remaining(&bs) > 0)
    {
        Dc_memset(&record, 0, sizeof(record));
        record.attributeId = U_bstream_get_u16_le(&bs);
        record.status = U_bstream_get_u8(&bs);

        if (record.status == MODEL_ZCL_SUCCESS)
            record.type = U_bstream_get_u8(&bs);

        if (bs.status != U_BSTREAM_OK)
            return DC_ERR_INVALID;

        if (record.status == MODEL_ZCL_SUCCESS)
        {
            valueLength = ModelZcl_ValueLength(record.type, payload + U_bstream_pos(&bs),
                                               (uint32_t)U_bstream_remaining(&bs));

            if (valueLength == 0)
                return DC_ERR_INVALID;

            if (valueLength > MODEL_ZCL_VALUE_MAX)
                return DC_ERR_NO_SPACE;

            U_bstream_get_bytes(&bs, record.value, valueLength);
            record.length = (uint8_t)valueLength;
        }

        if (records == max)
            return DC_ERR_NO_SPACE;

        out[records] = record;
        records++;
    }

    *count = records;
    return DC_OK;
}

DcStatus ModelZcl_NextAttribute(const uint8_t *payload, uint32_t length, int isReadResponse, uint32_t *offset,
                                ModelZclAttribute *out)
{
    U_BStream bs;
    const uint8_t *value;

    if (*offset >= length)
        return DC_ERR_NOT_FOUND;

    Dc_memset(out, 0, sizeof(*out));
    U_bstream_init_read(&bs, payload, length);
    U_bstream_seek(&bs, *offset);
    out->attributeId = U_bstream_get_u16_le(&bs);

    if (isReadResponse)
        out->status = U_bstream_get_u8(&bs);

    if (out->status == MODEL_ZCL_SUCCESS)
        out->type = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    if (out->status != MODEL_ZCL_SUCCESS)
    {
        *offset = (uint32_t)U_bstream_pos(&bs);
        return DC_OK;
    }

    value = payload + U_bstream_pos(&bs);
    out->length = ModelZcl_ValueLength(out->type, value, (uint32_t)U_bstream_remaining(&bs));

    if (out->length == 0)
        return DC_ERR_INVALID;

    out->value = value;
    *offset = (uint32_t)U_bstream_pos(&bs) + out->length;
    return DC_OK;
}

int ModelZcl_StringOf(const ModelZclRecord *record, char *out, uint32_t cap)
{
    uint32_t length;

    if (cap == 0 || record->status != MODEL_ZCL_SUCCESS || record->type != MODEL_ZCL_TYPE_STRING ||
        record->length < 1)
        return 0;

    length = (uint32_t)record->length - 1;

    if (length > cap - 1)
        length = cap - 1;

    Dc_memcpy(out, record->value + 1, length);
    out[length] = '\0';
    return 1;
}
