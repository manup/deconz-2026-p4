/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef FUZZ_H
#define FUZZ_H

/* The fuzz targets' common part (docs/internals/testing.md §4).

   A target is libFuzzer's entry point. Built with DECONZ_FUZZ it links libFuzzer;
   otherwise it links fuzz_replay.c, which feeds it the corpus files it is given and
   a fixed set of pseudo-random inputs, so every target also runs in ctest. */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

/* A broken invariant ends the run, so that libFuzzer keeps the input. */
#define FUZZ_REQUIRE(cond) \
    do \
    { \
        if (!(cond)) \
            abort(); \
    } \
    while (0)

/* Reads input byte by byte; past its end every byte is 0. */
typedef struct FuzzInput
{
    const uint8_t *data;
    size_t size;
    size_t pos;
} FuzzInput;

void Fuzz_Begin(FuzzInput *in, const uint8_t *data, size_t size);
uint8_t Fuzz_Byte(FuzzInput *in);
int Fuzz_AtEnd(const FuzzInput *in);

/* A small atom table, emptied at each call: a target's input starts from none. */
struct DcAtoms *Fuzz_Atoms(void);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

#endif /* FUZZ_H */
