/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DISCOVERY_SSDP_H
#define DISCOVERY_SSDP_H

/* SSDP and the description a client finds the gateway by, as deCONZ v2's upnp.cpp writes them:
   an M-SEARCH's targets, the answer to each, the NOTIFYs, /description.xml, and the address of
   the host's that a requester reaches. Pure: the caller's buffers. */

#include <stdint.h>
#include "dc_str.h"
#include "pl_net.h"

#define DISCOVERY_SSDP_PORT 1900
#define DISCOVERY_SSDP_GROUP "239.255.255.250"
#define DISCOVERY_SSDP_UUID_SIZE 37         /* 36 characters and the terminator */
#define DISCOVERY_SSDP_NAME_MAX 32
#define DISCOVERY_SSDP_DATAGRAM_MAX 512     /* an answer or a NOTIFY, some 330 octets */
#define DISCOVERY_SSDP_RECEIVE_MAX 1500     /* an M-SEARCH read whole: an Ethernet frame's payload */
#define DISCOVERY_SSDP_DESCRIPTION_MAX 2048 /* /description.xml, some 1200 octets */

/* the targets an M-SEARCH names, deCONZ v2's three, each answered apart */
#define DISCOVERY_SSDP_ROOT 0x01            /* upnp:rootdevice */
#define DISCOVERY_SSDP_UUID 0x02            /* uuid:<the gateway's> */
#define DISCOVERY_SSDP_BASIC 0x04           /* urn:schemas-upnp-org:device:basic:1 */
#define DISCOVERY_SSDP_ALL 0x07             /* ssdp:all */

/* What a client finds the gateway by. */
typedef struct DiscoveryIdentity
{
    uint64_t bridgeId;                      /* 0: not known yet, nothing told */
    char uuid[DISCOVERY_SSDP_UUID_SIZE];
    char name[DISCOVERY_SSDP_NAME_MAX];
    uint16_t httpPort;
} DiscoveryIdentity;

/* The targets of datagram, an M-SEARCH, its ST line matched as deCONZ v2 matches it: the first
   that holds ssdp:all, upnp:rootdevice, the uuid, or basic:1 in lower case; 0 for any other
   datagram. */
uint8_t DiscoverySsdp_Targets(DcStr datagram, DcStr uuid);

/* The answer to an M-SEARCH for one target, the gateway at address: its length, 0 when it did not
   fit in cap. */
uint32_t DiscoverySsdp_Answer(const DiscoveryIdentity *identity, const PlAddress *address, uint8_t target,
                              char *out, uint32_t cap);

/* The NOTIFY of ssdp:alive for one target, the same fields. */
uint32_t DiscoverySsdp_Notify(const DiscoveryIdentity *identity, const PlAddress *address, uint8_t target,
                              char *out, uint32_t cap);

/* /description.xml, deCONZ v2's template, the gateway at address: its length, 0 when it did not fit. */
uint32_t DiscoverySsdp_Description(const DiscoveryIdentity *identity, const PlAddress *address, char *out,
                                   uint32_t cap);

/* The IPv4 address of the host's a peer reaches: the interface whose subnet holds it, else
   routed, the one the system sends from, when it is IPv4, else the first neither loopback nor
   link-local, else the first; 0 when there is none. A peer of no IPv4 address, or none, takes
   the fallback. */
int DiscoverySsdp_Choose(const PlInterface *interfaces, uint32_t count, const PlAddress *peer, const PlAddress *routed,
                         PlAddress *out);

/* A uuid made of the bridge id for a gateway that keeps none, the same every run: the id's 64 bits
   in the first two groups and the last, version 8, RFC 9562's for a uuid of one's own making. */
void DiscoverySsdp_UuidOf(uint64_t bridgeId, char out[DISCOVERY_SSDP_UUID_SIZE]);

#endif /* DISCOVERY_SSDP_H */
