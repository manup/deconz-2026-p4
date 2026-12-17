/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "port_locate.h"
#include "dc_mem.h"
#include "zigbee_rcp.h"
#include "u_sstream.h"
#include "u_sstream_ex.h"
#include "dc_str.h"

#define ZIGBEE_RCP_BAUD 115200
#define ZIGBEE_RCP_BAUD_CONBEE_I 57600
#define ZIGBEE_RCP_VENDOR_DRESDEN 0x1CF1
#define ZIGBEE_RCP_PRODUCT_CONBEE_II 0x0030
#define ZIGBEE_RCP_VENDOR_FTDI 0x0403
#define ZIGBEE_RCP_PRODUCT_FT230X 0x6015
#define ZIGBEE_RCP_VERSION_MARK "phoscon-rcp "

/* out = a then b; 0, out empty, when it does not fit */
static int zigbeeRcpJoin(char *out, uint32_t cap, const char *a, const char *b)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);

    if (ss.status == U_SSTREAM_OK)
        return 1;

    out[0] = '\0';
    return 0;
}

static void zigbeeRcpVisit(void *context, const PortLocate_Candidate *candidate)
{
    char selector[ZIGBEE_RCP_PATH_MAX];
    ZigbeeRcp *rcp = (ZigbeeRcp *)context;
    ZigbeeRcpKind kind;

    kind = ZigbeeRcp_Classify(candidate->vendorId, candidate->productId, candidate->product, candidate->serial);

    /* a serial number too long for a selector names no RCP */
    if (!candidate->present || kind == ZIGBEE_RCP_NONE || candidate->serial[0] == '\0' ||
        !zigbeeRcpJoin(selector, sizeof(selector), PORT_LOCATE_PREFIX, candidate->serial))
        return;

    rcp->found++;

    if (rcp->found > 1)
        return;

    Dc_memcpy(rcp->path, selector, sizeof(selector));
    rcp->kind = kind;
    rcp->baud = ZigbeeRcp_Baud(kind);
}

typedef struct ZigbeeRcpSearch
{
    const char *path;
    ZigbeeRcp *rcp;
} ZigbeeRcpSearch;

static void zigbeeRcpVisitNamed(void *context, const PortLocate_Candidate *candidate)
{
    DcStr path;
    ZigbeeRcpSearch *search = (ZigbeeRcpSearch *)context;
    char selector[ZIGBEE_RCP_PATH_MAX];
    ZigbeeRcpKind kind;

    kind = ZigbeeRcp_Classify(candidate->vendorId, candidate->productId, candidate->product, candidate->serial);
    (void)zigbeeRcpJoin(selector, sizeof(selector), PORT_LOCATE_PREFIX, candidate->serial);

    path = DcStr_Bounded(search->path, ZIGBEE_RCP_PATH_MAX);

    if (kind == ZIGBEE_RCP_NONE || (!DcStr_Equal(path, DcStr_Bounded(candidate->device, sizeof(candidate->device))) &&
                                 !DcStr_Equal(path, DcStr_Bounded(selector, sizeof(selector)))))
        return;

    search->rcp->found++;
    search->rcp->kind = kind;
    search->rcp->baud = ZigbeeRcp_Baud(kind);
}

DcStatus ZigbeeRcp_Describe(const char *path, ZigbeeRcp *rcp)
{
    ZigbeeRcpSearch search;

    Dc_memset(rcp, 0, sizeof(*rcp));

    if (!zigbeeRcpJoin(rcp->path, sizeof(rcp->path), path, ""))
        return DC_ERR_INVALID;

    search.path = path;
    search.rcp = rcp;
    PortLocate_EachPlatform(zigbeeRcpVisitNamed, &search);

    if (rcp->found == 0)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

DcStatus ZigbeeRcp_Find(ZigbeeRcp *rcp)
{
    Dc_memset(rcp, 0, sizeof(*rcp));
    PortLocate_EachPlatform(zigbeeRcpVisit, rcp);

    if (rcp->found == 0)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

ZigbeeRcpKind ZigbeeRcp_Classify(uint16_t vendorId, uint16_t productId, const char *product, const char *serial)
{
    if (vendorId == ZIGBEE_RCP_VENDOR_DRESDEN && productId == ZIGBEE_RCP_PRODUCT_CONBEE_II)
        return ZIGBEE_RCP_CONBEE_II;

    if (Dc_streq(product, "ConBee III"))
        return ZIGBEE_RCP_CONBEE_III;

    if (vendorId != ZIGBEE_RCP_VENDOR_FTDI || productId != ZIGBEE_RCP_PRODUCT_FT230X)
        return ZIGBEE_RCP_NONE;

    if (serial[0] == 'D' && serial[1] == 'E')
        return ZIGBEE_RCP_CONBEE_III;

    return ZIGBEE_RCP_CONBEE_I;
}

uint32_t ZigbeeRcp_Baud(ZigbeeRcpKind kind)
{
    if (kind == ZIGBEE_RCP_CONBEE_I)
        return ZIGBEE_RCP_BAUD_CONBEE_I;

    return ZIGBEE_RCP_BAUD;
}

const char *ZigbeeRcp_Name(ZigbeeRcpKind kind)
{
    switch (kind)
    {
    case ZIGBEE_RCP_CONBEE_I:
        return "ConBee I";

    case ZIGBEE_RCP_CONBEE_II:
        return "ConBee II";

    case ZIGBEE_RCP_CONBEE_III:
        return "ConBee III";

    default:
        return "no RCP";
    }
}

/* a version's part at the stream's position, at most 255; 0 when there is none */
static int zigbeeRcpVersionPart(U_SStream *ss, uint8_t *part)
{
    unsigned long long value = U_sstream_get_u64(ss, 10);

    if (ss->status != U_SSTREAM_OK || value > 255)
        return 0;

    *part = (uint8_t)value;
    return 1;
}

/* the dot between a version's parts, the stream moved past it; 0 when there is none */
static int zigbeeRcpVersionDot(U_SStream *ss)
{
    if (U_sstream_peek_char(ss) != '.')
        return 0;

    U_sstream_seek(ss, U_sstream_pos(ss) + 1);
    return 1;
}

DcStatus ZigbeeRcp_Version(DcStr text, ZigbeeVersion *version)
{
    U_SStream ss;

    Dc_memset(version, 0, sizeof(*version));
    U_sstream_init_read(&ss, text.text, text.length);

    if (U_sstream_find(&ss, ZIGBEE_RCP_VERSION_MARK))
    {
        U_sstream_seek(&ss, U_sstream_pos(&ss) + sizeof(ZIGBEE_RCP_VERSION_MARK) - 1);

        if (zigbeeRcpVersionPart(&ss, &version->major) && zigbeeRcpVersionDot(&ss) &&
            zigbeeRcpVersionPart(&ss, &version->minor) && zigbeeRcpVersionDot(&ss) &&
            zigbeeRcpVersionPart(&ss, &version->patch))
            return DC_OK;
    }

    Dc_memset(version, 0, sizeof(*version));
    return DC_ERR_NOT_FOUND;
}
