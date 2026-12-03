/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_MSG_H
#define NET_MSG_H

/* The net actor's messages, and their encoding.

   All are notifications, specific to the net actor: a client checks that one comes
   from it. A request takes longer than the actor service tracks a request (400 ms),
   so a client pairs NET_M_DATA_REQUEST and NET_M_DATA_CONFIRM by its own tag; each
   request gets exactly one confirm, also when it does not decode. Fields go in the
   order the comments list, with the actor service's typed writes; a reader that
   finds anything else answers DC_ERR_INVALID. */

#include "actor/plugin.h"
#include "dc_status.h"
#include "net_types.h"

/* client to network: u16 tag, u8 dstAddrMode, u16 dstAddress, u64 dstExtAddress, u8 dstEndpoint,
   u8 srcEndpoint, u16 profileId, u16 clusterId, u8 txOptions, u8 radius, blob asdu */
#define NET_M_DATA_REQUEST      AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)
/* client to network: u16 tag, u8 seconds, 0 closes */
#define NET_M_PERMIT_JOIN       AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)
/* client to network: u16 tag, u64 ieee: the device's link key forgotten */
#define NET_M_FORGET            AM_MESSAGE_ID_SPECIFIC_NOTIFY(3)

/* network to client: u8 state, u32 stackStatus, u16 networkAddress, u16 panId, u64 extendedPanId,
   u8 channel, u64 ieee, u16 capacity, u8 firmware major, u8 minor, u8 patch */
#define NET_M_STATE             AM_MESSAGE_ID_SPECIFIC_NOTIFY(10)
/* network to client: u16 tag, u8 status, u8 apsStatus, u8 stackStatus, u8 dstAddrMode, u16 dstAddress,
   u8 dstEndpoint, u8 srcEndpoint */
#define NET_M_DATA_CONFIRM      AM_MESSAGE_ID_SPECIFIC_NOTIFY(11)
/* network to client: u8 dstAddrMode, u16 dstAddress, u8 dstEndpoint, u8 srcAddrMode, u16 srcAddress,
   u64 srcExtAddress, u8 srcEndpoint, u16 profileId, u16 clusterId, u8 linkQuality, u8 securityStatus,
   blob asdu */
#define NET_M_DATA_INDICATION   AM_MESSAGE_ID_SPECIFIC_NOTIFY(12)
/* network to client: u16 networkAddress, u64 ieee, u8 capability */
#define NET_M_JOINED            AM_MESSAGE_ID_SPECIFIC_NOTIFY(13)
/* network to client: u16 networkAddress, u64 ieee, u8 rejoin, u8 reported */
#define NET_M_LEFT              AM_MESSAGE_ID_SPECIFIC_NOTIFY(14)
/* network to client: u8 reason, u16 networkAddress, u64 ieee */
#define NET_M_ADDRESS           AM_MESSAGE_ID_SPECIFIC_NOTIFY(15)
/* network to client: u16 networkAddress, u64 ieee, u8 framePending */
#define NET_M_POLLED            AM_MESSAGE_ID_SPECIFIC_NOTIFY(16)
/* network to client: u16 seconds joining now stays open, 0 closed; a u16, as the service
   takes no message shorter than one */
#define NET_M_JOINING           AM_MESSAGE_ID_SPECIFIC_NOTIFY(17)

void NetMsg_PutDataRequest(struct am_message *msg, const NetDataRequest *request);
DcStatus NetMsg_GetDataRequest(struct am_message *msg, NetDataRequest *request);
void NetMsg_PutPermitJoin(struct am_message *msg, const NetPermitJoin *permit);
DcStatus NetMsg_GetPermitJoin(struct am_message *msg, NetPermitJoin *permit);
void NetMsg_PutForget(struct am_message *msg, const NetForget *forget);
DcStatus NetMsg_GetForget(struct am_message *msg, NetForget *forget);
void NetMsg_PutState(struct am_message *msg, const NetInfo *info);
DcStatus NetMsg_GetState(struct am_message *msg, NetInfo *info);
void NetMsg_PutDataConfirm(struct am_message *msg, const NetDataConfirm *confirm);
DcStatus NetMsg_GetDataConfirm(struct am_message *msg, NetDataConfirm *confirm);
void NetMsg_PutDataIndication(struct am_message *msg, const NetDataIndication *indication);
DcStatus NetMsg_GetDataIndication(struct am_message *msg, NetDataIndication *indication);
void NetMsg_PutJoined(struct am_message *msg, const NetJoined *joined);
DcStatus NetMsg_GetJoined(struct am_message *msg, NetJoined *joined);
void NetMsg_PutLeft(struct am_message *msg, const NetLeft *left);
DcStatus NetMsg_GetLeft(struct am_message *msg, NetLeft *left);
void NetMsg_PutAddress(struct am_message *msg, const NetAddressChange *address);
DcStatus NetMsg_GetAddress(struct am_message *msg, NetAddressChange *address);
void NetMsg_PutPolled(struct am_message *msg, const NetPolled *polled);
DcStatus NetMsg_GetPolled(struct am_message *msg, NetPolled *polled);
void NetMsg_PutJoining(struct am_message *msg, const NetJoining *joining);
DcStatus NetMsg_GetJoining(struct am_message *msg, NetJoining *joining);

#endif /* NET_MSG_H */
