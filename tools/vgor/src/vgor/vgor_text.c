/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "grph.h"
#include "grph_text.h"
#include "u_sstream_ex.h"
#include "vgor.h"
#include "vgor_inner.h"

/* Why a text was not compiled, at its line and column, both from 1. */
static void vgorSayTextFault(const char *path, DcStr text, const GrphTextFaultAt *fault)
{
    VgorLine line;
    uint32_t row = 1;
    uint32_t column = 1;
    uint32_t i;

    for (i = 0; i < fault->at && i < text.length; i++)
    {
        column++;

        if (text.text[i] == '\n')
        {
            row++;
            column = 1;
        }
    }

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, path);
    U_sstream_put_char(&line.ss, ':');
    U_sstream_put_ulonglong(&line.ss, row);
    U_sstream_put_char(&line.ss, ':');
    U_sstream_put_ulonglong(&line.ss, column);
    U_sstream_put_str(&line.ss, ": ");
    U_sstream_put_str(&line.ss, GrphText_FaultText(fault->fault));
    VgorSay_End(&line);
}

static void vgorSayWhy(const char *path, const char *why)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, path);
    U_sstream_put_str(&line.ss, why);
    VgorSay_End(&line);
}

int VgorText_Compile(int argc, const char *const *argv)
{
    Arena *arena = VgorRun_Arena();
    GrphTextFaultAt fault;
    GrphDoc doc;
    const uint8_t *octets;
    uint32_t length;
    uint32_t written;
    DcStr text;
    DcStatus status;

    if (argc != 2)
    {
        VgorSay_Text("usage: vgor compile <text> <file>");
        return VGOR_EXIT_WRONG;
    }

    Arena_Reset(arena);
    status = VgorFile_ReadText(argv[0], &octets, &length);

    if (status == DC_ERR_NO_SPACE)
        return VGOR_EXIT_REFUSED;

    if (status != DC_OK)
        return VGOR_EXIT_WRONG;

    text = DcStr_Make((const char *)octets, length);

    if (GrphText_Compile(text, arena, &doc, &fault) != DC_OK)
    {
        vgorSayTextFault(argv[0], text, &fault);
        return VGOR_EXIT_REFUSED;
    }

    status = Grph_Write(&doc, arena, VgorRun_Out(), GRPH_FILE_MAX, &written);

    if (status == DC_ERR_NO_SPACE && written > GRPH_FILE_MAX)
    {
        vgorSayWhy(argv[0], ": its file would pass 1 MiB, the most a gateway takes");
        return VGOR_EXIT_REFUSED;
    }

    if (status != DC_OK)
    {
        vgorSayWhy(argv[0], ": too large for vgor's memory");
        return VGOR_EXIT_REFUSED;
    }

    if (VgorFile_Write(argv[1], VgorRun_Out(), written) != DC_OK)
        return VGOR_EXIT_WRONG;

    return VGOR_EXIT_DONE;
}

int VgorText_Decompile(int argc, const char *const *argv)
{
    Arena *arena = VgorRun_Arena();
    GrphFaultAt fault;
    GrphDoc doc;
    const uint8_t *octets;
    uint32_t length;
    uint32_t written;
    DcStatus status;

    if (argc != 2)
    {
        VgorSay_Text("usage: vgor decompile <file> <text>");
        return VGOR_EXIT_WRONG;
    }

    Arena_Reset(arena);
    status = VgorFile_Read(argv[0], &octets, &length);

    if (status == DC_ERR_NO_SPACE)
        return VGOR_EXIT_REFUSED;

    if (status != DC_OK)
        return VGOR_EXIT_WRONG;

    status = Grph_Read(octets, length, arena, &doc, &fault);

    if (status == DC_ERR_INVALID)
    {
        VgorCheck_SayFault(argv[0], &fault);
        return VGOR_EXIT_REFUSED;
    }

    if (status == DC_OK)
        status = GrphText_Decompile(&doc, arena, (char *)VgorRun_Out(), GRPH_TEXT_MAX, &written);

    if (status != DC_OK)
    {
        vgorSayWhy(argv[0], ": its text would pass 2 MiB, the most vgor compiles, or vgor's memory");
        return VGOR_EXIT_REFUSED;
    }

    if (VgorFile_Write(argv[1], VgorRun_Out(), written) != DC_OK)
        return VGOR_EXIT_WRONG;

    return VGOR_EXIT_DONE;
}
