/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_VIEW_H
#define HTTP_VIEW_H

/* Who a request's client is: local only when its peer is the loopback and it names no
   proxy's forwarding, so a client behind a proxy on this host is never taken for this
   host's own. Pure. */

#include "pl_net.h"
#include "http_parse.h"

/* 1 for a peer of 127.0.0.1, ::1 or ::ffff:127.0.0.1 whose request has none of Forwarded,
   X-Forwarded-For, -Host, -Proto, -Port, -Prefix and X-Real-IP. */
int HttpView_IsLocal(const PlAddress *peer, const HttpRequest *request);

#endif /* HTTP_VIEW_H */
