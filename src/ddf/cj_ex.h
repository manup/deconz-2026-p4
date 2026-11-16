/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CJ_EX_H
#define CJ_EX_H

/* CJ's extra utilities (vendor/cj/extra/), which cj.h does not declare: this tree's
   _ex module of the library (docs/plan.md D18, D19). cj_ex.c compiles them into the
   cj library, under its own warnings, as vendored code. */

#include "cj.h"

/* The string at ref, unescaped, into buf as UTF-8 and terminated; 1 on success. */
int cj_copy_ref_utf8(cj_ctx *ctx, char *buf, cj_size size, cj_token_ref ref);
/* The number at ref as a long; 1 on success. */
int cj_ref_to_long(cj_ctx *ctx, long *result, cj_token_ref ref);

#endif /* CJ_EX_H */
