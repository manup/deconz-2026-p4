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

/* /graphics, p4's own: the graphic files' library (graphics_files.h), listed, each file
   read, uploaded and removed.

     GET    /graphics                 every file by its name: its size, its SHA-1, whether
                                      shipped, whether uploaded (an upload before a shipped
                                      file of its name); a style's file as
                                      styles/<style>/<kind>/<name>, with its style
     GET    /graphics/<kind>/<name>   the file, sent from where it lies, its SHA-1 its etag;
                                      with ?style=<style> the style's file, else the
                                      library's, for a style not known too
     PUT    /graphics/<kind>/<name>   the body taken into a part file once its name, its
                                      length and the uploads' total allow it, then checked
                                      and put in place; 400, 413 or 507 before a byte is
                                      written
     DELETE /graphics/<kind>/<name>   the upload removed, a shipped file of its name shown
                                      again; a file only shipped stays, 403

   PUT and DELETE with ?style=<style> write and remove a style's file; a style not of the
   form is refused, 400.

   A file put or removed makes an event, {"e": "added" | "changed" | "deleted", "hash",
   "id": its name, "r": "graphics", "style" of a style's file, "t": "event"}, which the
   REST actor sends to the sockets that asked for graphics' events alone. On the core
   thread, as every REST call. */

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
