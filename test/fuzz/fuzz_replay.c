/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The driver for a fuzz target without libFuzzer: each argument is a corpus file
   to run; without arguments it runs FUZZ_REPLAY_RUNS pseudo-random inputs from a
   fixed seed, the same on every run. */

#include <stdio.h>
#include "fuzz.h"

#define FUZZ_REPLAY_RUNS 20000
#define FUZZ_REPLAY_INPUT_MAX 1024

static uint32_t s_state = 0x2026B04Cu;

static uint32_t replayNext(void)
{
    /* xorshift32 */
    s_state ^= s_state << 13;
    s_state ^= s_state >> 17;
    s_state ^= s_state << 5;
    return s_state;
}

static int replayFile(const char *path)
{
    static uint8_t data[1 << 20];
    FILE *f;
    size_t size;

    f = fopen(path, "rb");

    if (!f)
    {
        fprintf(stderr, "%s: cannot open\n", path);
        return 0;
    }

    size = fread(data, 1, sizeof(data), f);
    fclose(f);
    LLVMFuzzerTestOneInput(data, size);
    return 1;
}

int main(int argc, char **argv)
{
    static uint8_t data[FUZZ_REPLAY_INPUT_MAX];
    size_t size;
    size_t i;
    int run;

    if (argc > 1)
    {
        for (run = 1; run < argc; run++)
        {
            if (!replayFile(argv[run]))
                return 1;
        }

        fprintf(stderr, "%d corpus inputs held\n", argc - 1);
        return 0;
    }

    for (run = 0; run < FUZZ_REPLAY_RUNS; run++)
    {
        size = replayNext() % sizeof(data);

        for (i = 0; i < size; i++)
            data[i] = (uint8_t)replayNext();

        LLVMFuzzerTestOneInput(data, size);
    }

    fprintf(stderr, "%d pseudo-random inputs held\n", FUZZ_REPLAY_RUNS);
    return 0;
}
