/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A stub like the rest of the Windows port (docs/internal/status.md). */

#include "u_threads_ex.h"

int U_thread_set_name_self(const char *name)
{
    (void)name;
    return 0;
}
