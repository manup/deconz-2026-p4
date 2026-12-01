/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_ACTOR_H
#define REST_ACTOR_H

/* The REST API's actor, on the core queue
   beside the model, so a request reads the model by function call on the thread that
   owns it: the http actor's handler for the API's site, a component of the supervisor.
   It starts once the keys of legacy's auth table are read (rest_keys.h).

   POST /api makes a key, as legacy's createUser does without the link button: for a
   request from this host (http_view.h) whose Host is localhost or 127.0.0.1, while
   --allow-local's default holds, or for any request while the gateway is unlocked, as
   legacy's link button allows it. HTTP Basic with the gateway's password and the HMAC
   challenge are not built yet: another request is refused as legacy refuses it, link
   button not pressed. A request of /api/<key>/… with a key
   not known is legacy's unauthorized user. What it answers of /devices is legacy's,
   with p4's own calls beside them; a resource it has not is legacy's resource not available,
   or method not available.

   A WebSocket on /api/<key>/devices/requests, its key known, is a socket of a stream of
   its own (http_msg.h): each request's handled event goes there and to no other socket,
   as a legacy client knows no such event (RestDevices_Handled). The events wait for the
   slot lent for the next, REST_EVENTS_MAX at most, and one no socket took in
   REST_EVENT_STALE_MS is dropped. A WebSocket on any other path is legacy's event
   stream, which asks no key. */

#include "dc_status.h"
#include "dc_str.h"

/* After CoreActor_Init: it watches the model's events (core_actor.h). httpPort, version and
   deviceName are what GET /config tells: the port its WebSocket is on, the program's version,
   the radio's name. */
DcStatus RestActor_Init(uint16_t httpPort, DcStr version, DcStr deviceName);

#endif /* REST_ACTOR_H */
