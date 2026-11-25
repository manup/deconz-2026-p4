/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_CONFIG_API_H
#define REST_CONFIG_API_H

/* The /config resource's calls, on the core thread, the rest actor's: PUT /config's
   permitjoin and unlock, as legacy's putConfig takes them, joining opened or closed by the
   core actor, key making opened to any host for the seconds unlock names, as the Phoscon
   App's "unlock gateway" does (http-parity.md). Its other keys are not built. */

#include "rest_api.h"

#define REST_CONFIG_PERMIT_MAX 254      /* one Mgmt_Permit_Joining_req's longest; legacy opens again past it */
#define REST_CONFIG_UNLOCK_MAX 600      /* legacy's MAX_UNLOCK_GATEWAY_TIME */

RestCallResult RestConfigApi_Call(const RestCall *call);

/* 1 while PUT /config's unlock holds: POST /api makes a key for a request from any host. */
int RestConfig_IsUnlocked(uint32_t nowMs);

#endif /* REST_CONFIG_API_H */
