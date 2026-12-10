/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_ACTOR_H
#define NET_ACTOR_H

/* Network 0's actor: a Net on a thread and queue of its own, a component of the
   supervisor, and its client's messages in and out. The thread serves its queue and turns
   the network every NET_ACTOR_TURN_MS, waiting on an RCP that long; the Net lives on that
   thread only. With a store, the network comes back as it was kept, or is formed anew when
   none is kept; one that is kept but cannot be read fails the start rather than be
   replaced. */

#include "actor/plugin.h"
#include "dc_status.h"
#include "net.h"

#define NET_ACTOR_TURN_MS 5
#define NET_ACTOR_QUEUE_CAPACITY 64

typedef struct NetActorConfig
{
    am_actor_id client;         /* gets the network's messages, 0 for none; its requests are the only ones served */
    int hasStore;               /* 1: the network is kept in the store, an earlier component */
    NetConfig net;              /* its path or radio must outlive the actor; saved is the actor's own */
} NetActorConfig;

/* Creates the queue, registers the actor and starts its thread; the network starts
   on the supervisor's LIFECYCLE_M_START. */
DcStatus NetActor_Init(const NetActorConfig *config);

/* The platform's secure entropy, as a NetConfig takes it. */
DcStatus NetActor_Entropy(void *context, uint8_t *out, uint32_t len);

#endif /* NET_ACTOR_H */
