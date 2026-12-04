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
#include "grph.h"
#include "library.h"
#include "place.h"
#include "pl.h"
#include "u_sstream_ex.h"
#include "vgor.h"
#include "vgor_inner.h"

typedef struct VgorChecking
{
    const char *path;
    const char *roots[VGOR_ROOTS_MAX];
    uint32_t rootCount;
    Library library;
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

/* An instance whose file or symbol is not there: the file, the instance and why, with a
   name for it. */
static void vgorSayInstance(const VgorChecking *checking, const GrphInstance *instance, DcStr file, const char *what,
                            DcStr about, const char *name)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, checking->path);
    U_sstream_put_str(&line.ss, ": instance ");
    U_sstream_put_ulonglong(&line.ss, instance->id);
    U_sstream_put_str(&line.ss, ": ");
    U_sstream_put_strn(&line.ss, file.text, file.length);
    U_sstream_put_str(&line.ss, what);
    U_sstream_put_strn(&line.ss, about.text, about.length);
    U_sstream_put_str(&line.ss, " [");
    U_sstream_put_str(&line.ss, name);
    U_sstream_put_str(&line.ss, "]");
    VgorSay_End(&line);
}

/* Each instance's file found in the roots and its symbol in it, as render draws them; the
   count of those not there, each said. DC_ERR_NO_SPACE past the run's memory. */
static DcStatus vgorCheckLibrary(const VgorChecking *checking, const GrphDoc *doc, uint32_t *missing)
{
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    const GrphDoc *found = 0;
    char path[PL_PATH_MAX];
    GrphFaultAt fault;
    DcStr file;
    DcStr last = DC_STR("");
    DcStatus status = DC_ERR_NOT_FOUND;
    uint32_t i;

    *missing = 0;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        file = doc->texts[instances[i].file];

        if (file.length == 0)
            continue;

        if (!Library_IsName(file))
        {
            vgorSayInstance(checking, &instances[i], file, " is no library name", DC_STR(""), "library-name");
            *missing += 1;
            continue;
        }

        if (!DcStr_Equal(file, last))
        {
            status = VgorLibrary_Find(checking->roots, checking->rootCount, file, &found, path, &fault);
            last = file;

            if (status == DC_ERR_NO_SPACE)
                return status;

            if (status == DC_ERR_INVALID)
                VgorCheck_SayFault(path, &fault);
        }

        if (status == DC_ERR_NOT_FOUND)
        {
            vgorSayInstance(checking, &instances[i], file, " is in no root", DC_STR(""), "library-file");
            *missing += 1;
        }
        else if (status == DC_ERR_INVALID)
        {
            *missing += 1;
        }
        else if (doc->texts[instances[i].symbolName].length > 0 &&
                 !VgorLibrary_Symbol(found, doc->texts[instances[i].symbolName]))
        {
            vgorSayInstance(checking, &instances[i], file, " has no symbol named ", doc->texts[instances[i].symbolName],
                            "library-symbol");
            *missing += 1;
        }
    }

    return DC_OK;
}

static void vgorSayPlace(void *context, const GrphInstance *mark, const GrphInstance *other)
{
    const VgorChecking *checking = context;
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, checking->path);
    U_sstream_put_str(&line.ss, ": warning: mark ");
    U_sstream_put_ulonglong(&line.ss, mark->id);
    U_sstream_put_str(&line.ss, " at its reach");

    if (other)
    {
        U_sstream_put_str(&line.ss, " meets instance ");
        U_sstream_put_ulonglong(&line.ss, other->id);
        U_sstream_put_str(&line.ss, " [mark-overlap]");
    }
    else
    {
        U_sstream_put_str(&line.ss, " meets a wall [mark-wall]");
    }

    VgorSay_End(&line);
}

/* A drawing's marks posed at their reach, what each meets said as a warning, which changes
   nothing of the file's check. DC_ERR_NO_SPACE past the run's memory. */
static DcStatus vgorCheckPlaces(VgorChecking *checking, const GrphDoc *doc)
{
    Arena *arena = VgorRun_Arena();
    const GrphSymbol *symbol = 0;
    PoseRequest request;
    PoseGiven *given;
    PoseOps ops;
    uint32_t givenCount;
    uint32_t said;
    uint8_t *used;
    DcStatus status;

    if (Pose_Root(doc, DC_STR(""), &symbol) != DC_OK || symbol)
        return DC_OK;

    status = VgorLibrary_Gather(checking->roots, checking->rootCount, doc, &checking->library, 0);

    if (status == DC_OK)
        status = Place_Reach(doc, &checking->library, arena, &given, &givenCount);

    if (status != DC_OK)
        return status;

    used = Arena_Alloc(arena, givenCount + 1u, 1);

    if (!used)
        return DC_ERR_NO_SPACE;

    Dc_memset(&request, 0, sizeof(request));
    request.doc = doc;
    request.library = &checking->library;
    request.given = given;
    request.givenCount = givenCount;
    request.used = used;
    request.time = PLACE_TIME;
    status = Pose_Make(&request, arena, &ops);

    if (status == DC_OK)
        status = Place_Find(doc, &ops, arena, vgorSayPlace, checking, &said);

    return status;
}

/* VGOR_EXIT_DONE when the file is good, else why not said. */
static int vgorCheckFile(VgorChecking *checking, const char *path)
{
    Arena *arena = VgorRun_Arena();
    GrphFaultAt fault;
    GrphDoc doc;
    const uint8_t *octets;
    uint32_t length;
    uint32_t problems;
    uint32_t missing = 0;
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

    checking->path = path;

    if (status == DC_OK)
        status = Grph_Check(&doc, arena, vgorSayProblem, checking, &problems);

    if (status == DC_OK)
        status = vgorCheckLibrary(checking, &doc, &missing);

    if (status != DC_OK)
    {
        vgorSayDone(path, ": too large for vgor's memory");
        return VGOR_EXIT_REFUSED;
    }

    if (problems > 0 || missing > 0)
        return VGOR_EXIT_REFUSED;

    if (vgorCheckPlaces(checking, &doc) != DC_OK)
    {
        vgorSayDone(path, ": too large for vgor's memory");
        return VGOR_EXIT_REFUSED;
    }

    vgorSayDone(path, ": good");
    return VGOR_EXIT_DONE;
}

int VgorCheck_Run(int argc, const char *const *argv)
{
    VgorChecking checking;
    int worst = VGOR_EXIT_DONE;
    int files = 0;
    int result;
    int i;

    Dc_memset(&checking, 0, sizeof(checking));

    for (i = 0; i + 1 < argc; i++)
    {
        if (!Dc_streq(argv[i], "--root"))
            continue;

        if (checking.rootCount == VGOR_ROOTS_MAX)
        {
            VgorSay_Text("vgor: more roots than 8");
            return VGOR_EXIT_WRONG;
        }

        checking.roots[checking.rootCount] = argv[i + 1];
        checking.rootCount++;
        i++;
    }

    if (checking.rootCount == 0)
    {
        checking.roots[0] = VGOR_ROOT_DEFAULT;
        checking.rootCount = 1;
    }

    for (i = 0; i < argc; i++)
    {
        if (Dc_streq(argv[i], "--root"))
        {
            i++;
            continue;
        }

        result = vgorCheckFile(&checking, argv[i]);
        files++;

        if (result > worst)
            worst = result;
    }

    if (files == 0 || (argc > 0 && Dc_streq(argv[argc - 1], "--root")))
    {
        VgorSay_Text("usage: vgor check <file>... [--root <dir>]...");
        return VGOR_EXIT_WRONG;
    }

    return worst;
}
