/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_reader.h"
#include "dc_mem.h"

DcStatus DdfReader_File(DdfReader *reader, const char *root, const char *relative, const char **text,
                        uint32_t *length)
{
    if (Pl_PathJoin(reader->path, PL_PATH_MAX, root, relative) != DC_OK ||
        Pl_ReadFile(reader->path, (uint8_t *)reader->file, DDF_READER_FILE_MAX, length) != DC_OK)
        return DC_ERR_NOT_FOUND;

    *text = reader->file;
    return DC_OK;
}

static DcStatus ddfReaderScript(void *context, const char *path, const char *script, const char **text,
                                uint32_t *length)
{
    DdfReaderScripts *scripts = (DdfReaderScripts *)context;
    DdfReader *reader = scripts->reader;
    char relative[PL_PATH_MAX];
    uint32_t directory = Dc_strnlen(path, PL_PATH_MAX);
    uint32_t scriptLength = Dc_strnlen(script, PL_PATH_MAX);

    while (directory > 0 && path[directory - 1] != '/')
        directory--;

    if (directory + scriptLength + 1 > PL_PATH_MAX)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(relative, path, directory);
    Dc_memcpy(relative + directory, script, scriptLength + 1);

    if (Pl_PathJoin(reader->scriptPath, PL_PATH_MAX, scripts->root, relative) != DC_OK ||
        Pl_ReadFile(reader->scriptPath, (uint8_t *)reader->script, DDF_READER_FILE_MAX, length) != DC_OK)
        return DC_ERR_NOT_FOUND;

    *text = reader->script;
    return DC_OK;
}

void DdfReader_Scripts(DdfReaderScripts *scripts, DdfReader *reader, const char *root)
{
    scripts->scripts.read = ddfReaderScript;
    scripts->scripts.context = scripts;
    scripts->reader = reader;
    scripts->root = root;
}
