/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_ROOT_H
#define HTTP_ROOT_H

/* A web root: a directory whose files a site serves as they lie, looked up on every
   request, so an edit shows at the next one.

   A request's path names a file under the root only when, decoded once, none of its
   segments is empty but a last one, starts with a dot, or holds a backslash, a colon or a
   control octet; and when the file's real path, every link resolved, still lies under the
   root's real path, no segment of it there starting with a dot. A directory serves its
   index.html, never a listing; only a regular file is opened, and served only when the
   file opened lies there still. A file's tag is made of its number, its change time and
   its size, so it changes with every edit without the file being read. */

#include <stdint.h>
#include "dc_str.h"
#include "pl.h"

#define HTTP_ROOT_FILE_BYTES_MAX (64u * 1024 * 1024)    /* a larger file is not served */
#define HTTP_ROOT_ETAG_MAX 56                           /* three 64-bit numbers in hex, quoted */
#define HTTP_ROOT_INDEX "index.html"

typedef struct HttpRootFile
{
    PlFile file;                    /* open to read, the caller's to close */
    uint64_t size;
    DcStr type;                     /* its Content-Type, static */
    char etag[HTTP_ROOT_ETAG_MAX];  /* quoted, as the ETag field has it */
    uint32_t etagLength;
} HttpRootFile;

/* A request's path, "/js/main.js" as it came, as the path under the root it names,
   "js/main.js", into out, terminated; HTTP_ROOT_INDEX after a last "/". DC_ERR_INVALID
   when the path is refused, DC_ERR_NO_SPACE when it does not fit cap; out empty for either. */
DcStatus HttpRoot_Path(DcStr path, char *out, uint32_t cap, uint32_t *length);

/* The Content-Type of a file by its name's extension, of any case; application/octet-stream
   for one not known. */
DcStr HttpRoot_Type(DcStr name);

/* A file's tag, quoted, into out of HTTP_ROOT_ETAG_MAX octets; its length. */
uint32_t HttpRoot_Etag(const PlFileInfo *info, char *out);

/* The file a request's path names under root, opened: DC_ERR_NOT_FOUND when it names none
   there, DC_ERR_NO_SPACE when the file is larger than HTTP_ROOT_FILE_BYTES_MAX. */
DcStatus HttpRoot_Open(const char *root, DcStr path, HttpRootFile *out);

#endif /* HTTP_ROOT_H */
