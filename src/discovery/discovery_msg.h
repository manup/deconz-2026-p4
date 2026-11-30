/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DISCOVERY_MSG_H
#define DISCOVERY_MSG_H

/* The discovery actor's messages with the actor that knows the gateway's identity. */

#include "actor/plugin.h"
#include "dc_status.h"
#include "discovery_ssdp.h"

/* notify, discovery actor to its identity's actor: u32 0, as the actor model takes no message
   shorter than three octets; answered by DISCOVERY_M_IDENTITY */
#define DISCOVERY_M_ASK AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)
/* notify, the identity's actor to the discovery actor: u64 bridge id, 0 while not known; the
   uuid, the name, each an u8 whether there is one, then the string; u16 HTTP port */
#define DISCOVERY_M_IDENTITY AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)

void DiscoveryMsg_PutIdentity(struct am_message *msg, const DiscoveryIdentity *identity);
/* The identity, its texts terminated, cut at their buffers: DC_ERR_INVALID when the message is not
   whole. */
DcStatus DiscoveryMsg_GetIdentity(struct am_message *msg, DiscoveryIdentity *identity);

#endif /* DISCOVERY_MSG_H */
