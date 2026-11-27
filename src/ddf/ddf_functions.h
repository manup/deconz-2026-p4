/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_FUNCTIONS_H
#define DDF_FUNCTIONS_H

/* The function files of this tree (devices/generic/functions/,
   docs/internal/ddf-function-scripts.md), each a scripted DDF function and its scripts,
   built into the program by cmake/embed_files.cmake as the generic commands are. */

#include <stdint.h>
#include "arena.h"
#include "ddf_compile.h"
#include "http_files.h"

const HttpFiles *DdfFunctionFiles(void);

/* Every built-in function file into generic, its scripts read beside it, before a user's
   of the same function takes its place (DdfScan_Functions); how many were taken, a
   refusal's reason in *refusal. */
uint32_t DdfFunctions_Load(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                           const char **refusal);

#endif /* DDF_FUNCTIONS_H */
