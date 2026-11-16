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
#include "net_rcp.h"
#include "u_sstream.h"
#include "dc_str.h"

#define NET_RCP_BAUD 115200
#define NET_RCP_BAUD_CONBEE_I 57600
#define NET_RCP_VENDOR_DRESDEN 0x1CF1
#define NET_RCP_PRODUCT_CONBEE_II 0x0030
#define NET_RCP_VENDOR_FTDI 0x0403
#define NET_RCP_PRODUCT_FT230X 0x6015

/* out = a then b; 0, out empty, when it does not fit */
static int netRcpJoin(char *out, uint32_t cap, const char *a, const char *b)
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

static void netRcpVisit(void *context, const PortLocate_Candidate *candidate)
{
    char selector[NET_RCP_PATH_MAX];
    NetRcp *rcp = (NetRcp *)context;
    NetRcpKind kind;

    kind = NetRcp_Classify(candidate->vendorId, candidate->productId, candidate->product, candidate->serial);

    /* a serial number too long for a selector names no RCP */
    if (!candidate->present || kind == NET_RCP_NONE || candidate->serial[0] == '\0' ||
        !netRcpJoin(selector, sizeof(selector), PORT_LOCATE_PREFIX, candidate->serial))
        return;

    rcp->found++;

    if (rcp->found > 1)
        return;

    Dc_memcpy(rcp->path, selector, sizeof(selector));
    rcp->kind = kind;
    rcp->baud = NetRcp_Baud(kind);
}

typedef struct NetRcpSearch
{
    const char *path;
    NetRcp *rcp;
} NetRcpSearch;

static void netRcpVisitNamed(void *context, const PortLocate_Candidate *candidate)
{
    DcStr path;
    NetRcpSearch *search = (NetRcpSearch *)context;
    char selector[NET_RCP_PATH_MAX];
    NetRcpKind kind;

    kind = NetRcp_Classify(candidate->vendorId, candidate->productId, candidate->product, candidate->serial);
    (void)netRcpJoin(selector, sizeof(selector), PORT_LOCATE_PREFIX, candidate->serial);

    path = DcStr_Bounded(search->path, NET_RCP_PATH_MAX);

    if (kind == NET_RCP_NONE || (!DcStr_Equal(path, DcStr_Bounded(candidate->device, sizeof(candidate->device))) &&
                                 !DcStr_Equal(path, DcStr_Bounded(selector, sizeof(selector)))))
        return;

    search->rcp->found++;
    search->rcp->kind = kind;
    search->rcp->baud = NetRcp_Baud(kind);
}

DcStatus NetRcp_Describe(const char *path, NetRcp *rcp)
{
    NetRcpSearch search;

    Dc_memset(rcp, 0, sizeof(*rcp));

    if (!netRcpJoin(rcp->path, sizeof(rcp->path), path, ""))
        return DC_ERR_INVALID;

    search.path = path;
    search.rcp = rcp;
    PortLocate_EachPlatform(netRcpVisitNamed, &search);

    if (rcp->found == 0)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

DcStatus NetRcp_Find(NetRcp *rcp)
{
    Dc_memset(rcp, 0, sizeof(*rcp));
    PortLocate_EachPlatform(netRcpVisit, rcp);

    if (rcp->found == 0)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

NetRcpKind NetRcp_Classify(uint16_t vendorId, uint16_t productId, const char *product, const char *serial)
{
    if (vendorId == NET_RCP_VENDOR_DRESDEN && productId == NET_RCP_PRODUCT_CONBEE_II)
        return NET_RCP_CONBEE_II;

    if (Dc_streq(product, "ConBee III"))
        return NET_RCP_CONBEE_III;

    if (vendorId != NET_RCP_VENDOR_FTDI || productId != NET_RCP_PRODUCT_FT230X)
        return NET_RCP_NONE;

    if (serial[0] == 'D' && serial[1] == 'E')
        return NET_RCP_CONBEE_III;

    return NET_RCP_CONBEE_I;
}

uint32_t NetRcp_Baud(NetRcpKind kind)
{
    if (kind == NET_RCP_CONBEE_I)
        return NET_RCP_BAUD_CONBEE_I;

    return NET_RCP_BAUD;
}

const char *NetRcp_Name(NetRcpKind kind)
{
    switch (kind)
    {
    case NET_RCP_CONBEE_I:
        return "ConBee I";

    case NET_RCP_CONBEE_II:
        return "ConBee II";

    case NET_RCP_CONBEE_III:
        return "ConBee III";

    default:
        return "no RCP";
    }
}
