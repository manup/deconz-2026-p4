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

/* The /config resource's calls: GET /config, the keys a client needs of legacy's configToMap,
   Home Assistant's bridgeid and websocketport among them, and PUT /config's permitjoin and
   unlock, as legacy's putConfig takes them; its other keys are not built. */

#include "discovery_ssdp.h"
#include "rest_api.h"

RestCallResult RestConfigApi_Call(const RestCall *call);

/* GET /config, by the clocks, the zone and the windows of reads. */
void RestConfigApi_Get(const ApiRoute *route, const ApiStateFound *found, const RestReads *reads,
                       JsonWrite *out);

/* What GET /config tells of the process: the port its WebSocket is on, its version, the
   radio's name. */
void RestConfigApi_Init(uint16_t httpPort, DcStr version, DcStr deviceName);

/* What a client on the LAN finds the gateway by (discovery_actor.h): the bridge id and the uuid
   as GET /config tells them, the uuid the one kept in zll.db, else one made of the bridge id; the
   name and the HTTP port. */
void RestConfigApi_Identity(const Model *model, DiscoveryIdentity *out);

/* GET /api/config and GET /api/<any>/config to a caller without a known API key, as deCONZ
   v2's basicConfigToMap: what a client finds a gateway by, no UTC and no whitelist. */
void RestConfigApi_Basic(const RestReads *reads, JsonWrite *out);

/* GET /api/<key> as legacy's getFullState: alarmsystems, config, and groups, lights,
   resourcelinks, rules, schedules and sensors, each an object of its resources, those p4 does not
   serve empty. */
void RestConfigApi_FullState(const RestReads *reads, JsonWrite *out);

#endif /* REST_CONFIG_API_H */
