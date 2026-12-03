/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* An M-SEARCH from anyone on the LAN.

   Held: any datagram names deCONZ v2's targets or none, ssdp:all every one, and only a
   datagram that begins as an M-SEARCH names any. The answer to each target it names, for an
   identity and an address drawn from the input, fits a datagram and ends its head. */

#include "dc_mem.h"
#include "fuzz.h"
#include "discovery_ssdp.h"

#define FUZZ_DATAGRAM_MAX 1024

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const uint8_t targets[] = { DISCOVERY_SSDP_ROOT, DISCOVERY_SSDP_UUID, DISCOVERY_SSDP_BASIC };
    char out[DISCOVERY_SSDP_DATAGRAM_MAX];
    DiscoveryIdentity identity;
    PlAddress address;
    FuzzInput in;
    uint8_t wanted;
    uint32_t length;
    uint32_t i;

    if (size > FUZZ_DATAGRAM_MAX)
        size = FUZZ_DATAGRAM_MAX;

    Fuzz_Begin(&in, data, size);
    Dc_memset(&identity, 0, sizeof(identity));
    Dc_memset(&address, 0, sizeof(address));

    for (i = 0; i < 8; i++)
        identity.bridgeId = identity.bridgeId << 8 | Fuzz_Byte(&in);

    for (i = 0; i < 4; i++)
        address.octets[i] = Fuzz_Byte(&in);

    address.family = PL_AF_IPV4;
    identity.httpPort = (uint16_t)(Fuzz_Byte(&in) << 8 | Fuzz_Byte(&in));
    DiscoverySsdp_UuidOf(identity.bridgeId, identity.uuid);
    Dc_memcpy(identity.name, "Phoscon-GW", 11);

    wanted = DiscoverySsdp_Targets(DcStr_Make((const char *)data, (uint32_t)size),
                                   DcStr_Bounded(identity.uuid, sizeof(identity.uuid)));
    FUZZ_REQUIRE(wanted == 0 || wanted == DISCOVERY_SSDP_ALL || wanted == DISCOVERY_SSDP_ROOT ||
                 wanted == DISCOVERY_SSDP_UUID || wanted == DISCOVERY_SSDP_BASIC);
    FUZZ_REQUIRE(wanted == 0 || (size >= 10 && Dc_memcmp(data, "M-SEARCH *", 10) == 0));

    for (i = 0; i < sizeof(targets); i++)
    {
        length = DiscoverySsdp_Answer(&identity, &address, targets[i], out, sizeof(out));
        FUZZ_REQUIRE(length > 4 && length < sizeof(out) && Dc_memcmp(out + length - 4, "\r\n\r\n", 4) == 0);
    }

    return 0;
}
