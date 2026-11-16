/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* pl.h's paths that need no system call, the same on every platform: '/' is a
   separator on Windows too. */

#include "pl.h"
#include "u_sstream_ex.h"

DcStatus Pl_PathJoin(char *out, uint32_t cap, const char *dir, const char *name)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, dir);

    if (dir[0] != '\0' && name[0] != '\0')
        U_sstream_put_char(&ss, '/');

    U_sstream_put_str(&ss, name);

    if (ss.status != U_SSTREAM_OK)
    {
        if (cap > 0)
            out[0] = '\0';

        return DC_ERR_NO_SPACE;
    }

    return DC_OK;
}
