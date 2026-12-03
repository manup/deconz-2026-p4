/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "pl.h"
#include "u_sstream_ex.h"
#include "vgor_inner.h"

void VgorSay_Begin(VgorLine *line)
{
    U_sstream_init(&line->ss, line->text, VGOR_LINE_MAX - 1);
}

void VgorSay_End(VgorLine *line)
{
    uint32_t length = U_sstream_pos(&line->ss);

    line->text[length] = '\n';
    (void)Pl_ConsoleWrite(line->text, length + 1);
}

void VgorSay_Text(const char *text)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, text);
    VgorSay_End(&line);
}
