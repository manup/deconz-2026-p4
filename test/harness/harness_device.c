/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_sstream_ex.h"
#include "harness_device.h"
#include "ddf_items.h"

#define HARNESS_NAME_MARK "\"name\": \""

/* the device file names its items as "name": "attr/zonetype"; their files are attr_zonetype_item.json */
static void harnessItemsOf(const char *octets, uint32_t length, DdfGeneric *generic, Arena *arena, cj_token *tokens,
                           uint32_t tokenMax)
{
    const HttpFiles *files = DdfItemFiles();
    DdfCompileReport report;
    const HttpFile *file;
    U_SStream device;
    U_SStream ss;
    char path[96];
    DcAtom atom;
    DcStr name;
    uint32_t at;
    uint32_t n;
    uint32_t i;

    U_sstream_init_read(&device, octets, length);

    while (U_sstream_find(&device, HARNESS_NAME_MARK))
    {
        at = U_sstream_pos(&device) + (uint32_t)sizeof(HARNESS_NAME_MARK) - 1;
        n = 0;

        while (at + n < length && octets[at + n] != '"')
            n++;

        U_sstream_seek(&device, at + n);
        name = DcStr_Make(octets + at, n);

        if (DcAtoms_Find(generic->atoms, name, &atom) == DC_OK && DdfGeneric_Item(generic, atom))
            continue;

        U_sstream_init(&ss, path, sizeof(path));
        U_sstream_put_char(&ss, '/');

        for (i = 0; i < n; i++)
        {
            if (name.text[i] == '/')
                U_sstream_put_char(&ss, '_');
            else
                U_sstream_put_char(&ss, name.text[i]);
        }

        U_sstream_put_str(&ss, "_item.json");

        if (ss.status != U_SSTREAM_OK)
            continue;

        file = HttpFiles_Find(files, DcStr_Make(path, U_sstream_pos(&ss)));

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
