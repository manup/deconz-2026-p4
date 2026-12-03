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
#include "pl.h"
#include "u_sstream_ex.h"
#include "harness.h"

#define HARNESS_LINE_MAX (PL_PATH_MAX + 512)

static unsigned s_checks;
static unsigned s_failures;

static void harnessPlace(U_SStream *ss, char text[HARNESS_LINE_MAX], const char *file, int line)
{
    U_sstream_init(ss, text, HARNESS_LINE_MAX);
    U_sstream_put_str(ss, file);
    U_sstream_put_char(ss, ':');
    U_sstream_put_long(ss, line);
}

void Harness_Check(int isTrue, const char *what, const char *file, int line)
{
    char text[HARNESS_LINE_MAX];
    U_SStream ss;

    s_checks++;

    if (isTrue)
        return;

    s_failures++;
    harnessPlace(&ss, text, file, line);
    U_sstream_put_str(&ss, ": check failed: ");
    U_sstream_put_strn(&ss, what, Dc_strnlen(what, HARNESS_LINE_MAX));
    U_sstream_put_char(&ss, '\n');

    if (ss.status != U_SSTREAM_OK)
    {
        harnessPlace(&ss, text, file, line);
        U_sstream_put_str(&ss, ": check failed, its words too long to print\n");
    }

    (void)Pl_ConsoleWrite(text, U_sstream_pos(&ss));
}

int Harness_Finish(const char *suite)
{
    char text[HARNESS_LINE_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, suite);
    U_sstream_put_str(&ss, ": ");
    U_sstream_put_ulonglong(&ss, s_checks);
    U_sstream_put_str(&ss, " checks, ");
    U_sstream_put_ulonglong(&ss, s_failures);
    U_sstream_put_str(&ss, " failed\n");
    (void)Pl_ConsoleWrite(text, U_sstream_pos(&ss));

    if (s_failures != 0)
        return 1;

    return 0;
}
