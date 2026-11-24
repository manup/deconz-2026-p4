/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include <stdio.h>
#include <string.h>
#include "harness_device.h"
#include "ddf_items.h"

/* the device file names its items as "name": "attr/zonetype"; their files are attr_zonetype_item.json */
static void harnessItemsOf(const char *octets, uint32_t length, DdfGeneric *generic, Arena *arena, cj_token *tokens,
                           uint32_t tokenMax)
{
    static char text[8192];         /* the file, terminated: a built-in file is not */
    const HttpFiles *files = DdfItemFiles();
    DdfCompileReport report;
    const char *at = text;
    const char *end;
    const HttpFile *file;
    char name[64];
    char path[96];
    DcAtom atom;
    size_t n;
    size_t i;

    if (length >= sizeof(text))
        return;

    memcpy(text, octets, length);
    text[length] = '\0';
    end = text + length;

    while ((at = strstr(at, "\"name\": \"")) != 0 && at < end)
    {
        at += 9;

        for (n = 0; at + n < end && at[n] != '"' && n < sizeof(name) - 1; n++)
            name[n] = at[n];

        name[n] = '\0';

        if (DcAtoms_Find(generic->atoms, DcStr_Bounded(name, sizeof(name)), &atom) == DC_OK &&
            DdfGeneric_Item(generic, atom))
            continue;

        for (i = 0; i < n; i++)
        {
            if (name[i] == '/')
                name[i] = '_';
        }

        snprintf(path, sizeof(path), "/%s_item.json", name);
        file = HttpFiles_Find(files, DcStr_Bounded(path, sizeof(path)));

        if (file)
            (void)DdfGeneric_AddFile(generic, (const char *)file->octets, file->length, file->path, 0, arena, tokens,
                                     tokenMax, &report);
    }
}

DcStatus Harness_DeviceResource(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax)
{
    const HttpFile *file = HttpFiles_Find(DdfResourceFiles(), DC_STR("/device.json"));
    const char *refusal = 0;

    if (!file)
        return DC_ERR_NOT_FOUND;

    harnessItemsOf((const char *)file->octets, file->length, generic, arena, tokens, tokenMax);
    return DdfItems_LoadDevice(generic, arena, tokens, tokenMax, &refusal);
}
