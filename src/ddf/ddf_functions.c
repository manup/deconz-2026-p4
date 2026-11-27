/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_functions.h"
#include "dc_mem.h"
#include "dc_str.h"

#define DDF_FUNCTION_SCRIPT_NAME_MAX 64  /* a built-in script's file name, at most */

/* A script beside a built-in function file: every file is at the table's top, "/<name>". */
static DcStatus ddfFunctionScript(void *context, const char *path, const char *script, const char **text,
                                  uint32_t *length)
{
    const HttpFiles *files = DdfFunctionFiles();
    DcStr name = DcStr_Bounded(script, DDF_FUNCTION_SCRIPT_NAME_MAX);
    uint32_t i;

    (void)context;
    (void)path;

    for (i = 0; i < files->count; i++)
    {
        if (files->files[i].pathLength == name.length + 1 &&
            DcStr_Equal(DcStr_Make(files->files[i].path + 1, name.length), name))
        {
            *text = (const char *)files->files[i].octets;
            *length = files->files[i].length;
            return DC_OK;
        }
    }

    return DC_ERR_NOT_FOUND;
}

uint32_t DdfFunctions_Load(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                           const char **refusal)
{
    const HttpFiles *files = DdfFunctionFiles();
    DdfScriptReader reader = { ddfFunctionScript, 0 };
    DdfCompileReport report;
    uint32_t taken = 0;
    uint32_t i;

    *refusal = 0;

    for (i = 0; i < files->count; i++)
    {
        if (!DcStr_EndsWith(DcStr_Make(files->files[i].path, files->files[i].pathLength), DC_STR(".json")))
            continue;

        if (DdfGeneric_AddFunctionFile(generic, (const char *)files->files[i].octets, files->files[i].length,
                                       files->files[i].path, &reader, arena, tokens, tokenMax, &report) == DC_OK &&
            report.scriptsRefused == 0)
            taken++;
        else if (!*refusal && report.refusal)
            *refusal = report.refusal;
        else if (!*refusal)
            *refusal = report.scriptRefusal;
    }

    return taken;
}
