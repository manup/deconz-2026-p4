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

/* The REST API's actor (docs/internals/http-plan.md §2, §7 step 7), on the core queue
   beside the model, so a request reads the model by function call on the thread that
   owns it: the http actor's handler for the API's site, a component of the supervisor.
   It starts once the keys of legacy's auth table are read (rest_keys.h).

   POST /api makes a key, as legacy's createUser does without the link button: for a
   request from this host (http_view.h) whose Host is localhost or 127.0.0.1, while
   --allow-local's default holds. The link button, HTTP Basic with the gateway's
   password and the HMAC challenge are not built yet: another request is refused as
   legacy refuses it, link button not pressed. A request of /api/<key>/… with a key
   not known is legacy's unauthorized user. What it answers of /devices is
   docs/internals/state-change-parity.md's; everything else is legacy's resource not
   available, or method not available. A WebSocket is not taken here yet. */

#include "dc_status.h"

DcStatus RestActor_Init(void);

#endif /* REST_ACTOR_H */
