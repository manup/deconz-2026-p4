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
#include "http_view.h"

static const char *const s_forwarding[] = { "forwarded", "x-forwarded-for", "x-forwarded-host", "x-forwarded-proto",
                                            "x-forwarded-port", "x-forwarded-prefix", "x-real-ip" };

static int httpViewIsLoopback(const PlAddress *peer)
{
    static const uint8_t v6[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
    static const uint8_t mapped[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 127, 0, 0, 1 };

    if (peer->family == PL_AF_IPV4)
        return peer->octets[0] == 127 && peer->octets[1] == 0 && peer->octets[2] == 0 && peer->octets[3] == 1;

    if (peer->family == PL_AF_IPV6)
        return Dc_memcmp(peer->octets, v6, 16) == 0 || Dc_memcmp(peer->octets, mapped, 16) == 0;

    return 0;
}

int HttpView_IsLocal(const PlAddress *peer, const HttpRequest *request)
{
    DcStr value;
    uint32_t i;

    if (!httpViewIsLoopback(peer))
        return 0;

    for (i = 0; i < sizeof(s_forwarding) / sizeof(s_forwarding[0]); i++)
    {
        if (Http_Header(request, DcStr_Bounded(s_forwarding[i], 32), &value))
            return 0;
    }

    return 1;
}
