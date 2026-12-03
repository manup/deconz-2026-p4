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
#include "http_message.h"
#include "pl_net.h"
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

#define VGOR_POSITIONAL_MAX 4

/* A command's arguments: its files and names in their order, its options by name. */
typedef struct VgorArgs
{
    const char *positional[VGOR_POSITIONAL_MAX];
    uint32_t positionalCount;
    const char *host;           /* --host */
    const char *keyFile;        /* --key-file */
} VgorArgs;

/* 0 for an option not known, one without its value, or too many arguments. */
int VgorArgs_Parse(int argc, const char *const *argv, VgorArgs *args);

/* One request to a gateway and its answer. */
typedef struct VgorExchange
{
    const uint8_t *head;
    uint32_t headLength;
    const uint8_t *body;
    uint32_t bodyLength;
    int expectsContinue;
    uint8_t *answer;            /* what the gateway answers comes here, cap octets at most */
    uint32_t cap;
} VgorExchange;

/* The request sent and its final answer read, an interim 100 Continue let through, the body
   held back when a final answer comes first: DC_OK; DC_ERR_IO when the gateway cannot be
   reached or the connection fails; DC_ERR_WOULD_BLOCK when it does not answer in time;
   DC_ERR_INVALID for an answer that is no HTTP; DC_ERR_NO_SPACE for one past cap. */
DcStatus VgorGateway_Exchange(const PlAddress *address, const VgorExchange *exchange, HttpMessageAnswer *answer);

int VgorCheck_Run(int argc, const char *const *argv);
/* One file checked, every fault or problem said: VGOR_EXIT_DONE when it is good. */
int VgorCheck_File(const char *path);
int VgorTransfer_Put(int argc, const char *const *argv);
int VgorTransfer_Get(int argc, const char *const *argv);
/* Why a reader refused the file at path, and where. */
void VgorCheck_SayFault(const char *path, const GrphFaultAt *fault);
int VgorText_Compile(int argc, const char *const *argv);
int VgorText_Decompile(int argc, const char *const *argv);

#endif /* VGOR_INNER_H */
