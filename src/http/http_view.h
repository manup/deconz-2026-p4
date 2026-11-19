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

/* Who a request's client is, as http-plan.md §4 decides it: local only when its peer is
   the loopback and it names no proxy's forwarding, so a client behind a proxy on this
   host is never taken for this host's own (legacy takes it so: authorisation.cpp, its
   peerAddress). No proxy is trusted yet, so forwarding fields are never read for the
   client's address; the public view of a trusted proxy's comes with
   --http-trusted-proxy. Pure. */

#include "pl_net.h"
#include "http_parse.h"

/* 1 for a peer of 127.0.0.1, ::1 or ::ffff:127.0.0.1 whose request has none of Forwarded,
   X-Forwarded-For, -Host, -Proto, -Port, -Prefix and X-Real-IP. */
int HttpView_IsLocal(const PlAddress *peer, const HttpRequest *request);

#endif /* HTTP_VIEW_H */
