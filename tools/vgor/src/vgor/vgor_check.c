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
#include "u_sstream_ex.h"
#include "vgor.h"
#include "vgor_inner.h"

typedef struct VgorChecking
{
    const char *path;
} VgorChecking;

static void vgorPutField(U_SStream *ss, const GrphProblem *problem)
{
    const GrphChunkSpec *spec = Grph_ChunkSpec(problem->chunk);

    if (problem->field == GRPH_FIELD_NONE || !spec->fields[problem->field].name)
        return;

    U_sstream_put_str(ss, ", ");
    U_sstream_put_str(ss, spec->fields[problem->field].name);
}

/* A problem as a line: the file, the chunk and the record it is in, the field, the text. */
static void vgorSayProblem(void *context, const GrphProblem *problem)
{
    const VgorChecking *checking = context;
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, checking->path);
    U_sstream_put_str(&line.ss, ": ");
    U_sstream_put_str(&line.ss, Grph_ChunkSpec(problem->chunk)->tag);
    U_sstream_put_str(&line.ss, " record ");
    U_sstream_put_ulonglong(&line.ss, problem->record);
    vgorPutField(&line.ss, problem);

    if (problem->value != 0)
    {
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_ulonglong(&line.ss, problem->value);
    }

    U_sstream_put_str(&line.ss, ": ");
    U_sstream_put_str(&line.ss, Grph_ProblemText(problem->kind));
    U_sstream_put_str(&line.ss, " [");
    U_sstream_put_str(&line.ss, Grph_ProblemName(problem->kind));
    U_sstream_put_str(&line.ss, "]");
    VgorSay_End(&line);
}

void VgorCheck_SayFault(const char *path, const GrphFaultAt *fault)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, path);
    U_sstream_put_str(&line.ss, ": ");
    U_sstream_put_str(&line.ss, Grph_FaultText(fault->fault));
    U_sstream_put_str(&line.ss, ", at octet ");
    U_sstream_put_ulonglong(&line.ss, fault->at);
    U_sstream_put_str(&line.ss, " [");
    U_sstream_put_str(&line.ss, Grph_FaultName(fault->fault));
    U_sstream_put_str(&line.ss, "]");
    VgorSay_End(&line);
}

static void vgorSayDone(const char *path, const char *what)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, path);
    U_sstream_put_str(&line.ss, what);
    VgorSay_End(&line);
}

/* VGOR_EXIT_DONE when the file is good, else why not said. */
static int vgorCheckFile(const char *path)
{
    Arena *arena = VgorRun_Arena();
    VgorChecking checking;
    GrphFaultAt fault;
    GrphDoc doc;
    const uint8_t *octets;
    uint32_t length;
    uint32_t problems;
    DcStatus status;

    Arena_Reset(arena);

    status = VgorFile_Read(path, &octets, &length);

    if (status == DC_ERR_NO_SPACE)
        return VGOR_EXIT_REFUSED;

    if (status != DC_OK)
        return VGOR_EXIT_WRONG;

    status = Grph_Read(octets, length, arena, &doc, &fault);

    if (status == DC_ERR_INVALID)
    {
        VgorCheck_SayFault(path, &fault);
        return VGOR_EXIT_REFUSED;
    }

    checking.path = path;

    if (status == DC_OK)
        status = Grph_Check(&doc, arena, vgorSayProblem, &checking, &problems);

    if (status != DC_OK)
    {
        vgorSayDone(path, ": too large for vgor's memory");
        return VGOR_EXIT_REFUSED;
    }

    if (problems > 0)
        return VGOR_EXIT_REFUSED;

    vgorSayDone(path, ": good");
    return VGOR_EXIT_DONE;
}

int VgorCheck_Run(int argc, const char *const *argv)
{
    int worst = VGOR_EXIT_DONE;
    int result;
    int i;

    if (argc < 1)
    {
        VgorSay_Text("usage: vgor check <file>...");
        return VGOR_EXIT_WRONG;
    }

    for (i = 0; i < argc; i++)
    {
        result = vgorCheckFile(argv[i]);

        if (result > worst)
            worst = result;
    }

    return worst;
}
