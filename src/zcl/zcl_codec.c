/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "zcl_codec.h"
#include "dc_mem.h"
#include "dc_str.h"
#include "u_bstream_ex.h"
#include "u_sstream_ex.h"

#define ZCL_CODEC_STRING_INVALID 0xff       /* a string's length octet for "no value" (2.6.2.10) */

/* The length a request took, 0 when it did not fit. */
static uint32_t zclCodecLength(U_BStream *bs)
{
    if (bs->status != U_BSTREAM_OK)
        return 0;

    return (uint32_t)U_bstream_pos(bs);
}

DcStatus ZclCodec_ParseHeader(const uint8_t *asdu, uint32_t length, ZclCodecHeader *header)
{
    U_BStream bs;
    ZclCodecHeader read;

    U_bstream_init_read(&bs, asdu, length);
    read.frameControl = U_bstream_get_u8(&bs);
    read.manufacturerCode = 0;

    if (read.frameControl & ZCL_FC_MANUFACTURER_SPECIFIC)
        read.manufacturerCode = U_bstream_get_u16_le(&bs);

    read.sequence = U_bstream_get_u8(&bs);
    read.command = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    read.payloadOffset = (uint32_t)U_bstream_pos(&bs);
    *header = read;
    return DC_OK;
}

uint32_t ZclCodec_ReadAttributes(uint8_t sequence, const uint16_t *ids, uint32_t count, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, 0x00);
    U_bstream_put_u8(&bs, sequence);
    U_bstream_put_u8(&bs, ZCL_CMD_READ_ATTRIBUTES);

    for (i = 0; i < count; i++)
        U_bstream_put_u16_le(&bs, ids[i]);

    return zclCodecLength(&bs);
}

/* a frame's header, client to server, profile-wide, with no default response */
static void zclCodecRequestHeader(U_BStream *bs, uint8_t sequence, uint16_t mf, uint8_t command)
{
    if (mf == 0)
    {
        U_bstream_put_u8(bs, ZCL_FC_DISABLE_DEFAULT_RESPONSE);
    }
    else
    {
        U_bstream_put_u8(bs, ZCL_FC_DISABLE_DEFAULT_RESPONSE | ZCL_FC_MANUFACTURER_SPECIFIC);
        U_bstream_put_u16_le(bs, mf);
    }

    U_bstream_put_u8(bs, sequence);
    U_bstream_put_u8(bs, command);
}

uint32_t ZclCodec_ReadItem(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count, uint8_t *out,
                           uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    U_bstream_init(&bs, out, cap);
    zclCodecRequestHeader(&bs, sequence, mf, ZCL_CMD_READ_ATTRIBUTES);

    for (i = 0; i < count; i++)
        U_bstream_put_u16_le(&bs, ids[i]);

    return zclCodecLength(&bs);
}

uint32_t ZclCodec_WriteAttribute(uint8_t sequence, uint16_t mf, uint16_t id, uint8_t type, const uint8_t *value,
                                 uint32_t length, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    U_bstream_init(&bs, out, cap);
    zclCodecRequestHeader(&bs, sequence, mf, ZCL_CMD_WRITE_ATTRIBUTES);
    U_bstream_put_u16_le(&bs, id);
    U_bstream_put_u8(&bs, type);

    for (i = 0; i < length; i++)
        U_bstream_put_u8(&bs, value[i]);

    return zclCodecLength(&bs);
}

uint32_t ZclCodec_Command(uint8_t frameControl, uint16_t mf, uint8_t sequence, uint8_t command,
                          const uint8_t *payload, uint32_t length, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, frameControl);

    if (frameControl & ZCL_FC_MANUFACTURER_SPECIFIC)
        U_bstream_put_u16_le(&bs, mf);

    U_bstream_put_u8(&bs, sequence);
    U_bstream_put_u8(&bs, command);

    for (i = 0; i < length; i++)
        U_bstream_put_u8(&bs, payload[i]);

    return zclCodecLength(&bs);
}

int ZclCodec_DefaultStatus(const ZclCodecHeader *header, ZclCodecTaken taken, int isServed, int isAnyEndpoint,
                           uint8_t *status)
{
    int isGeneral = (header->frameControl & ZCL_FC_CLUSTER_SPECIFIC) == 0;
    uint8_t command = header->command;

    if ((isGeneral && command == ZCL_CMD_DEFAULT_RESPONSE) || taken == ZCL_CODEC_ANSWERED)
        return 0;

    if (isGeneral && (command == ZCL_CMD_REPORT_ATTRIBUTES || command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE ||
                      command == ZCL_CMD_WRITE_ATTRIBUTES_RESPONSE ||
                      command == ZCL_CMD_CONFIGURE_REPORTING_RESPONSE ||
                      command == ZCL_CMD_READ_REPORTING_CONFIGURATION_RESPONSE))
        taken = ZCL_CODEC_TAKEN;

    if (taken == ZCL_CODEC_TAKEN)
    {
        *status = ZCL_STATUS_SUCCESS;
        return (header->frameControl & ZCL_FC_DISABLE_DEFAULT_RESPONSE) == 0;
    }

    if (isAnyEndpoint)
        return 0;

    *status = ZCL_STATUS_UNSUP_COMMAND;

    if (taken == ZCL_CODEC_MALFORMED)
        *status = ZCL_STATUS_MALFORMED_COMMAND;
    else if ((header->frameControl & ZCL_FC_SERVER_TO_CLIENT) == 0 && !isServed)
        *status = ZCL_STATUS_UNSUPPORTED_CLUSTER;

    return 1;
}

uint32_t ZclCodec_DefaultResponse(const ZclCodecHeader *header, uint8_t status, uint8_t *out, uint32_t cap)
{
    uint8_t frameControl = ZCL_FC_DISABLE_DEFAULT_RESPONSE;
    uint8_t payload[2];

    if ((header->frameControl & ZCL_FC_SERVER_TO_CLIENT) == 0)
        frameControl |= ZCL_FC_SERVER_TO_CLIENT;

    if (header->frameControl & ZCL_FC_MANUFACTURER_SPECIFIC)
        frameControl |= ZCL_FC_MANUFACTURER_SPECIFIC;

    payload[0] = header->command;
    payload[1] = status;
    return ZclCodec_Command(frameControl, header->manufacturerCode, header->sequence, ZCL_CMD_DEFAULT_RESPONSE,
                            payload, 2, out, cap);
}

uint32_t ZclCodec_EncodeInteger(uint8_t type, int64_t n, uint8_t *out, uint32_t cap)
{
    uint32_t width = 0;
    int isSigned = 0;
    uint32_t i;

    if (type == ZCL_TYPE_BOOLEAN)
    {
        width = 1;

        if (n != 0 && n != 1)
            return 0;
    }
    else if ((type >= ZCL_TYPE_DATA8 && type <= ZCL_TYPE_DATA64) ||
             (type >= ZCL_TYPE_BITMAP8 && type <= ZCL_TYPE_BITMAP64) ||
             (type >= ZCL_TYPE_UINT8 && type <= ZCL_TYPE_UINT64))
    {
        width = (uint32_t)(type & 0x07) + 1;
    }
    else if (type >= ZCL_TYPE_INT8 && type <= ZCL_TYPE_INT64)
    {
        width = (uint32_t)(type & 0x07) + 1;
        isSigned = 1;
    }
    else if (type == ZCL_TYPE_ENUM8 || type == ZCL_TYPE_ENUM16)
    {
        width = (uint32_t)(type & 0x01) + 1;
    }

    if (width == 0 || width > cap)
        return 0;

    /* a value the type cannot hold is refused, never cut */
    if (width < 8 && isSigned &&
        (n < -((int64_t)1 << (8 * width - 1)) || n >= ((int64_t)1 << (8 * width - 1))))
        return 0;

    if (width < 8 && !isSigned && (n < 0 || n >= ((int64_t)1 << (8 * width))))
        return 0;

    if (width == 8 && !isSigned && n < 0)
        return 0;

    for (i = 0; i < width; i++)
        out[i] = (uint8_t)((uint64_t)n >> (8 * i));

    return width;
}

uint32_t ZclCodec_EncodeString(const char *text, uint32_t length, uint8_t *out, uint32_t cap)
{
    if (length > 254 || length + 1 > cap)
        return 0;

    out[0] = (uint8_t)length;
    Dc_memcpy(out + 1, text, length);
    return length + 1;
}

DcStatus ZclCodec_WriteStatus(const uint8_t *payload, uint32_t length, uint16_t id, uint8_t *status)
{
    uint32_t offset;

    if (length == 0)
        return DC_ERR_INVALID;

    /* every attribute written: the one status of SUCCESS */
    if (length == 1)
    {
        *status = payload[0];
        return DC_OK;
    }

    for (offset = 0; offset + 3 <= length; offset += 3)
    {
        if (ZclCodec_Unsigned(payload + offset + 1, 2) == id)
        {
            *status = payload[offset];
            return DC_OK;
        }
    }

    if (offset != length)
        return DC_ERR_INVALID;

    return DC_ERR_NOT_FOUND;
}

uint32_t ZclCodec_ChangeLength(uint8_t type)
{
    if (type >= ZCL_TYPE_UINT8 && type <= ZCL_TYPE_INT64)
        return (uint32_t)(type & 0x07) + 1;

    if (type == ZCL_TYPE_SEMI_PRECISION)
        return 2;

    if (type == ZCL_TYPE_SINGLE_PRECISION || (type >= ZCL_TYPE_TIME_OF_DAY && type <= ZCL_TYPE_UTC_TIME))
        return 4;

    if (type == ZCL_TYPE_DOUBLE_PRECISION)
        return 8;

    return 0;
}

uint32_t ZclCodec_ReadReportingConfig(uint8_t sequence, uint16_t mf, const uint16_t *ids, uint32_t count,
                                      uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    if (count > ZCL_CODEC_REPORTING_MAX)
        return 0;

    U_bstream_init(&bs, out, cap);
    zclCodecRequestHeader(&bs, sequence, mf, ZCL_CMD_READ_REPORTING_CONFIGURATION);

    for (i = 0; i < count; i++)
    {
        U_bstream_put_u8(&bs, 0x00);
        U_bstream_put_u16_le(&bs, ids[i]);
    }

    return zclCodecLength(&bs);
}

uint32_t ZclCodec_ConfigureReporting(uint8_t sequence, uint16_t mf, const ZclCodecReporting *records,
                                     uint32_t count, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t change;
    uint32_t i;
    uint32_t j;

    if (count > ZCL_CODEC_REPORTING_MAX)
        return 0;

    U_bstream_init(&bs, out, cap);
    zclCodecRequestHeader(&bs, sequence, mf, ZCL_CMD_CONFIGURE_REPORTING);

    for (i = 0; i < count; i++)
    {
        U_bstream_put_u8(&bs, 0x00);
        U_bstream_put_u16_le(&bs, records[i].attributeId);
        U_bstream_put_u8(&bs, records[i].type);
        U_bstream_put_u16_le(&bs, records[i].minInterval);
        U_bstream_put_u16_le(&bs, records[i].maxInterval);
        change = ZclCodec_ChangeLength(records[i].type);

        for (j = 0; j < change; j++)
            U_bstream_put_u8(&bs, (uint8_t)(records[i].change >> (8 * j)));
    }

    return zclCodecLength(&bs);
}

uint32_t ZclCodec_ParseReportingConfig(const uint8_t *payload, uint32_t length, ZclCodecReporting *out,
                                       uint32_t max)
{
    U_BStream bs;
    ZclCodecReporting *record;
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
        if (record->status != ZCL_STATUS_SUCCESS)
        {
            count++;
            continue;
        }

        if (!U_bstream_fits(&bs, 5))
            break;

        record->type = U_bstream_get_u8(&bs);
        record->minInterval = U_bstream_get_u16_le(&bs);
        record->maxInterval = U_bstream_get_u16_le(&bs);
        change = ZclCodec_ChangeLength(record->type);

        if (!U_bstream_fits(&bs, change))
            break;

        for (i = 0; i < change; i++)
            record->change |= (uint64_t)U_bstream_get_u8(&bs) << (8 * i);

        count++;
    }

    return count;
}

/* Table 2-18's fixed lengths; 0 for a type of no fixed length or none known. */
static uint32_t zclCodecFixedLength(uint8_t type)
{
    if (type >= ZCL_TYPE_DATA8 && type <= ZCL_TYPE_DATA64)
        return (uint32_t)(type - 0x07);         /* data8 to data64 */

    if (type == ZCL_TYPE_BOOLEAN)
        return 1;                               /* boolean */

    if ((type >= ZCL_TYPE_BITMAP8 && type <= ZCL_TYPE_BITMAP64) ||
        (type >= ZCL_TYPE_UINT8 && type <= ZCL_TYPE_UINT64) || (type >= ZCL_TYPE_INT8 && type <= ZCL_TYPE_INT64))
        return (uint32_t)(type & 0x07) + 1;     /* bitmaps, unsigned and signed integers */

    if (type == ZCL_TYPE_ENUM8 || type == ZCL_TYPE_ENUM16)
        return (uint32_t)(type - 0x2f);         /* enum8, enum16 */

    if (type == ZCL_TYPE_SEMI_PRECISION)
        return 2;

    if (type == ZCL_TYPE_SINGLE_PRECISION || (type >= ZCL_TYPE_TIME_OF_DAY && type <= ZCL_TYPE_UTC_TIME))
        return 4;                               /* single, time of day, date, UTC */

    if (type == ZCL_TYPE_DOUBLE_PRECISION || type == ZCL_TYPE_IEEE_ADDRESS)
        return 8;                               /* double, IEEE address */

    if (type == ZCL_TYPE_CLUSTER_ID || type == ZCL_TYPE_ATTRIBUTE_ID)
        return 2;                               /* cluster and attribute identifiers */

    if (type == ZCL_TYPE_BACNET_OID)
        return 4;                               /* BACnet OID */

    if (type == ZCL_TYPE_SECURITY_KEY)
        return 16;                              /* 128-bit security key */

    return 0;
}

uint32_t ZclCodec_ValueLength(uint8_t type, const uint8_t *value, uint32_t avail)
{
    U_BStream bs;
    uint32_t length = zclCodecFixedLength(type);
    uint32_t n;

    U_bstream_init_read(&bs, value, avail);

    if (type == ZCL_TYPE_OCTET_STRING || type == ZCL_TYPE_CHARACTER_STRING)
    {
        n = U_bstream_get_u8(&bs);
        length = 1;

        if (n != ZCL_CODEC_STRING_INVALID)
            length += n;
    }
    else if (type == ZCL_TYPE_LONG_OCTET_STRING || type == ZCL_TYPE_LONG_CHARACTER_STRING)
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

/* A type general.xml lists, which legacy's dataType() finds valid. */
static int zclCodecIsListed(uint8_t type)
{
    return type != ZCL_TYPE_NO_DATA &&
           (zclCodecFixedLength(type) != 0 ||
            (type >= ZCL_TYPE_OCTET_STRING && type <= ZCL_TYPE_LONG_CHARACTER_STRING) || type == ZCL_TYPE_ARRAY ||
            type == ZCL_TYPE_STRUCTURE || type == ZCL_TYPE_SET || type == ZCL_TYPE_BAG);
}

/* The octets legacy's ZclAttribute::readFromStream takes of a value of type, of which
   avail are there: the types of its knownDataType at general.xml's lengths, which are
   Table 2-18's; an array the rest of the frame, up to 253 octets after its count, or
   its header alone when it counts none, 0xffff or more than 32. 0 for one it refuses. */
static uint32_t zclCodecLegacyLength(uint8_t type, const uint8_t *value, uint32_t avail)
{
    uint32_t length = zclCodecFixedLength(type);
    uint32_t count;

    if (avail == 0)
        return 0;

    if (type == ZCL_TYPE_OCTET_STRING || type == ZCL_TYPE_CHARACTER_STRING)
    {
        if (type == ZCL_TYPE_CHARACTER_STRING && value[0] > ZCL_CODEC_STRING_READ_MAX)
            return 0;

        length = 1 + (uint32_t)value[0];
    }
    else if (type == ZCL_TYPE_ARRAY)
    {
        if (avail < 3 || !zclCodecIsListed(value[0]))
            return 0;

        count = (uint32_t)ZclCodec_Unsigned(value + 1, 2);
        length = 3;

        if (count != 0 && count != 0xffff && count <= 32 && avail - 3 < 253)
            length = avail;
        else if (count != 0 && count != 0xffff && count <= 32)
            length += 253;
    }
    else if (type == ZCL_TYPE_SEMI_PRECISION || type == ZCL_TYPE_DOUBLE_PRECISION || type == ZCL_TYPE_TIME_OF_DAY ||
             type == ZCL_TYPE_DATE || type == ZCL_TYPE_BACNET_OID)
    {
        return 0;                               /* semi and double precision, time of day, date, BACnet OID */
    }

    if (length == 0 || length > avail)
        return 0;

    return length;
}

DcStatus ZclCodec_XiaomiTag(const uint8_t *payload, uint32_t length, uint8_t tag, ZclCodecAttribute *out)
{
    U_BStream bs;
    uint16_t special = 0;
    uint16_t id;
    uint8_t type = 0;
    uint8_t skip;
    uint8_t at = 0;
    uint32_t valueLength;
    int isIndexed = 0;

    U_bstream_init_read(&bs, payload, length);

    /* a stream read past its end is at its end, which ends both walks with none */
    while (special == 0 && U_bstream_remaining(&bs) > 0)
    {
        id = U_bstream_get_u16_le(&bs);
        type = U_bstream_get_u8(&bs);
        skip = 0;

        if (type == ZCL_TYPE_CHARACTER_STRING || type == ZCL_TYPE_OCTET_STRING)
            skip = U_bstream_get_u8(&bs);

        if (id == 0xff01 && type == ZCL_TYPE_CHARACTER_STRING)
        {
            special = id;
        }
        else if (id == 0xff02 && type == ZCL_TYPE_STRUCTURE)
        {
            special = id;
            isIndexed = U_bstream_get_u16_le(&bs) != 0;
        }
        else if (id == 0x00f7 && type == ZCL_TYPE_OCTET_STRING)
        {
            special = id;
        }

        /* a failed read does not move the stream: there is no more */
        if (bs.status != U_BSTREAM_OK)
            return DC_ERR_NOT_FOUND;

        /* an octet string, or any other type, is not skipped; a string's skip stops at the end */
        if (type == ZCL_TYPE_CHARACTER_STRING && special != 0xff01 && skip < U_bstream_remaining(&bs))
            U_bstream_seek(&bs, U_bstream_pos(&bs) + skip);
        else if (type == ZCL_TYPE_CHARACTER_STRING && special != 0xff01)
            U_bstream_seek(&bs, length);
    }

    if (U_bstream_remaining(&bs) == 0 || special == 0)
        return DC_ERR_NOT_FOUND;

    while (U_bstream_remaining(&bs) > 0)
    {
        if (special != 0xff02)
            at = U_bstream_get_u8(&bs);

        type = U_bstream_get_u8(&bs);

        if (bs.status != U_BSTREAM_OK)
            return DC_ERR_NOT_FOUND;

        valueLength = zclCodecLegacyLength(type, payload + U_bstream_pos(&bs), (uint32_t)U_bstream_remaining(&bs));

        if (valueLength == 0)
            return DC_ERR_NOT_FOUND;

        if (at == tag)
        {
            Dc_memset(out, 0, sizeof(*out));
            out->attributeId = at;
            out->type = type;
            out->value = payload + U_bstream_pos(&bs);
            out->length = valueLength;
            return DC_OK;
        }

        U_bstream_seek(&bs, U_bstream_pos(&bs) + valueLength);

        if (isIndexed)
            at++;
    }

    return DC_ERR_NOT_FOUND;
}

DcStatus ZclCodec_ParseReadResponse(const uint8_t *payload, uint32_t length, ZclCodecRecord *out, uint32_t max,
                                    uint32_t *count)
{
    U_BStream bs;
    ZclCodecRecord record;
    uint32_t records = 0;
    uint32_t valueLength;

    U_bstream_init_read(&bs, payload, length);

    while (U_bstream_remaining(&bs) > 0)
    {
        Dc_memset(&record, 0, sizeof(record));
        record.attributeId = U_bstream_get_u16_le(&bs);
        record.status = U_bstream_get_u8(&bs);

        if (record.status == ZCL_STATUS_SUCCESS)
            record.type = U_bstream_get_u8(&bs);

        if (bs.status != U_BSTREAM_OK)
            return DC_ERR_INVALID;

        if (record.status == ZCL_STATUS_SUCCESS)
        {
            valueLength = ZclCodec_ValueLength(record.type, payload + U_bstream_pos(&bs),
                                               (uint32_t)U_bstream_remaining(&bs));

            if (valueLength == 0)
                return DC_ERR_INVALID;

            if (valueLength > ZCL_CODEC_VALUE_MAX)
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

void ZclCodec_ReadStatusRecord(U_BStream *bs, uint16_t attribute, uint8_t type, const uint8_t *value, uint32_t length)
{
    uint32_t i;

    U_bstream_put_u16_le(bs, attribute);

    if (type == 0)
    {
        U_bstream_put_u8(bs, ZCL_STATUS_UNSUPPORTED_ATTRIBUTE);
        return;
    }

    U_bstream_put_u8(bs, ZCL_STATUS_SUCCESS);
    U_bstream_put_u8(bs, type);

    for (i = 0; i < length; i++)
        U_bstream_put_u8(bs, value[i]);
}

uint64_t ZclCodec_Unsigned(const uint8_t *octets, uint32_t length)
{
    uint64_t n = 0;
    uint32_t i;

    for (i = length; i > 0; i--)
        n = (n << 8) | octets[i - 1];

    return n;
}

DcStatus ZclCodec_NextAttribute(const uint8_t *payload, uint32_t length, int isReadResponse, uint32_t *offset,
                                ZclCodecAttribute *out)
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

    if (out->status == ZCL_STATUS_SUCCESS)
        out->type = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    if (out->status != ZCL_STATUS_SUCCESS)
    {
        *offset = (uint32_t)U_bstream_pos(&bs);
        return DC_OK;
    }

    value = payload + U_bstream_pos(&bs);
    out->length = ZclCodec_ValueLength(out->type, value, (uint32_t)U_bstream_remaining(&bs));

    if (out->length == 0)
        return DC_ERR_INVALID;

    out->value = value;
    *offset = (uint32_t)U_bstream_pos(&bs) + out->length;
    return DC_OK;
}

/* legacy's U_utf8_codepoint over the octets: 1 when it takes them all, a lead's following
   octets needing only not to be 0, nothing but 0 past the end; *firstNul is the offset
   of the first 0 octet, length when there is none. */
static int zclCodecLegacyUtf8(const uint8_t *octets, uint32_t length, uint32_t *firstNul)
{
    uint32_t at = 0;
    uint32_t n;
    uint32_t i;
    uint8_t lead;

    *firstNul = length;

    while (at < length)
    {
        lead = octets[at];

        if (lead < 0x80)
            n = 1;
        else if ((lead & 0xe0) == 0xc0)
            n = 2;
        else if ((lead & 0xf0) == 0xe0)
            n = 3;
        else if ((lead & 0xf8) == 0xf0)
            n = 4;
        else
            return 0;

        for (i = 1; i < n; i++)
        {
            if (at + i >= length || octets[at + i] == 0)
                return 0;
        }

        if (lead == 0 && *firstNul == length)
            *firstNul = at;

        at += n;
    }

    return 1;
}

/* isLikelyLatin1String: tab, newline and return, else no control octet of ASCII or Latin-1. */
static int zclCodecIsLatin1(const uint8_t *octets, uint32_t length)
{
    uint32_t i;
    uint8_t c;

    for (i = 0; i < length; i++)
    {
        c = octets[i];

        if (c == '\t' || c == '\n' || c == '\r')
            continue;

        if (c < 0x20 || c == 0x7f || (c >= 0x80 && c <= 0x9f))
            return 0;
    }

    return 1;
}

/* Qt's QString::fromUtf8 and back, measured (test/fixtures/zcl): the well formed sequences
   as they are; of an ill-formed one its first octet a U+FFFD, the next read again. */
static void zclCodecPutUtf8(U_SStream *ss, const uint8_t *octets, uint32_t length)
{
    DcStr text = DcStr_Make((const char *)octets, length);
    uint32_t at = 0;
    uint32_t n;
    int isWhole;

    while (at < length)
    {
        n = DcStr_Utf8Sequence(text, at, &isWhole);

        if (isWhole)
        {
            U_sstream_put_strn(ss, text.text + at, n);
            at += n;
        }
        else
        {
            U_sstream_put_utf8(ss, 0xfffd);
            at++;
        }
    }
}

DcStatus ZclCodec_StringText(const uint8_t *octets, uint32_t length, char *out, uint32_t cap, uint32_t *written)
{
    U_SStream ss;
    uint32_t firstNul;
    uint32_t i;
    uint8_t c;

    if (length > ZCL_CODEC_STRING_READ_MAX)
        return DC_ERR_INVALID;

    while (length > 0 && octets[length - 1] == 0)
        length--;

    U_sstream_init(&ss, out, cap);

    if (cap > 0)
        out[0] = '\0';

    if (zclCodecLegacyUtf8(octets, length, &firstNul))
    {
        zclCodecPutUtf8(&ss, octets, firstNul);
    }
    else if (zclCodecIsLatin1(octets, length))
    {
        /* latin1ToUtf8Opinionated */
        for (i = 0; i < length; i++)
        {
            c = octets[i];

            if (c == 0xa0)
                c = ' ';
            else if (c == 0xad)
                c = '-';

            U_sstream_put_utf8(&ss, c);
        }
    }
    else
    {
        /* the octets of a QByteArray marked Prefix, as toString writes them */
        U_sstream_put_str(&ss, "0x");

        for (i = 0; i < length; i++)
            U_sstream_put_hex_u64(&ss, octets[i], 2, 0);
    }

    if (ss.status != U_SSTREAM_OK)
    {
        if (cap > 0)
            out[0] = '\0';

        return DC_ERR_NO_SPACE;
    }

    *written = U_sstream_pos(&ss);
    return DC_OK;
}

/* U_sstream_is_valid_utf8: each lead's following octets there and not 0, up to the first
   code point that comes to 0, a NUL or a sequence of no bits (C0 80) alike, where it
   stops; *firstNul the first NUL octet of all, where qPrintable cuts the text, or length.
   Nothing is valid. */
static int zclCodecOctetUtf8(const uint8_t *octets, uint32_t length, uint32_t *firstNul)
{
    uint32_t at = 0;
    uint32_t codepoint;
    uint32_t n;
    uint32_t i;
    uint8_t lead;

    *firstNul = length;

    for (i = length; i > 0; i--)
    {
        if (octets[i - 1] == 0)
            *firstNul = i - 1;
    }

    if (length == 0)
        return 0;

    while (at < length)
    {
        lead = octets[at];
        codepoint = lead;
        n = 1;

        if (lead >= 0x80 && (lead & 0xe0) == 0xc0)
        {
            n = 2;
            codepoint = lead & 0x1fu;
        }
        else if (lead >= 0x80 && (lead & 0xf0) == 0xe0)
        {
            n = 3;
            codepoint = lead & 0x0fu;
        }
        else if (lead >= 0x80 && (lead & 0xf8) == 0xf0)
        {
            n = 4;
            codepoint = lead & 0x07u;
        }
        else if (lead >= 0x80)
        {
            return 0;
        }

        for (i = 1; i < n; i++)
        {
            if (at + i >= length || octets[at + i] == 0)
                return 0;

            codepoint = (codepoint << 6) | (octets[at + i] & 0x3fu);
        }

        if (codepoint == 0)
            return 1;

        at += n;
    }

    return 1;
}

DcStatus ZclCodec_OctetText(const uint8_t *octets, uint32_t length, char *out, uint32_t cap, uint32_t *written)
{
    U_SStream ss;
    uint32_t firstNul;
    uint32_t i;

    if (length > ZCL_CODEC_OCTET_READ_MAX)
        return DC_ERR_INVALID;

    U_sstream_init(&ss, out, cap);

    if (cap > 0)
        out[0] = '\0';

    if (zclCodecOctetUtf8(octets, length, &firstNul))
    {
        zclCodecPutUtf8(&ss, octets, firstNul);
    }
    else if (length > 0)
    {
        U_sstream_put_str(&ss, "0x");

        for (i = 0; i < length; i++)
            U_sstream_put_hex_u64(&ss, octets[i], 2, 0);
    }

    if (ss.status != U_SSTREAM_OK)
    {
        if (cap > 0)
            out[0] = '\0';

        return DC_ERR_NO_SPACE;
    }

    *written = U_sstream_pos(&ss);
    return DC_OK;
}

int ZclCodec_StringOf(const ZclCodecRecord *record, char *out, uint32_t cap)
{
    uint32_t written;

    if (record->status != ZCL_STATUS_SUCCESS || record->type != ZCL_TYPE_CHARACTER_STRING || record->length < 1)
        return 0;

    return ZclCodec_StringText(record->value + 1, (uint32_t)record->length - 1, out, cap, &written) == DC_OK;
}
