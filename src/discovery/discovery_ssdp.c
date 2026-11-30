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
#include "u_sstream_ex.h"
#include "discovery_ssdp.h"

#define DISCOVERY_SSDP_SERVER "Linux/3.14.0 UPnP/1.0 IpBridge/1.26.0"

/* a line's text without its \r */
static DcStr discoverySsdpLine(DcStr line)
{
    if (line.length > 0 && line.text[line.length - 1] == '\r')
        line.length--;

    return line;
}

#define DISCOVERY_SSDP_ST_UUID "ST: uuid:"

uint8_t DiscoverySsdp_Targets(DcStr datagram, DcStr uuid)
{
    char wanted[sizeof(DISCOVERY_SSDP_ST_UUID) + DISCOVERY_SSDP_UUID_SIZE];
    U_SStream ss;
    DcStr rest = datagram;
    DcStr line;

    if (!DcStr_StartsWith(datagram, DC_STR("M-SEARCH *")))
        return 0;

    U_sstream_init(&ss, wanted, sizeof(wanted));
    U_sstream_put_str(&ss, DISCOVERY_SSDP_ST_UUID);
    U_sstream_put_strn(&ss, uuid.text, uuid.length);

    while (DcStr_Split(&rest, '\n', &line))
    {
        line = discoverySsdpLine(line);

        if (!DcStr_StartsWith(line, DC_STR("ST:")))
            continue;

        if (DcStr_Contains(line, DC_STR("ssdp:all")))
            return DISCOVERY_SSDP_ALL;

        if (DcStr_Contains(line, DC_STR("upnp:rootdevice")))
            return DISCOVERY_SSDP_ROOT;

        if (uuid.length > 0 && ss.status == U_SSTREAM_OK && DcStr_Contains(line, DcStr_Make(wanted, U_sstream_pos(&ss))))
            return DISCOVERY_SSDP_UUID;

        if (DcStr_Contains(line, DC_STR("urn:schemas-upnp-org:device:basic:1")))
            return DISCOVERY_SSDP_BASIC;
    }

    return 0;
}

static void discoverySsdpAddress(U_SStream *ss, const PlAddress *address)
{
    uint32_t i;

    for (i = 0; i < 4; i++)
    {
        if (i > 0)
            U_sstream_put_char(ss, '.');

        U_sstream_put_ulonglong(ss, address->octets[i]);
    }
}

static void discoverySsdpField(U_SStream *ss, const char *name, const char *value)
{
    U_sstream_put_str(ss, name);
    U_sstream_put_str(ss, value);
    U_sstream_put_str(ss, "\r\n");
}

/* the fields an answer and a NOTIFY share, from LOCATION to hue-bridgeid */
static void discoverySsdpCommon(U_SStream *ss, const DiscoveryIdentity *identity, const PlAddress *address)
{
    U_sstream_put_str(ss, "LOCATION: http://");
    discoverySsdpAddress(ss, address);
    U_sstream_put_char(ss, ':');
    U_sstream_put_ulonglong(ss, identity->httpPort);
    U_sstream_put_str(ss, "/description.xml\r\n");
    discoverySsdpField(ss, "SERVER: ", DISCOVERY_SSDP_SERVER);
    U_sstream_put_str(ss, "GWID.phoscon.de: ");
    U_sstream_put_hex_u64(ss, identity->bridgeId, 16, 1);
    U_sstream_put_str(ss, "\r\nhue-bridgeid: ");
    U_sstream_put_hex_u64(ss, identity->bridgeId, 16, 1);
    U_sstream_put_str(ss, "\r\n");
}

static void discoverySsdpTargetText(U_SStream *ss, const DiscoveryIdentity *identity, uint8_t target)
{
    if (target == DISCOVERY_SSDP_ROOT)
    {
        U_sstream_put_str(ss, "upnp:rootdevice");
    }
    else if (target == DISCOVERY_SSDP_UUID)
    {
        U_sstream_put_str(ss, "uuid:");
        U_sstream_put_str(ss, identity->uuid);
    }
    else
    {
        U_sstream_put_str(ss, "urn:schemas-upnp-org:device:basic:1");
    }
}

/* the target's field, ST or NT by kind, and USN, the uuid and the target but for the uuid's own */
static void discoverySsdpTarget(U_SStream *ss, const DiscoveryIdentity *identity, uint8_t target, const char *kind)
{
    U_sstream_put_str(ss, kind);
    discoverySsdpTargetText(ss, identity, target);
    U_sstream_put_str(ss, "\r\nUSN: uuid:");
    U_sstream_put_str(ss, identity->uuid);

    if (target != DISCOVERY_SSDP_UUID)
    {
        U_sstream_put_str(ss, "::");
        discoverySsdpTargetText(ss, identity, target);
    }

    U_sstream_put_str(ss, "\r\n\r\n");
}

static uint32_t discoverySsdpEnd(const U_SStream *ss)
{
    if (ss->status != U_SSTREAM_OK)
        return 0;

    return U_sstream_pos(ss);
}

uint32_t DiscoverySsdp_Answer(const DiscoveryIdentity *identity, const PlAddress *address, uint8_t target,
                              char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=100\r\nEXT:\r\n");
    discoverySsdpCommon(&ss, identity, address);
    discoverySsdpTarget(&ss, identity, target, "ST: ");
    return discoverySsdpEnd(&ss);
}

uint32_t DiscoverySsdp_Notify(const DiscoveryIdentity *identity, const PlAddress *address, uint8_t target,
                              char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "NOTIFY * HTTP/1.1\r\nHOST: " DISCOVERY_SSDP_GROUP ":1900\r\nCACHE-CONTROL: max-age=100\r\n");
    discoverySsdpCommon(&ss, identity, address);
    U_sstream_put_str(&ss, "NTS: ssdp:alive\r\n");
    discoverySsdpTarget(&ss, identity, target, "NT: ");
    return discoverySsdpEnd(&ss);
}

/* text with XML's five characters escaped */
static void discoverySsdpXmlText(U_SStream *ss, DcStr text)
{
    uint32_t i;
    char c;

    for (i = 0; i < text.length; i++)
    {
        c = text.text[i];

        if (c == '&')
            U_sstream_put_str(ss, "&amp;");
        else if (c == '<')
            U_sstream_put_str(ss, "&lt;");
        else if (c == '>')
            U_sstream_put_str(ss, "&gt;");
        else if (c == '"')
            U_sstream_put_str(ss, "&quot;");
        else if (c == '\'')
            U_sstream_put_str(ss, "&apos;");
        else
            U_sstream_put_char(ss, c);
    }
}

uint32_t DiscoverySsdp_Description(const DiscoveryIdentity *identity, const PlAddress *address, char *out,
                                   uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n"
                           "<root xmlns=\"urn:schemas-upnp-org:device-1-0\" xmlns:deconz=\"urn:phoscon:device:deconz\">\n"
                           "  <specVersion>\n"
                           "    <major>1</major>\n"
                           "    <minor>0</minor>\n"
                           "  </specVersion>\n"
                           "  <URLBase>http://");
    discoverySsdpAddress(&ss, address);
    U_sstream_put_char(&ss, ':');
    U_sstream_put_ulonglong(&ss, identity->httpPort);
    U_sstream_put_str(&ss, "/</URLBase>\n"
                           "  <device>\n"
                           "    <deviceType>urn:schemas-upnp-org:device:Basic:1</deviceType>\n"
                           "    <friendlyName>");
    discoverySsdpXmlText(&ss, DcStr_Bounded(identity->name, sizeof(identity->name)));
    U_sstream_put_str(&ss, " (");
    discoverySsdpAddress(&ss, address);
    U_sstream_put_str(&ss, ")</friendlyName>\n"
                           "    <manufacturer>Royal Philips Electronics</manufacturer>\n"
                           "    <manufacturerURL>http://www.dresden-elektronik.de</manufacturerURL>\n"
                           "    <modelDescription>Philips hue compatible Personal Wireless Lighting</modelDescription>\n"
                           "    <modelName>Philips hue bridge 2015</modelName>\n"
                           "    <modelNumber>BSB002</modelNumber>\n"
                           "    <modelURL>http://www.dresden-elektronik.de</modelURL>\n"
                           "    <serialNumber>");
    /* deCONZ v2's serial: the bridge id's first six digits and its last six */
    U_sstream_put_hex_u64(&ss, identity->bridgeId >> 40, 6, 1);
    U_sstream_put_hex_u64(&ss, identity->bridgeId & 0xffffffu, 6, 1);
    U_sstream_put_str(&ss, "</serialNumber>\n"
                           "    <UDN>uuid:");
    U_sstream_put_str(&ss, identity->uuid);
    U_sstream_put_str(&ss, "</UDN>\n"
                           "    <presentationURL>index.html</presentationURL>\n"
                           "    <iconList>\n"
                           "      <icon>\n"
                           "        <mimetype>image/png</mimetype>\n"
                           "        <height>48</height>\n"
                           "        <width>48</width>\n"
                           "        <depth>24</depth>\n"
                           "        <url>hue_logo_0.png</url>\n"
                           "      </icon>\n"
                           "    </iconList>\n"
                           /* its httpsPort only with HTTPS, which p4 does not serve; empty then, as deCONZ v2's */
                           "    <deconz:info>\n"
                           "    </deconz:info>\n"
                           "  </device>\n"
                           "</root>\n");
    return discoverySsdpEnd(&ss);
}

/* 1 when a and b, IPv4 both, share their first prefix bits */
static int discoverySsdpIsSameSubnet(const PlAddress *a, const PlAddress *b, uint8_t prefix)
{
    uint32_t mask = 0;
    uint32_t x;
    uint32_t y;

    if (prefix > 32)
        prefix = 32;

    if (prefix > 0)
        mask = 0xffffffffu << (32 - prefix);

    x = (uint32_t)a->octets[0] << 24 | (uint32_t)a->octets[1] << 16 | (uint32_t)a->octets[2] << 8 | a->octets[3];
    y = (uint32_t)b->octets[0] << 24 | (uint32_t)b->octets[1] << 16 | (uint32_t)b->octets[2] << 8 | b->octets[3];
    return prefix > 0 && (x & mask) == (y & mask);
}

int DiscoverySsdp_Choose(const PlInterface *interfaces, uint32_t count, const PlAddress *peer, const PlAddress *routed,
                         PlAddress *out)
{
    const PlInterface *fallback = 0;
    const PlInterface *first = 0;
    const PlAddress *address;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        address = &interfaces[i].address;

        if (address->family != PL_AF_IPV4)
            continue;

        if (peer && peer->family == PL_AF_IPV4 && discoverySsdpIsSameSubnet(address, peer, interfaces[i].prefix))
        {
            *out = *address;
            return 1;
        }

        if (!first)
            first = &interfaces[i];

        if (!fallback && !interfaces[i].isLoopback && !(address->octets[0] == 169 && address->octets[1] == 254))
            fallback = &interfaces[i];
    }

    if (routed && routed->family == PL_AF_IPV4)
    {
        *out = *routed;
        return 1;
    }

    if (!fallback)
        fallback = first;

    if (!fallback)
        return 0;

    *out = fallback->address;
    return 1;
}

void DiscoverySsdp_UuidOf(uint64_t bridgeId, char out[DISCOVERY_SSDP_UUID_SIZE])
{
    U_SStream ss;

    U_sstream_init(&ss, out, DISCOVERY_SSDP_UUID_SIZE);
    U_sstream_put_hex_u64(&ss, bridgeId >> 32, 8, 0);
    U_sstream_put_char(&ss, '-');
    U_sstream_put_hex_u64(&ss, (bridgeId >> 16) & 0xffffu, 4, 0);
    U_sstream_put_str(&ss, "-8000-8000-");
    U_sstream_put_hex_u64(&ss, bridgeId & 0xffffu, 12, 0);
    out[DISCOVERY_SSDP_UUID_SIZE - 1] = '\0';
}
