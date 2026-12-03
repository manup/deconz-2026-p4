/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "check.h"
#include "pl.h"
#include "u_sstream_ex.h"

#define CHECK_LINE_MAX 512

static uint32_t s_checks;
static uint32_t s_failures;

static void checkSay(U_SStream *ss, char *text)
{
    uint32_t length = U_sstream_pos(ss);

    text[length] = '\n';
    (void)Pl_ConsoleWrite(text, length + 1);
}

void Check_That(int isTrue, const char *what, const char *file, int line)
{
    char text[CHECK_LINE_MAX];
    U_SStream ss;

    s_checks++;

    if (isTrue)
        return;

    s_failures++;
    U_sstream_init(&ss, text, CHECK_LINE_MAX - 1);
    U_sstream_put_str(&ss, file);
    U_sstream_put_char(&ss, ':');
    U_sstream_put_long(&ss, line);
    U_sstream_put_str(&ss, ": check failed: ");
    U_sstream_put_str(&ss, what);
    checkSay(&ss, text);
}

int Check_Finish(const char *suite)
{
    char text[CHECK_LINE_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, CHECK_LINE_MAX - 1);
    U_sstream_put_str(&ss, suite);
    U_sstream_put_str(&ss, ": ");
    U_sstream_put_ulonglong(&ss, s_checks);
    U_sstream_put_str(&ss, " checks, ");
    U_sstream_put_ulonglong(&ss, s_failures);
    U_sstream_put_str(&ss, " failed");
    checkSay(&ss, text);

    if (s_failures != 0)
        return 1;

    return 0;
}

int Check_ReadFile(const char *path, uint8_t *out, uint32_t cap, uint32_t *length)
{
    char full[PL_PATH_MAX];

    if (Pl_PathJoin(full, sizeof(full), VGOR_TREE_ROOT, path) != DC_OK)
        return 0;

    return Pl_ReadFile(full, out, cap, length) == DC_OK;
}

int Check_Cases(const char *name, CheckCases *cases)
{
    char path[PL_PATH_MAX];
    DcStr rest;
    DcStr line;
    DcStr hex;
    uint32_t length;
    uint32_t used = 0;
    uint32_t written;

    cases->count = 0;

    if (Pl_PathJoin(path, sizeof(path), "docs/formats/graphics/conformance", name) != DC_OK)
        return 0;

    if (!Check_ReadFile(path, (uint8_t *)cases->text, CHECK_CASES_SIZE, &length))
        return 0;

    rest = DcStr_Make(cases->text, length);

    while (DcStr_Split(&rest, '\n', &line))
    {
        if (line.length == 0 || line.text[0] == '#')
            continue;

        if (cases->count == CHECK_CASES_MAX)
            return 0;

        hex = line;

        if (!DcStr_Split(&hex, ' ', &cases->cases[cases->count].name))
            return 0;

        if (DcStr_HexOctets(hex, cases->octets + used, CHECK_CASES_SIZE - used, &written) != DC_OK)
            return 0;

        cases->cases[cases->count].octets = cases->octets + used;
        cases->cases[cases->count].length = written;
        cases->count++;
        used += written;
    }

    return 1;
}
