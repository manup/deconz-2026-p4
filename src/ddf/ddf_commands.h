/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_COMMANDS_H
#define DDF_COMMANDS_H

/* The generic commands built into the program, loaded ahead of a user's. */

#include <stdint.h>
#include "arena.h"
#include "ddf_compile.h"
#include "http_files.h"

const HttpFiles *DdfCommandFiles(void);

/* Every built-in command into generic, before a user's of the same id takes its place
   (DdfScan_Commands); how many were taken, the first refusal's reason in *refusal. */
uint32_t DdfCommands_Load(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                          const char **refusal);

#endif /* DDF_COMMANDS_H */
