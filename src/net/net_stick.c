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
#include "net_stick.h"

#define NET_STICK_BAUD 115200
#define NET_STICK_BAUD_CONBEE_I 57600
#define NET_STICK_VENDOR_DRESDEN 0x1CF1
#define NET_STICK_PRODUCT_CONBEE_II 0x0030
#define NET_STICK_VENDOR_FTDI 0x0403
#define NET_STICK_PRODUCT_FT230X 0x6015

static void netStickCopy(char *out, uint32_t cap, const char *a, const char *b)
{
    uint32_t lenA = Dc_strnlen(a, cap - 1);
    uint32_t lenB = Dc_strnlen(b, cap - 1 - lenA);

    Dc_memcpy(out, a, lenA);
    Dc_memcpy(out + lenA, b, lenB);
    out[lenA + lenB] = '\0';
}

static void netStickVisit(void *context, const PortLocate_Candidate *candidate)
{
    NetStick *stick = (NetStick *)context;
    NetStickKind kind;

    kind = NetStick_Classify(candidate->vendorId, candidate->productId, candidate->product, candidate->serial);

    if (!candidate->present || kind == NET_STICK_NONE || candidate->serial[0] == '\0')
        return;

    stick->found++;

    if (stick->found > 1)
        return;

    netStickCopy(stick->path, sizeof(stick->path), PORT_LOCATE_PREFIX, candidate->serial);
    stick->kind = kind;
    stick->baud = NetStick_Baud(kind);
}

typedef struct NetStickSearch
{
    const char *path;
    NetStick *stick;
} NetStickSearch;

static void netStickVisitNamed(void *context, const PortLocate_Candidate *candidate)
{
    NetStickSearch *search = (NetStickSearch *)context;
    char selector[NET_STICK_PATH_MAX];
    NetStickKind kind;

    kind = NetStick_Classify(candidate->vendorId, candidate->productId, candidate->product, candidate->serial);
    netStickCopy(selector, sizeof(selector), PORT_LOCATE_PREFIX, candidate->serial);

    if (kind == NET_STICK_NONE || (!Dc_streq(search->path, candidate->device) && !Dc_streq(search->path, selector)))
        return;

    search->stick->found++;
    search->stick->kind = kind;
    search->stick->baud = NetStick_Baud(kind);
}

DcStatus NetStick_Describe(const char *path, NetStick *stick)
{
    NetStickSearch search;

    Dc_memset(stick, 0, sizeof(*stick));
    netStickCopy(stick->path, sizeof(stick->path), path, "");
    search.path = path;
    search.stick = stick;
    PortLocate_EachPlatform(netStickVisitNamed, &search);

    if (stick->found == 0)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

DcStatus NetStick_Find(NetStick *stick)
{
    Dc_memset(stick, 0, sizeof(*stick));
    PortLocate_EachPlatform(netStickVisit, stick);

    if (stick->found == 0)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

NetStickKind NetStick_Classify(uint16_t vendorId, uint16_t productId, const char *product, const char *serial)
{
    if (vendorId == NET_STICK_VENDOR_DRESDEN && productId == NET_STICK_PRODUCT_CONBEE_II)
        return NET_STICK_CONBEE_II;

    if (Dc_streq(product, "ConBee III"))
        return NET_STICK_CONBEE_III;

    if (vendorId != NET_STICK_VENDOR_FTDI || productId != NET_STICK_PRODUCT_FT230X)
        return NET_STICK_NONE;

    if (serial[0] == 'D' && serial[1] == 'E')
        return NET_STICK_CONBEE_III;

    return NET_STICK_CONBEE_I;
}

uint32_t NetStick_Baud(NetStickKind kind)
{
    if (kind == NET_STICK_CONBEE_I)
        return NET_STICK_BAUD_CONBEE_I;

    return NET_STICK_BAUD;
}

const char *NetStick_Name(NetStickKind kind)
{
    switch (kind)
    {
    case NET_STICK_CONBEE_I:
        return "ConBee I";

    case NET_STICK_CONBEE_II:
        return "ConBee II";

    case NET_STICK_CONBEE_III:
        return "ConBee III";

    default:
        return "no stick";
    }
}
