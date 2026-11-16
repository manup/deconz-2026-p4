/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_uid.h"
#include "dc_mem.h"

#define MODEL_UID_MAC_LEN (MODEL_UID_MAC_MAX - 1)

static const char s_hex[] = "0123456789abcdef";

static void modelUidPutHex(char *out, uint32_t value, uint32_t digits)
{
    uint32_t i;

    for (i = 0; i < digits; i++)
        out[i] = s_hex[(value >> (4 * (digits - 1 - i))) & 0x0f];
}

static int modelUidHexDigit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';

    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;

    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;

    return -1;
}

/* digits hex digits at text: 1 and the value, 0 when one is no hex digit */
static int modelUidHex(const char *text, uint32_t digits, uint32_t *out)
{
    uint32_t value = 0;
    int digit;
    uint32_t i;

    for (i = 0; i < digits; i++)
    {
        digit = modelUidHexDigit(text[i]);

        if (digit < 0)
            return 0;

        value = (value << 4) | (uint32_t)digit;
    }

    *out = value;
    return 1;
}

void ModelUid_Mac(uint64_t ieee, char out[MODEL_UID_MAC_MAX])
{
    uint32_t i;

    for (i = 0; i < 8; i++)
    {
        modelUidPutHex(out + 3 * i, (uint32_t)(ieee >> (56 - 8 * i)) & 0xff, 2);

        if (i < 7)
            out[3 * i + 2] = ':';
    }

    out[MODEL_UID_MAC_LEN] = '\0';
}

/* The mac at the start of text, whatever follows it. */
static DcStatus modelUidMacAt(const char *text, uint64_t *ieee)
{
    uint64_t value = 0;
    uint32_t octet;
    uint32_t i;

    if (Dc_strnlen(text, MODEL_UID_MAC_LEN) != MODEL_UID_MAC_LEN)
        return DC_ERR_INVALID;

    for (i = 0; i < 8; i++)
    {
        if (!modelUidHex(text + 3 * i, 2, &octet) || (i < 7 && text[3 * i + 2] != ':'))
            return DC_ERR_INVALID;

        value = (value << 8) | octet;
    }

    *ieee = value;
    return DC_OK;
}

DcStatus ModelUid_ParseMac(const char *mac, uint64_t *ieee)
{
    if (Dc_strnlen(mac, MODEL_UID_MAC_LEN + 1) != MODEL_UID_MAC_LEN)
        return DC_ERR_INVALID;

    return modelUidMacAt(mac, ieee);
}

void ModelUid_SubDevice(uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster, char out[MODEL_UID_MAX])
{
    uint32_t length = MODEL_UID_MAC_LEN;

    ModelUid_Mac(ieee, out);
    out[length] = '-';
    modelUidPutHex(out + length + 1, endpoint, 2);
    length += 3;

    if (hasCluster)
    {
        out[length] = '-';
        modelUidPutHex(out + length + 1, cluster, 4);
        length += 5;
    }

    out[length] = '\0';
}

DcStatus ModelUid_ParseSubDevice(const char *uniqueId, uint64_t *ieee, uint8_t *endpoint, int *hasCluster,
                                 uint16_t *cluster)
{
    uint32_t length = Dc_strnlen(uniqueId, MODEL_UID_MAX);
    uint32_t value;

    if ((length != MODEL_UID_MAC_LEN + 3 && length != MODEL_UID_MAC_LEN + 8) ||
        modelUidMacAt(uniqueId, ieee) != DC_OK || uniqueId[MODEL_UID_MAC_LEN] != '-' ||
        !modelUidHex(uniqueId + MODEL_UID_MAC_LEN + 1, 2, &value))
        return DC_ERR_INVALID;

    *endpoint = (uint8_t)value;
    *hasCluster = 0;
    *cluster = 0;

    if (length == MODEL_UID_MAC_LEN + 3)
        return DC_OK;

    if (uniqueId[MODEL_UID_MAC_LEN + 3] != '-' || !modelUidHex(uniqueId + MODEL_UID_MAC_LEN + 4, 4, &value))
        return DC_ERR_INVALID;

    *hasCluster = 1;
    *cluster = (uint16_t)value;
    return DC_OK;
}

void ModelUid_Group(uint64_t ieee, uint32_t index, char out[MODEL_UID_MAX])
{
    uint32_t length = MODEL_UID_MAC_LEN;

    ModelUid_Mac(ieee, out);

    if (index == 0)
        return;

    out[length] = '-';
    length++;

    if (index >= 10)
    {
        out[length] = (char)('0' + index / 10 % 10);
        length++;
    }

    out[length] = (char)('0' + index % 10);
    out[length + 1] = '\0';
}
