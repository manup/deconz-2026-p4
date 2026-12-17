/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZIGBEE_MSG_H
#define ZIGBEE_MSG_H

/* The zigbee actor's messages, and their encoding.

   All are notifications, specific to the zigbee actor: a client checks that one comes
   from it. A request takes longer than the actor service tracks a request, so a client
   pairs ZIGBEE_M_APS_DATA_REQUEST and ZIGBEE_M_APS_DATA_CONFIRM by its own tag; each
   request gets exactly one confirm, also when it does not decode. Fields go in the
   order the comments list, with the actor service's typed writes; a reader that
   finds anything else answers DC_ERR_INVALID. */

#include "actor/plugin.h"
#include "dc_status.h"
#include "zigbee_types.h"

/* client to network: u32 tag, u8 dstAddrMode, u16 dstAddress, u64 dstExtAddress, u8 dstEndpoint,
   u8 srcEndpoint, u16 profileId, u16 clusterId, u8 txOptions, u8 radius, blob asdu */
#define ZIGBEE_M_APS_DATA_REQUEST      AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)
/* client to network: u16 tag, u8 seconds, 0 closes */
#define ZIGBEE_M_PERMIT_JOIN       AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)
/* client to network: u16 tag, u64 ieee: the device's link key forgotten */
#define ZIGBEE_M_FORGET_LINK_KEY            AM_MESSAGE_ID_SPECIFIC_NOTIFY(3)

/* network to client: u8 state, u32 stackStatus, u16 networkAddress, u16 panId, u64 extendedPanId,
   u8 channel, u64 ieee, u16 capacity, u8 firmware major, u8 minor, u8 patch */
#define ZIGBEE_M_STATE             AM_MESSAGE_ID_SPECIFIC_NOTIFY(10)
/* network to client: u32 tag, u8 status, u8 apsStatus, u8 stackStatus, u8 dstAddrMode, u16 dstAddress,
   u8 dstEndpoint, u8 srcEndpoint */
#define ZIGBEE_M_APS_DATA_CONFIRM      AM_MESSAGE_ID_SPECIFIC_NOTIFY(11)
/* network to client: u8 dstAddrMode, u16 dstAddress, u8 dstEndpoint, u8 srcAddrMode, u16 srcAddress,
   u64 srcExtAddress, u8 srcEndpoint, u16 profileId, u16 clusterId, u8 linkQuality, u8 securityStatus,
   blob asdu */
#define ZIGBEE_M_APS_DATA_INDICATION   AM_MESSAGE_ID_SPECIFIC_NOTIFY(12)
/* network to client: u16 networkAddress, u64 ieee, u8 capability */
#define ZIGBEE_M_DEVICE_ANNCE            AM_MESSAGE_ID_SPECIFIC_NOTIFY(13)
/* network to client: u16 networkAddress, u64 ieee, u8 rejoin, u8 reported */
#define ZIGBEE_M_LEFT              AM_MESSAGE_ID_SPECIFIC_NOTIFY(14)
/* network to client: u8 reason, u16 networkAddress, u64 ieee */
#define ZIGBEE_M_ADDRESS           AM_MESSAGE_ID_SPECIFIC_NOTIFY(15)
/* network to client: u16 networkAddress, u64 ieee, u8 framePending */
#define ZIGBEE_M_POLLED            AM_MESSAGE_ID_SPECIFIC_NOTIFY(16)
/* network to client: u16 seconds joining now stays open, 0 closed; a u16, as the service
   takes no message shorter than one */
#define ZIGBEE_M_PERMIT_JOINING           AM_MESSAGE_ID_SPECIFIC_NOTIFY(17)

void ZigbeeMsg_PutApsDataRequest(struct am_message *msg, const ZigbeeApsDataRequest *request);
DcStatus ZigbeeMsg_GetApsDataRequest(struct am_message *msg, ZigbeeApsDataRequest *request);
void ZigbeeMsg_PutPermitJoin(struct am_message *msg, const ZigbeePermitJoin *permit);
DcStatus ZigbeeMsg_GetPermitJoin(struct am_message *msg, ZigbeePermitJoin *permit);
void ZigbeeMsg_PutForgetLinkKey(struct am_message *msg, const ZigbeeForgetLinkKey *forget);
DcStatus ZigbeeMsg_GetForgetLinkKey(struct am_message *msg, ZigbeeForgetLinkKey *forget);
void ZigbeeMsg_PutState(struct am_message *msg, const ZigbeeInfo *info);
DcStatus ZigbeeMsg_GetState(struct am_message *msg, ZigbeeInfo *info);
void ZigbeeMsg_PutApsDataConfirm(struct am_message *msg, const ZigbeeApsDataConfirm *confirm);
DcStatus ZigbeeMsg_GetApsDataConfirm(struct am_message *msg, ZigbeeApsDataConfirm *confirm);
void ZigbeeMsg_PutApsDataIndication(struct am_message *msg, const ZigbeeApsDataIndication *indication);
DcStatus ZigbeeMsg_GetApsDataIndication(struct am_message *msg, ZigbeeApsDataIndication *indication);
void ZigbeeMsg_PutDeviceAnnce(struct am_message *msg, const ZigbeeDeviceAnnce *joined);
DcStatus ZigbeeMsg_GetDeviceAnnce(struct am_message *msg, ZigbeeDeviceAnnce *joined);
void ZigbeeMsg_PutLeft(struct am_message *msg, const ZigbeeLeft *left);
DcStatus ZigbeeMsg_GetLeft(struct am_message *msg, ZigbeeLeft *left);
void ZigbeeMsg_PutAddress(struct am_message *msg, const ZigbeeAddressChange *address);
DcStatus ZigbeeMsg_GetAddress(struct am_message *msg, ZigbeeAddressChange *address);
void ZigbeeMsg_PutPolled(struct am_message *msg, const ZigbeePolled *polled);
DcStatus ZigbeeMsg_GetPolled(struct am_message *msg, ZigbeePolled *polled);
void ZigbeeMsg_PutPermitJoining(struct am_message *msg, const ZigbeePermitJoining *joining);
DcStatus ZigbeeMsg_GetPermitJoining(struct am_message *msg, ZigbeePermitJoining *joining);

#endif /* ZIGBEE_MSG_H */
