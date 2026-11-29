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
#include "u_sstream_ex.h"

#define MODEL_UID_MAC_LEN (MODEL_UID_MAC_MAX - 1)

/* 1 when the next character is c, which is then passed */
static int modelUidExpect(U_SStream *ss, char c)
{
    if (U_sstream_at_end(ss) || U_sstream_peek_char(ss) != c)
        return 0;

    U_sstream_seek(ss, U_sstream_pos(ss) + 1);
    return 1;
}

/* An octet of exactly two hex digits. */
static int modelUidOctet(U_SStream *ss, uint32_t *out)
{
    unsigned at = U_sstream_pos(ss);

    *out = U_sstream_get_hex_byte(ss);
    return U_sstream_pos(ss) == at + 2;
}

void ModelUid_Mac(uint64_t ieee, char out[MODEL_UID_MAC_MAX])
{
    U_SStream ss;

    U_sstream_init(&ss, out, MODEL_UID_MAC_MAX);
    U_sstream_put_mac_address(&ss, ieee);
}

/* The mac at the stream's position, whatever follows it. */
static DcStatus modelUidMacAt(U_SStream *ss, uint64_t *ieee)
{
    uint64_t value = 0;
    uint32_t octet;
    uint32_t i;

    for (i = 0; i < 8; i++)
    {
        if (!modelUidOctet(ss, &octet) || (i < 7 && !modelUidExpect(ss, ':')))
            return DC_ERR_INVALID;

        value = (value << 8) | octet;
    }

    *ieee = value;
    return DC_OK;
}

DcStatus ModelUid_ParseMac(const char *mac, uint64_t *ieee)
{
    U_SStream ss;
    uint64_t value;

    U_sstream_init_read(&ss, mac, Dc_strnlen(mac, MODEL_UID_MAC_LEN + 1));

    if (modelUidMacAt(&ss, &value) != DC_OK || !U_sstream_at_end(&ss))
        return DC_ERR_INVALID;

    *ieee = value;
    return DC_OK;
}

DcStatus ModelUid_DeviceOf(DcStr uniqueId, uint64_t *ieee)
{
    uint64_t value = 0;
    uint32_t digits = 0;
    uint32_t i;
    int digit;

    if (uniqueId.length < MODEL_UID_MAC_MAX - 1)
        return DC_ERR_INVALID;

    for (i = 0; i < uniqueId.length && digits < 16; i++)
    {
        if (uniqueId.text[i] == ':')
            continue;

        digit = U_digit_value(uniqueId.text[i], 16);

        if (digit < 0)
            return DC_ERR_INVALID;

        value = value << 4 | (uint64_t)digit;
        digits++;
    }

    if (digits < 16)
        return DC_ERR_INVALID;

    *ieee = value;
    return DC_OK;
}

void ModelUid_SubDevice(uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster, char out[MODEL_UID_MAX])
{
    U_SStream ss;

    U_sstream_init(&ss, out, MODEL_UID_MAX);
    U_sstream_put_mac_address(&ss, ieee);
    U_sstream_put_char(&ss, '-');
    U_sstream_put_hex_u64(&ss, endpoint, 2, 0);

    if (hasCluster)
    {
        U_sstream_put_char(&ss, '-');
        U_sstream_put_hex_u64(&ss, cluster, 4, 0);
    }
}

DcStatus ModelUid_ParseSubDevice(const char *uniqueId, uint64_t *ieee, uint8_t *endpoint, int *hasCluster,
                                 uint16_t *cluster)
{
    U_SStream ss;
    uint64_t mac;
    uint32_t ep;
    uint32_t high;
    uint32_t low;

    U_sstream_init_read(&ss, uniqueId, Dc_strnlen(uniqueId, MODEL_UID_MAX));

    if (modelUidMacAt(&ss, &mac) != DC_OK || !modelUidExpect(&ss, '-') || !modelUidOctet(&ss, &ep))
        return DC_ERR_INVALID;

    if (U_sstream_at_end(&ss))
    {
        *ieee = mac;
        *endpoint = (uint8_t)ep;
        *hasCluster = 0;
        *cluster = 0;
        return DC_OK;
    }

    if (!modelUidExpect(&ss, '-') || !modelUidOctet(&ss, &high) || !modelUidOctet(&ss, &low) ||
        !U_sstream_at_end(&ss))
        return DC_ERR_INVALID;

    *ieee = mac;
    *endpoint = (uint8_t)ep;
    *hasCluster = 1;
    *cluster = (uint16_t)((high << 8) | low);
    return DC_OK;
}

void ModelUid_Group(uint64_t ieee, uint32_t index, char out[MODEL_UID_MAX])
{
    U_SStream ss;

    U_sstream_init(&ss, out, MODEL_UID_MAX);
    U_sstream_put_mac_address(&ss, ieee);

    if (index == 0)
        return;

    U_sstream_put_char(&ss, '-');
    U_sstream_put_ulonglong(&ss, index);
}
