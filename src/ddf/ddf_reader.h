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
    const char *scriptRoot;         /* of the files whose scripts are read */
    cj_token tokens[DDF_TOKEN_MAX];
} DdfReader;

/* root/relative into reader->file: DC_OK and its length; DC_ERR_NOT_FOUND when it cannot
   be read, or is larger than the reader. */
DcStatus DdfReader_File(DdfReader *reader, const char *root, const char *relative, uint32_t *length);

/* The scripts of the files under root, each relative to its file's directory, as legacy
   reads one (canonicalPath + "/" + script), into reader->script. */
DdfScriptReader DdfReader_Scripts(DdfReader *reader, const char *root);

#endif /* DDF_READER_H */
