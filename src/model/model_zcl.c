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

#define MODEL_ZCL_TYPE_OCTET_STRING 0x41
#define MODEL_ZCL_TYPE_LONG_OCTET_STRING 0x43
#define MODEL_ZCL_TYPE_LONG_STRING 0x44
#define MODEL_ZCL_STRING_INVALID 0xff       /* a string's length octet for "no value" (2.6.2.10) */

static uint16_t modelZclU16(const uint8_t *octets)
{
    return (uint16_t)(octets[0] | (octets[1] << 8));
}

DcStatus ModelZcl_ParseHeader(const uint8_t *asdu, uint32_t length, ModelZclHeader *header)
{
    uint32_t offset = 1;

    if (length < 3)
        return DC_ERR_INVALID;

    header->frameControl = asdu[0];
    header->manufacturerCode = 0;

    if (header->frameControl & MODEL_ZCL_FC_MANUFACTURER)
    {
        if (length < 5)
            return DC_ERR_INVALID;

        header->manufacturerCode = modelZclU16(asdu + 1);
        offset = 3;
    }

    header->sequence = asdu[offset];
    header->command = asdu[offset + 1];
    header->payloadOffset = offset + 2;
    return DC_OK;
}

uint32_t ModelZcl_ReadAttributes(uint8_t sequence, const uint16_t *ids, uint32_t count, uint8_t *out, uint32_t cap)
{
    uint32_t i;

    if (cap < 3 + 2 * count)
        return 0;

    out[0] = 0x00;
    out[1] = sequence;
    out[2] = MODEL_ZCL_READ_ATTRIBUTES;

    for (i = 0; i < count; i++)
    {
        out[3 + 2 * i] = (uint8_t)ids[i];
        out[4 + 2 * i] = (uint8_t)(ids[i] >> 8);
    }

    return 3 + 2 * count;
}

static void modelZclPut(uint8_t *out, uint32_t *length, uint8_t octet)
{
    out[*length] = octet;
    *length += 1;
}

static void modelZclPutU16(uint8_t *out, uint32_t *length, uint16_t value)
{
    modelZclPut(out, length, (uint8_t)value);
    modelZclPut(out, length, (uint8_t)(value >> 8));
}

/* a frame's header, client to server, profile-wide, with no default response; its length */
static uint32_t modelZclRequestHeader(uint8_t sequence, uint16_t mf, uint8_t command, uint8_t *out)
{
    uint32_t length = 0;

    if (mf == 0)
    {
        modelZclPut(out, &length, MODEL_ZCL_FC_NO_DEFAULT_RESPONSE);
    }
    else
    {
        modelZclPut(out, &length, MODEL_ZCL_FC_NO_DEFAULT_RESPONSE | MODEL_ZCL_FC_MANUFACTURER);
        modelZclPutU16(out, &length, mf);
    }

    modelZclPut(out, &length, sequence);
    modelZclPut(out, &length, command);
    return length;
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
    uint32_t length;
    uint32_t i;

    if (count > MODEL_ZCL_REPORTING_MAX || cap < 5 + 3 * count)
        return 0;

    length = modelZclRequestHeader(sequence, mf, MODEL_ZCL_READ_REPORTING_CONFIG, out);

    for (i = 0; i < count; i++)
    {
        modelZclPut(out, &length, 0x00);
        modelZclPutU16(out, &length, ids[i]);
    }

    return length;
}

uint32_t ModelZcl_ConfigureReporting(uint8_t sequence, uint16_t mf, const ModelZclReporting *records,
                                     uint32_t count, uint8_t *out, uint32_t cap)
{
    uint32_t need = 5;
    uint32_t length;
    uint32_t change;
    uint32_t i;
    uint32_t j;

    if (count > MODEL_ZCL_REPORTING_MAX)
        return 0;

    for (i = 0; i < count; i++)
        need += 8 + ModelZcl_ChangeLength(records[i].type);

    if (cap < need)
        return 0;

    length = modelZclRequestHeader(sequence, mf, MODEL_ZCL_CONFIGURE_REPORTING, out);

    for (i = 0; i < count; i++)
    {
        modelZclPut(out, &length, 0x00);
        modelZclPutU16(out, &length, records[i].attributeId);
        modelZclPut(out, &length, records[i].type);
        modelZclPutU16(out, &length, records[i].minInterval);
        modelZclPutU16(out, &length, records[i].maxInterval);
        change = ModelZcl_ChangeLength(records[i].type);

        for (j = 0; j < change; j++)
            modelZclPut(out, &length, (uint8_t)(records[i].change >> (8 * j)));
    }

    return length;
}

uint32_t ModelZcl_ParseReportingConfig(const uint8_t *payload, uint32_t length, ModelZclReporting *out,
                                       uint32_t max)
{
    ModelZclReporting *record;
    uint32_t offset = 0;
    uint32_t count = 0;
    uint32_t change;
    uint32_t i;

    while (count < max && offset + 4 <= length)
    {
        record = &out[count];
        Dc_memset(record, 0, sizeof(*record));
        record->status = payload[offset];
        record->direction = payload[offset + 1];
        record->attributeId = modelZclU16(payload + offset + 2);
        offset += 4;

        /* a failed record is its status, direction and identifier only */
        if (record->status != MODEL_ZCL_SUCCESS)
        {
            count++;
            continue;
        }

        if (offset + 5 > length)
            break;

        record->type = payload[offset];
        record->minInterval = modelZclU16(payload + offset + 1);
        record->maxInterval = modelZclU16(payload + offset + 3);
        offset += 5;
        change = ModelZcl_ChangeLength(record->type);

        if (offset + change > length)
            break;

        for (i = 0; i < change; i++)
            record->change |= (uint64_t)payload[offset + i] << (8 * i);

        offset += change;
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
    uint32_t length = modelZclFixedLength(type);

    if (type == MODEL_ZCL_TYPE_OCTET_STRING || type == MODEL_ZCL_TYPE_STRING)
    {
        if (avail < 1)
            return 0;

        length = 1;

        if (value[0] != MODEL_ZCL_STRING_INVALID)
            length += value[0];
    }
    else if (type == MODEL_ZCL_TYPE_LONG_OCTET_STRING || type == MODEL_ZCL_TYPE_LONG_STRING)
    {
        if (avail < 2)
            return 0;

        length = 2;

        if (modelZclU16(value) != 0xffff)
            length += modelZclU16(value);
    }

    if (length == 0 || length > avail)
        return 0;

    return length;
}

DcStatus ModelZcl_ParseReadResponse(const uint8_t *payload, uint32_t length, ModelZclRecord *out, uint32_t max,
                                    uint32_t *count)
{
    ModelZclRecord record;
    uint32_t offset = 0;
    uint32_t records = 0;
    uint32_t valueLength;

    while (offset < length)
    {
        if (offset + 3 > length)
            return DC_ERR_INVALID;

        Dc_memset(&record, 0, sizeof(record));
        record.attributeId = modelZclU16(payload + offset);
        record.status = payload[offset + 2];
        offset += 3;

        if (record.status == MODEL_ZCL_SUCCESS)
        {
            if (offset + 1 > length)
                return DC_ERR_INVALID;

            record.type = payload[offset];
            offset++;
            valueLength = ModelZcl_ValueLength(record.type, payload + offset, length - offset);

            if (valueLength == 0)
                return DC_ERR_INVALID;

            if (valueLength > MODEL_ZCL_VALUE_MAX)
                return DC_ERR_NO_SPACE;

            Dc_memcpy(record.value, payload + offset, valueLength);
            record.length = (uint8_t)valueLength;
            offset += valueLength;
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
    uint32_t at = *offset;

    if (at >= length)
        return DC_ERR_NOT_FOUND;

    Dc_memset(out, 0, sizeof(*out));

    if (at + 2 > length)
        return DC_ERR_INVALID;

    out->attributeId = modelZclU16(payload + at);
    at += 2;

    if (isReadResponse)
    {
        if (at + 1 > length)
            return DC_ERR_INVALID;

        out->status = payload[at];
        at++;
    }

    if (out->status != MODEL_ZCL_SUCCESS)
    {
        *offset = at;
        return DC_OK;
    }

    if (at + 1 > length)
        return DC_ERR_INVALID;

    out->type = payload[at];
    at++;
    out->length = ModelZcl_ValueLength(out->type, payload + at, length - at);

    if (out->length == 0)
        return DC_ERR_INVALID;

    out->value = payload + at;
    *offset = at + out->length;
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
