/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The device profile responses over any octets, read as each of the five kinds.

   Held: a refusal leaves the caller's output as it was; an accepted active endpoint
   list or simple descriptor holds no more than the model keeps, and lies inside the
   input: the descriptor's own length fits it. A binding table's records are no more
   than its count and the model's room, lie inside the input record by record, and fall
   short of either only when one was malformed. A simple descriptor alone, as zll.db
   keeps it, is written back octet for octet but for its version's reserved bits. */

#include "dc_mem.h"
#include "fuzz.h"
#include "zdp_codec.h"

#define FUZZ_ZDP_MAX 128

static void fuzzSimpleBody(const uint8_t *body, uint32_t length)
{
    uint8_t out[FUZZ_ZDP_MAX];
    ZdpCodecSimpleDesc desc;
    uint32_t written;

    if (ZdpCodec_ParseSimpleBody(body, length, &desc) != DC_OK)
        return;

    written = ZdpCodec_PutSimpleBody(&desc, out, sizeof(out));
    FUZZ_REQUIRE(written == length && out[0] == body[0] && (out[5] & 0x0f) == (body[5] & 0x0f));
    FUZZ_REQUIRE(Dc_memcmp(out + 1, body + 1, 4) == 0 && Dc_memcmp(out + 6, body + 6, length - 6) == 0);
}

/* A Mgmt_Lqi_rsp: refused only without a status; never more records than a page holds,
   nor than the octets after the header carry whole. */
static void fuzzLqiTable(const uint8_t *asdu, uint32_t length)
{
    ZdpCodecMgmtLqiRsp table;

    if (ZdpCodec_ParseMgmtLqiRsp(asdu, length, &table) != DC_OK)
    {
        FUZZ_REQUIRE(length < 2);
        return;
    }

    FUZZ_REQUIRE(table.sequence == asdu[0] && table.status == asdu[1]);
    FUZZ_REQUIRE(table.recordCount <= ZDP_CODEC_NEIGHBOR_RECORD_MAX && table.recordCount <= table.count);

    if (table.status != ZDP_STATUS_SUCCESS || length < 5)
    {
        FUZZ_REQUIRE(table.recordCount == 0 && table.entries == 0);
        return;
    }

    FUZZ_REQUIRE(5 + table.recordCount * ZDP_CODEC_NEIGHBOR_RECORD_LEN <= length);
    FUZZ_REQUIRE(table.isMalformed || table.recordCount == table.count);
}

static void fuzzBindTable(const uint8_t *asdu, uint32_t length)
{
    ZdpCodecMgmtBindRsp table;
    uint32_t consumed = 5;
    uint32_t expected;
    uint8_t sequence;
    uint8_t status;
    uint32_t i;

    FUZZ_REQUIRE((ZdpCodec_ParseBindRsp(asdu, length, &sequence, &status) == DC_OK) == (length >= 2));

    if (ZdpCodec_ParseMgmtBindRsp(asdu, length, &table) != DC_OK)
    {
        FUZZ_REQUIRE(length < 2);
        return;
    }

    FUZZ_REQUIRE(table.sequence == asdu[0] && table.status == asdu[1]);

    if (table.status != ZDP_STATUS_SUCCESS || length < 5)
    {
        FUZZ_REQUIRE(table.entries == 0 && table.count == 0 && table.recordCount == 0);
        return;
    }

    expected = table.count;

    if (expected > ZDP_CODEC_BINDING_RECORD_MAX)
        expected = ZDP_CODEC_BINDING_RECORD_MAX;

    FUZZ_REQUIRE(table.recordCount <= expected);
    FUZZ_REQUIRE(table.isMalformed == (table.recordCount < expected));

    for (i = 0; i < table.recordCount; i++)
    {
        FUZZ_REQUIRE(table.records[i].dstMode == ZDP_ADDR_MODE_GROUP || table.records[i].dstMode == ZDP_ADDR_MODE_IEEE);
        consumed += 14;

        if (table.records[i].dstMode == ZDP_ADDR_MODE_IEEE)
            consumed += 7;
    }

    FUZZ_REQUIRE(consumed <= length);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t asdu[FUZZ_ZDP_MAX];
    uint8_t node[ZDP_CODEC_NODE_DESC_LEN];
    uint8_t endpoints[ZDP_CODEC_ENDPOINT_MAX];
    ZdpCodecSimpleDesc desc;
    ZdpCodecSimpleDesc before;
    ZdpCodecHeader header;
    uint32_t length = (uint32_t)size;
    uint32_t count = 0xffffffffu;

    if (length > FUZZ_ZDP_MAX)
        length = FUZZ_ZDP_MAX;

    Dc_memcpy(asdu, data, length);
    fuzzBindTable(asdu, length);
    fuzzLqiTable(asdu, length);
    fuzzSimpleBody(asdu, length);

    if (ZdpCodec_ParseHeader(asdu, length, &header) == DC_OK)
        FUZZ_REQUIRE(length >= 4);

    if (ZdpCodec_ParseNodeDescRsp(asdu, length, node) == DC_OK)
        FUZZ_REQUIRE(length >= 4 + ZDP_CODEC_NODE_DESC_LEN && Dc_memcmp(node, asdu + 4, ZDP_CODEC_NODE_DESC_LEN) == 0);

    if (ZdpCodec_ParseActiveEpRsp(asdu, length, endpoints, &count) == DC_OK)
        FUZZ_REQUIRE(count <= ZDP_CODEC_ENDPOINT_MAX && 5 + count <= length);
    else
        FUZZ_REQUIRE(count == 0xffffffffu);

    Dc_memset(&desc, 0xa5, sizeof(desc));
    before = desc;

    if (ZdpCodec_ParseSimpleDescRsp(asdu, length, &desc) == DC_OK)
    {
        FUZZ_REQUIRE(desc.inputCount <= ZDP_CODEC_CLUSTER_MAX && desc.outputCount <= ZDP_CODEC_CLUSTER_MAX);
        FUZZ_REQUIRE(5u + asdu[4] <= length);
        FUZZ_REQUIRE(asdu[4] == 8u + 2u * desc.inputCount + 2u * desc.outputCount);
    }
    else
    {
        FUZZ_REQUIRE(Dc_memcmp(&desc, &before, sizeof(desc)) == 0);
    }

    return 0;
}
