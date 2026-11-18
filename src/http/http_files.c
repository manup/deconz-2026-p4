/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "http_files.h"

const HttpFile *HttpFiles_Find(const HttpFiles *files, DcStr path)
{
    uint32_t i;

    if (path.length == 1 && path.text[0] == '/')
        path = DC_STR("/index.html");

    if (DcStr_Contains(path, DC_STR("..")) || DcStr_Contains(path, DC_STR("\\")) || DcStr_Contains(path, DC_STR("%")))
        return 0;

    for (i = 0; i < files->count; i++)
    {
        if (DcStr_Equal(path, DcStr_Make(files->files[i].path, files->files[i].pathLength)))
            return &files->files[i];
    }

    return 0;
}
