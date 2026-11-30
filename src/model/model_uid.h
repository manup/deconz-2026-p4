/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_UID_H
#define MODEL_UID_H

/* Legacy deCONZ's uniqueids, as zll.db and the REST API carry them, in lower case:
   - a device's, its mac: "00:21:2e:ff:ff:0e:21:2e";
   - a sub-device's: the mac, its endpoint, and a cluster when the DDF states one,
     "00:21:2e:ff:ff:0e:21:2e-01-0702";
   - a group allocated for config/group entry i: the mac, then "-i" from the second
     entry on (de_web_plugin.cpp's DEV_AllocateGroup). */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

#define MODEL_UID_MAC_MAX 24                /* eight octets in hex, seven colons, the terminator */
#define MODEL_UID_MAX 32                    /* a sub-device's longest and its terminator */
#define MODEL_UUID_SIZE 37                  /* the gateway's uuid, 36 characters, and the terminator */

void ModelUid_Mac(uint64_t ieee, char out[MODEL_UID_MAC_MAX]);
/* A mac in either case: DC_OK and the IEEE address, or DC_ERR_INVALID. */
DcStatus ModelUid_ParseMac(const char *mac, uint64_t *ieee);
/* The device a uniqueid names, as legacy's extAddressFromUniqueId reads it: 23 characters at
   least, colons skipped, the first 16 hex digits of either case its address, what follows,
   a sub-device's endpoint and cluster, not read. DC_OK and the address, or DC_ERR_INVALID. */
DcStatus ModelUid_DeviceOf(DcStr uniqueId, uint64_t *ieee);
void ModelUid_SubDevice(uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster, char out[MODEL_UID_MAX]);
/* A sub-device's back: DC_OK with its endpoint, and its cluster when it names one. */
DcStatus ModelUid_ParseSubDevice(const char *uniqueId, uint64_t *ieee, uint8_t *endpoint, int *hasCluster,
                                 uint16_t *cluster);
void ModelUid_Group(uint64_t ieee, uint32_t index, char out[MODEL_UID_MAX]);

#endif /* MODEL_UID_H */
