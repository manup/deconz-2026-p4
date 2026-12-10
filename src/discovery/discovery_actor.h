/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DISCOVERY_ACTOR_H
#define DISCOVERY_ACTOR_H

/* The discovery actor: how a client on the LAN finds the gateway, by SSDP and
   /description.xml, on a thread and queue of its own, a component of the supervisor. It
   asks its identity's actor for the gateway's identity and tells nothing before the bridge
   id is known. The address told is the config's, else the host's on the requester's
   subnet, else the one the system sends to the group from. It is the handler of
   /description.xml's site. Everything is in static storage; one per process. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "pl_net.h"

#define DISCOVERY_ACTOR_QUEUE_CAPACITY 8
#define DISCOVERY_ACTOR_POLL_MS 20          /* a message waits at most so long */
#define DISCOVERY_ACTOR_ASK_MS 1000u        /* until the bridge id is known, deCONZ v2's first period */
#define DISCOVERY_ACTOR_NOTIFY_MS 20000u    /* deCONZ v2's NOTIFYs' period */
#define DISCOVERY_ACTOR_RETRY_MS 1000u      /* a socket not bound or joined tried again, deCONZ v2's period */
#define DISCOVERY_ACTOR_INTERFACE_MAX 16

typedef struct DiscoveryActorConfig
{
    am_actor_id identity;                   /* the actor that tells the gateway's identity */
    int hasSsdp;                            /* 0: /description.xml alone, no socket */
    PlAddress bind;                         /* 0.0.0.0:1900; a suite's loopback at port 0 */
    int hasGroup;                           /* joins 239.255.255.250 */
    PlAddress notifyTo;                     /* where the NOTIFYs go: the group, or a suite's client; family 0: none */
    PlAddress address;                      /* the one told when the API listens on it alone; family 0: chosen */
} DiscoveryActorConfig;

typedef struct DiscoveryActorStats
{
    uint32_t searches;                      /* M-SEARCHes answered */
    uint32_t answers;                       /* their datagrams sent, one a target */
    uint32_t notifies;                      /* NOTIFYs sent */
    uint32_t sendsFailed;
    uint32_t descriptions;                  /* /description.xml answered 200 */
} DiscoveryActorStats;

DcStatus DiscoveryActor_Init(const DiscoveryActorConfig *config);

/* Its socket's port once started, 0 without one: for a suite, which binds port 0. */
uint16_t DiscoveryActor_Port(void);

/* Its counters, read once its thread has ended. */
void DiscoveryActor_GetStats(DiscoveryActorStats *stats);

#endif /* DISCOVERY_ACTOR_H */
