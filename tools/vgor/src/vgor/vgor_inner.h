/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef VGOR_INNER_H
#define VGOR_INNER_H

/* What vgor's files share: the run's memory, a file read into it, the commands, and a
   line said. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "grph.h"
#include "grph_text.h"
#include "library.h"
#include "u_sstream.h"

#define VGOR_ARENA_SIZE (32u * 1024u * 1024u)   /* the documents of a run, a text's tokens, their scratch */
#define VGOR_LINE_MAX 512

typedef struct VgorLine
{
    U_SStream ss;
    char text[VGOR_LINE_MAX];
} VgorLine;

/* The run's arena, reset by each command. */
Arena *VgorRun_Arena(void);

/* The graphic file at path into the run's buffer: DC_OK and its octets, or a line said why
   not and DC_ERR_NOT_FOUND, DC_ERR_NO_SPACE past GRPH_FILE_MAX, or DC_ERR_IO. */
DcStatus VgorFile_Read(const char *path, const uint8_t **octets, uint32_t *length);
/* A text form at path, as VgorFile_Read, DC_ERR_NO_SPACE past GRPH_TEXT_MAX. */
DcStatus VgorFile_ReadText(const char *path, const uint8_t **octets, uint32_t *length);

void VgorSay_Begin(VgorLine *line);
/* The line, a line feed after it, to the standard error stream. */
void VgorSay_End(VgorLine *line);
void VgorSay_Text(const char *text);

/* The run's buffer for what a command writes, a file or a text form: GRPH_TEXT_MAX. */
uint8_t *VgorRun_Out(void);

/* length octets as the whole file at path, or a line said why not. */
DcStatus VgorFile_Write(const char *path, const uint8_t *data, uint32_t length);

int VgorCheck_Run(int argc, const char *const *argv);
/* Why a reader refused the file at path, and where. */
void VgorCheck_SayFault(const char *path, const GrphFaultAt *fault);
int VgorText_Compile(int argc, const char *const *argv);
int VgorText_Decompile(int argc, const char *const *argv);
int VgorRender_Run(int argc, const char *const *argv);

#define VGOR_ROOTS_MAX 8u
#define VGOR_ROOT_DEFAULT "graphics"    /* where the library is found unless roots are given */

/* A file's octets kept in the run's arena, where its document's texts stay, and read:
   Grph_Read's status, *fault set before anything is taken. */
DcStatus VgorLibrary_Read(const uint8_t *octets, uint32_t length, const GrphDoc **doc, GrphFaultAt *fault);
/* The file of a library name from the first of roots that holds it, path then its path, of
   PL_PATH_MAX: DC_OK and *doc; DC_ERR_NOT_FOUND when no root holds it; DC_ERR_INVALID, its
   fault in *fault; DC_ERR_NO_SPACE past the run's memory. */
DcStatus VgorLibrary_Find(const char *const *roots, uint32_t rootCount, DcStr name, const GrphDoc **doc,
                          char *path, GrphFaultAt *fault);
/* A file's first symbol of name, 0 when it has none. */
const GrphSymbol *VgorLibrary_Symbol(const GrphDoc *doc, DcStr name);
/* Every file doc's instances name, and theirs, from the roots, held by name in library; a
   file not found or refused held as none, and past the library's most the rest left out,
   each said when isSaid. DC_ERR_NO_SPACE when the run's memory cannot hold them. */
DcStatus VgorLibrary_Gather(const char *const *roots, uint32_t rootCount, const GrphDoc *doc, Library *library,
                            int isSaid);

#endif /* VGOR_INNER_H */
