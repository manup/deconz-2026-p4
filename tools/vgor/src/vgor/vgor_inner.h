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
#include "u_sstream.h"

#define VGOR_ARENA_SIZE (16u * 1024u * 1024u)   /* the documents of a run, and their scratch */
#define VGOR_OUT_SIZE (8u * 1024u * 1024u)      /* what a command writes: a file, a text form */
#define VGOR_LINE_MAX 512

typedef struct VgorLine
{
    U_SStream ss;
    char text[VGOR_LINE_MAX];
} VgorLine;

/* The run's arena, reset by each command. */
Arena *VgorRun_Arena(void);

/* The file at path into the run's file buffer: DC_OK and its octets, or a line said why
   not and DC_ERR_NOT_FOUND, DC_ERR_NO_SPACE or DC_ERR_IO. */
DcStatus VgorFile_Read(const char *path, const uint8_t **octets, uint32_t *length);

void VgorSay_Begin(VgorLine *line);
/* The line, a line feed after it, to the standard error stream. */
void VgorSay_End(VgorLine *line);
void VgorSay_Text(const char *text);

/* The run's buffer for what a command writes. */
uint8_t *VgorRun_Out(void);

/* length octets as the whole file at path, or a line said why not. */
DcStatus VgorFile_Write(const char *path, const uint8_t *data, uint32_t length);

int VgorCheck_Run(int argc, const char *const *argv);
/* Why a reader refused the file at path, and where. */
void VgorCheck_SayFault(const char *path, const GrphFaultAt *fault);
int VgorText_Compile(int argc, const char *const *argv);
int VgorText_Decompile(int argc, const char *const *argv);

#endif /* VGOR_INNER_H */
