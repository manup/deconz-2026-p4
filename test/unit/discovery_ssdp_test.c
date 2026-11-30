/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* SSDP as deCONZ v2's upnp.cpp writes it: an M-SEARCH's targets matched as its ST line is,
   each answer and NOTIFY to the octet, /description.xml's fields, the address chosen for a
   requester, and the uuid of a gateway that keeps none. */

#include <string.h>
#include "harness.h"
#include "discovery_ssdp.h"

#define TEST_UUID "4238efb5-566d-481b-a0db-a9e972c9f4c3"

static void testIdentity(DiscoveryIdentity *identity)
{
    memset(identity, 0, sizeof(*identity));
    identity->bridgeId = 0x00212EFFFF00C5FBu;
    memcpy(identity->uuid, TEST_UUID, sizeof(TEST_UUID));
    memcpy(identity->name, "Phoscon-GW", 11);
    identity->httpPort = 8080;
}

static uint8_t testTargets(const char *datagram)
{
    return DiscoverySsdp_Targets(DcStr_Make(datagram, (uint32_t)strlen(datagram)), DC_STR(TEST_UUID));
}

static void testSearch(void)
{
    CHECK(testTargets("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 5\r\n"
                      "ST: upnp:rootdevice\r\n\r\n") == DISCOVERY_SSDP_ROOT,
          "homebridge-deconz's M-SEARCH: upnp:rootdevice");
    CHECK(testTargets("M-SEARCH * HTTP/1.1\r\nST: ssdp:all\r\n\r\n") == DISCOVERY_SSDP_ALL, "ssdp:all: every target");
    CHECK(testTargets("M-SEARCH * HTTP/1.1\r\nST: uuid:" TEST_UUID "\r\n\r\n") == DISCOVERY_SSDP_UUID &&
              testTargets("M-SEARCH * HTTP/1.1\r\nST:uuid:" TEST_UUID "\r\n\r\n") == 0 &&
              testTargets("M-SEARCH * HTTP/1.1\r\nST: uuid:4238efb5-566d-481b-a0db-a9e972c9f4c4\r\n\r\n") == 0,
          "the gateway's uuid after one space, as deCONZ v2 matches it; another's none");
    CHECK(testTargets("M-SEARCH * HTTP/1.1\r\nST: urn:schemas-upnp-org:device:basic:1\r\n\r\n") == DISCOVERY_SSDP_BASIC &&
              testTargets("M-SEARCH * HTTP/1.1\r\nST: urn:schemas-upnp-org:device:Basic:1\r\n\r\n") == 0,
          "basic:1 in lower case only, as deCONZ v2 takes it");
    CHECK(testTargets("M-SEARCH * HTTP/1.1\nST: upnp:rootdevice\n\n") == DISCOVERY_SSDP_ROOT,
          "lines ended by a line feed alone");
    CHECK(testTargets("M-SEARCH * HTTP/1.1\r\nST: urn:schemas-upnp-org:device:MediaRenderer:1\r\n\r\n") == 0 &&
              testTargets("M-SEARCH * HTTP/1.1\r\nMAN: \"ssdp:discover\"\r\n\r\n") == 0 &&
              testTargets("NOTIFY * HTTP/1.1\r\nNT: upnp:rootdevice\r\n\r\n") == 0 &&
              testTargets("m-search * HTTP/1.1\r\nST: ssdp:all\r\n\r\n") == 0 && testTargets("") == 0,
          "another target, no ST, a NOTIFY, a method not in capitals or nothing: none");
    CHECK(DiscoverySsdp_Targets(DC_STR("M-SEARCH * HTTP/1.1\r\nST: uuid:\r\n\r\n"), DC_STR("")) == 0,
          "an empty uuid matches no ST");
}

#define TEST_COMMON "LOCATION: http://192.168.1.5:8080/description.xml\r\n" \
                    "SERVER: Linux/3.14.0 UPnP/1.0 IpBridge/1.26.0\r\n" \
                    "GWID.phoscon.de: 00212EFFFF00C5FB\r\n" \
                    "hue-bridgeid: 00212EFFFF00C5FB\r\n"
#define TEST_ANSWER "HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=100\r\nEXT:\r\n" TEST_COMMON
#define TEST_NOTIFY "NOTIFY * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nCACHE-CONTROL: max-age=100\r\n" TEST_COMMON \
                    "NTS: ssdp:alive\r\n"
#define TEST_ROOT "upnp:rootdevice\r\nUSN: uuid:" TEST_UUID "::upnp:rootdevice\r\n\r\n"
#define TEST_OWN "uuid:" TEST_UUID "\r\nUSN: uuid:" TEST_UUID "\r\n\r\n"
#define TEST_BASIC "urn:schemas-upnp-org:device:basic:1\r\nUSN: uuid:" TEST_UUID \
                   "::urn:schemas-upnp-org:device:basic:1\r\n\r\n"

/* each answer and NOTIFY, deCONZ v2's to the octet */
static void testAnswers(void)
{
    static const struct
    {
        int isNotify;
        uint8_t target;
        const char *text;
    } texts[] = {
        { 0, DISCOVERY_SSDP_ROOT, TEST_ANSWER "ST: " TEST_ROOT },
        { 0, DISCOVERY_SSDP_UUID, TEST_ANSWER "ST: " TEST_OWN },
        { 0, DISCOVERY_SSDP_BASIC, TEST_ANSWER "ST: " TEST_BASIC },
        { 1, DISCOVERY_SSDP_ROOT, TEST_NOTIFY "NT: " TEST_ROOT },
        { 1, DISCOVERY_SSDP_UUID, TEST_NOTIFY "NT: " TEST_OWN },
        { 1, DISCOVERY_SSDP_BASIC, TEST_NOTIFY "NT: " TEST_BASIC },
    };
    DiscoveryIdentity identity;
    PlAddress address;
    char out[DISCOVERY_SSDP_DATAGRAM_MAX];
    uint32_t length;
    uint32_t i;
    int isSame = 1;

    testIdentity(&identity);
    Pl_AddressParse("192.168.1.5", 11, 0, &address);

    for (i = 0; i < sizeof(texts) / sizeof(texts[0]); i++)
    {
        if (texts[i].isNotify)
            length = DiscoverySsdp_Notify(&identity, &address, texts[i].target, out, sizeof(out));
        else
            length = DiscoverySsdp_Answer(&identity, &address, texts[i].target, out, sizeof(out));

        if (length != strlen(texts[i].text) || memcmp(out, texts[i].text, length) != 0)
            isSame = 0;
    }

    CHECK(isSame, "the three answers and the three NOTIFYs, deCONZ v2's to the octet");
    length = (uint32_t)strlen(texts[0].text);
    CHECK(DiscoverySsdp_Answer(&identity, &address, DISCOVERY_SSDP_ROOT, out, length) == 0 &&
              DiscoverySsdp_Answer(&identity, &address, DISCOVERY_SSDP_ROOT, out, length + 1) == length,
          "an answer that does not fit: 0");
}

static void testDescription(void)
{
    static char out[DISCOVERY_SSDP_DESCRIPTION_MAX];
    DiscoveryIdentity identity;
    PlAddress address;
    uint32_t length;

    testIdentity(&identity);
    memcpy(identity.name, "A&B <gw>", 9);
    Pl_AddressParse("192.168.1.5", 11, 0, &address);
    length = DiscoverySsdp_Description(&identity, &address, out, sizeof(out));
    out[length] = '\0';
    CHECK(length > 0 && strncmp(out, "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<root xmlns=", 52) == 0 &&
              strstr(out, "  <URLBase>http://192.168.1.5:8080/</URLBase>\n") &&
              strstr(out, "<deviceType>urn:schemas-upnp-org:device:Basic:1</deviceType>") &&
              strstr(out, "<serialNumber>00212E00C5FB</serialNumber>") && strstr(out, "<UDN>uuid:" TEST_UUID "</UDN>") &&
              strstr(out, "<modelNumber>BSB002</modelNumber>") && strstr(out, "</root>\n"),
          "deCONZ v2's template: the address, the serial of the bridge id's ends, the uuid");
    CHECK(strstr(out, "<friendlyName>A&amp;B &lt;gw&gt; (192.168.1.5)</friendlyName>") != 0,
          "the name escaped, the address after it");
    CHECK(strstr(out, "    <deconz:info>\n    </deconz:info>\n") && !strstr(out, "httpsPort"),
          "no httpsPort without HTTPS, its element empty as deCONZ v2's");
    CHECK(DiscoverySsdp_Description(&identity, &address, out, 200) == 0, "one that does not fit: 0");
}

static void testInterface(PlInterface *interface, const char *address, uint8_t prefix, uint8_t isLoopback)
{
    memset(interface, 0, sizeof(*interface));
    Pl_AddressParse(address, (uint32_t)strlen(address), 0, &interface->address);
    interface->prefix = prefix;
    interface->isLoopback = isLoopback;
}

static void testChoose(void)
{
    PlInterface interfaces[4];
    PlAddress routed;
    PlAddress peer;
    PlAddress out;

    testInterface(&interfaces[0], "127.0.0.1", 8, 1);
    testInterface(&interfaces[1], "169.254.10.2", 16, 0);
    testInterface(&interfaces[2], "10.8.0.5", 24, 0);
    testInterface(&interfaces[3], "192.168.1.5", 24, 0);

    Pl_AddressParse("192.168.1.77", 12, 1900, &peer);
    CHECK(DiscoverySsdp_Choose(interfaces, 4, &peer, 0, &out) && out.octets[0] == 192 && out.octets[3] == 5,
          "the interface on the peer's subnet");
    Pl_AddressParse("127.0.0.1", 9, 1900, &peer);
    CHECK(DiscoverySsdp_Choose(interfaces, 4, &peer, 0, &out) && out.octets[0] == 127, "the loopback for a peer on it");
    Pl_AddressParse("172.16.0.9", 10, 1900, &peer);
    CHECK(DiscoverySsdp_Choose(interfaces, 4, &peer, 0, &out) && out.octets[0] == 10,
          "a peer on no subnet of the host's: the first neither loopback nor link-local");
    Pl_AddressParse("::1", 3, 1900, &peer);
    CHECK(DiscoverySsdp_Choose(interfaces, 4, &peer, 0, &out) && out.octets[0] == 10 &&
              DiscoverySsdp_Choose(interfaces, 4, 0, 0, &out) && out.octets[0] == 10,
          "an IPv6 peer, or none, the same");
    Pl_AddressParse("192.168.1.5", 11, 0, &routed);
    Pl_AddressParse("172.16.0.9", 10, 1900, &peer);
    CHECK(DiscoverySsdp_Choose(interfaces, 4, &peer, &routed, &out) && out.octets[0] == 192 &&
              DiscoverySsdp_Choose(interfaces, 4, 0, &routed, &out) && out.octets[0] == 192,
          "a peer on no subnet, or none: the address the system routes from, before the first");
    Pl_AddressParse("::1", 3, 0, &routed);
    CHECK(DiscoverySsdp_Choose(interfaces, 4, 0, &routed, &out) && out.octets[0] == 10, "a routed IPv6 address not taken");
    CHECK(DiscoverySsdp_Choose(interfaces, 2, 0, 0, &out) && out.octets[0] == 127, "only loopback and link-local: the first");
    CHECK(!DiscoverySsdp_Choose(interfaces, 0, 0, 0, &out), "no interface: none");
}

static void testUuid(void)
{
    char uuid[DISCOVERY_SSDP_UUID_SIZE];

    DiscoverySsdp_UuidOf(0x00212EFFFF00C5FBu, uuid);
    CHECK(strcmp(uuid, "00212eff-ff00-8000-8000-00000000c5fb") == 0,
          "a uuid of the bridge id, version 8, in lower case as deCONZ v2's");
}

int main(void)
{
    testSearch();
    testAnswers();
    testDescription();
    testChoose();
    testUuid();
    return Harness_Finish("discovery_ssdp");
}
