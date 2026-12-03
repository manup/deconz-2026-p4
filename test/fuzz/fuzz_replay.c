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

#include "pl.h"
#include "u_sstream_ex.h"
#include "fuzz.h"

#define FUZZ_REPLAY_RUNS 20000
#define FUZZ_REPLAY_INPUT_MAX 1024
#define FUZZ_REPLAY_FILE_MAX (1u << 20)

static uint32_t s_state = 0x2026B04Cu;

static uint32_t replayNext(void)
{
    /* xorshift32 */
    s_state ^= s_state << 13;
    s_state ^= s_state >> 17;
    s_state ^= s_state << 5;
    return s_state;
}

static void replayHeld(long count, const char *what)
{
    char text[64];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_long(&ss, count);
    U_sstream_put_str(&ss, what);
    (void)Pl_ConsoleWrite(text, U_sstream_pos(&ss));
}

static int replayFile(const char *path)
{
    static uint8_t data[FUZZ_REPLAY_FILE_MAX];
    char text[PL_PATH_MAX + 32];
    uint32_t size;
    U_SStream ss;

    if (Pl_ReadFile(path, data, sizeof(data), &size) != DC_OK)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_str(&ss, path);
        U_sstream_put_str(&ss, ": cannot be read\n");
        (void)Pl_ConsoleWrite(text, U_sstream_pos(&ss));
        return 0;
    }

    LLVMFuzzerTestOneInput(data, size);
    return 1;
}

int main(int argc, char **argv)
{
    static uint8_t data[FUZZ_REPLAY_INPUT_MAX];
    uint32_t size;
    uint32_t i;
    int run;

    if (argc > 1)
    {
        for (run = 1; run < argc; run++)
        {
            if (!replayFile(argv[run]))
                return 1;
        }

        replayHeld(argc - 1, " corpus inputs held\n");
        return 0;
    }

    for (run = 0; run < FUZZ_REPLAY_RUNS; run++)
    {
        size = replayNext() % (uint32_t)sizeof(data);

        for (i = 0; i < size; i++)
            data[i] = (uint8_t)replayNext();

        LLVMFuzzerTestOneInput(data, size);
    }

    replayHeld(FUZZ_REPLAY_RUNS, " pseudo-random inputs held\n");
    return 0;
}
