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
#include "harness.h"

static unsigned s_checks;
static unsigned s_failures;

void Harness_Check(int isTrue, const char *what, const char *file, int line)
{
    s_checks++;

    if (isTrue)
        return;

    s_failures++;
    fprintf(stderr, "%s:%d: check failed: %s\n", file, line, what);
}

int Harness_Finish(const char *suite)
{
    fprintf(stderr, "%s: %u checks, %u failed\n", suite, s_checks, s_failures);

    if (s_failures != 0)
        return 1;

    return 0;
}
