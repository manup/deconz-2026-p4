/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZDP_SPEC_H
#define ZDP_SPEC_H

/* The Zigbee device profile's identifiers p4 uses (R23.1 2.4), named as the specification
   names them: the profile's id, the request and response clusters, the status codes
   (Table 2-139), a binding's destination address modes (Table 2-106) and Mgmt_Permit_Joining_req's
   TC_Significance. */

#define ZDP_PROFILE 0x0000
#define ZDP_RESPONSE 0x8000                 /* set in a response's cluster */

/* clusters */
#define ZDP_NODE_DESC_REQ 0x0002
#define ZDP_SIMPLE_DESC_REQ 0x0004
#define ZDP_ACTIVE_EP_REQ 0x0005
#define ZDP_NODE_DESC_RSP 0x8002
#define ZDP_SIMPLE_DESC_RSP 0x8004
#define ZDP_ACTIVE_EP_RSP 0x8005
#define ZDP_BIND_REQ 0x0021
#define ZDP_UNBIND_REQ 0x0022
#define ZDP_MGMT_LQI_REQ 0x0031
#define ZDP_MGMT_BIND_REQ 0x0033
#define ZDP_MGMT_LEAVE_REQ 0x0034
#define ZDP_MGMT_PERMIT_JOINING_REQ 0x0036
#define ZDP_BIND_RSP 0x8021
#define ZDP_UNBIND_RSP 0x8022
#define ZDP_MGMT_LQI_RSP 0x8031
#define ZDP_MGMT_BIND_RSP 0x8033

/* a node descriptor's logical type (Figure 2-34) */
#define ZDP_LOGICAL_TYPE_COORDINATOR 0
#define ZDP_LOGICAL_TYPE_ROUTER 1
#define ZDP_LOGICAL_TYPE_END_DEVICE 2

/* status */
#define ZDP_STATUS_SUCCESS 0x00
#define ZDP_STATUS_NOT_SUPPORTED 0x84
#define ZDP_STATUS_NOT_PERMITTED 0x8b

/* Mgmt_Permit_Joining_req's TC_Significance, the one value R23 allows */
#define ZDP_TC_SIGNIFICANCE 0x01

/* a binding's destination address mode */
#define ZDP_ADDR_MODE_GROUP 0x01
#define ZDP_ADDR_MODE_IEEE 0x03

#endif /* ZDP_SPEC_H */
