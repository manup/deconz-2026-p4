/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_FILES_H
#define HTTP_FILES_H

/* Files built into the program, served as they are: a table the build makes
   (cmake/embed_files.cmake), handed to the http actor by whom owns it, so the http
   layer knows no page of its own. Each file's tag is its SHA-1, so a reload is a 304
   until the program changes. */

#include <stdint.h>
#include "dc_str.h"

typedef struct HttpFile
{
    const char *path;               /* "/index.html" */
    uint32_t pathLength;
    const char *type;               /* the Content-Type */
    const uint8_t *octets;
    uint32_t length;
    const char *etag;               /* quoted, as the ETag field has it */
} HttpFile;

typedef struct HttpFiles
{
    const HttpFile *files;
    uint32_t count;
} HttpFiles;

/* The file at path: "/" is "/index.html"; 0 for none. A path with "..", a backslash
   or a "%" is none: no file is named so. */
const HttpFile *HttpFiles_Find(const HttpFiles *files, DcStr path);

#endif /* HTTP_FILES_H */
