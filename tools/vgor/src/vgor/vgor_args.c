/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "vgor_inner.h"

int VgorArgs_Parse(int argc, const char *const *argv, VgorArgs *args)
{
    int i;

    Dc_memset(args, 0, sizeof(*args));

    for (i = 0; i < argc; i++)
    {
        if (Dc_streq(argv[i], "--host") && i + 1 < argc)
        {
            i++;
            args->host = argv[i];
        }
        else if (Dc_streq(argv[i], "--key-file") && i + 1 < argc)
        {
            i++;
            args->keyFile = argv[i];
        }
        else if (argv[i][0] == '-' && argv[i][1] == '-')
        {
            return 0;
        }
        else if (args->positionalCount < VGOR_POSITIONAL_MAX)
        {
            args->positional[args->positionalCount] = argv[i];
            args->positionalCount++;
        }
        else
        {
            return 0;
        }
    }

    return 1;
}
