/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_GRAPHICS_API_H
#define REST_GRAPHICS_API_H

/* /graphics, p4's own: the graphic files' library, listed, each file read, uploaded and
   removed, a style's file by ?style=<style>. A file put or removed makes an event, which the
   REST actor sends to the sockets that asked for graphics' events alone. On the core thread,
   as every REST call. */

#include <stdint.h>
#include "rest_api.h"
#include "graphics_files.h"

/* The library of the roots named, either 0 or empty for none, scanned. */
void RestGraphicsApi_Init(const char *shipped, const char *uploads);

/* 1 for a request whose body goes to a file: a PUT of /api/<key>/graphics/<kind>/<name>.
   Pure: the http actor asks it on its own thread. */
int RestGraphicsApi_TakesFile(uint8_t method, DcStr path);

RestCallResult RestGraphicsApi_Call(const RestCall *call);

/* The event the last call made, written into out: 1, else 0 for none. */
int RestGraphicsApi_TakeEvent(JsonWrite *out);

#endif /* REST_GRAPHICS_API_H */
