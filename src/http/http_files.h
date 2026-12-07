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

/* Files built into the program, as they are: a table the build makes
   (cmake/embed_files.cmake), each file by its path, its type, its octets and its SHA-1 as
   its tag. The DDF layer's generic files and quirks are kept so. */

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

/* The file at path; 0 for none. A path with "..", a backslash or a "%" is none: no file
   is named so. */
const HttpFile *HttpFiles_Find(const HttpFiles *files, DcStr path);

#endif /* HTTP_FILES_H */
