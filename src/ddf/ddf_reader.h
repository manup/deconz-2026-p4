/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_READER_H
#define DDF_READER_H

/* A DDF directory's files read through the platform's file calls: one file at a time, the
   scripts of the file being compiled, and the tokens to parse it with. The scan's at the
   start, the compile's when a device asks for its DDF. The caller's struct, large: static
   storage; what it reads stays valid until its next read. */

#include <stdint.h>
#include "dc_status.h"
#include "ddf_compile.h"
#include "ddf_index.h"
#include "json_parse.h"
#include "pl.h"

#define DDF_READER_FILE_MAX (64 * 1024)   /* the largest legacy DDF is 22 KB */

typedef struct DdfReader
{
    char file[DDF_READER_FILE_MAX];
    char script[DDF_READER_FILE_MAX];
    char path[PL_PATH_MAX];
    char scriptPath[PL_PATH_MAX];
    cj_token tokens[DDF_TOKEN_MAX];
} DdfReader;

/* A script reader of the files under one root, through a reader: the caller's, as long as
   a compile uses it. */
typedef struct DdfReaderScripts
{
    DdfScriptReader scripts;        /* what the compile is given */
    DdfReader *reader;
    const char *root;
} DdfReaderScripts;

/* root/relative read: DC_OK, its text, valid until the reader's next file, and its length;
   DC_ERR_NOT_FOUND when it cannot be read, or is larger than the reader. */
DcStatus DdfReader_File(DdfReader *reader, const char *root, const char *relative, const char **text,
                        uint32_t *length);

/* Scripts read from root, each relative to its file's directory, as legacy reads one
   (canonicalPath + "/" + script). */
void DdfReader_Scripts(DdfReaderScripts *scripts, DdfReader *reader, const char *root);

#endif /* DDF_READER_H */
