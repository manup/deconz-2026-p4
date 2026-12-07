/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The option parser over any argument list: the input split at its zero octets into
   up to FUZZ_ARGS_MAX arguments, each prefixed at times with a known option so the
   values are reached.

   Held: a refusal names an argument there is; an acceptance has every value inside
   argv and non-empty, a channel of 0 or 11 to 26, and a permit of at most 254 s. */

#include <string.h>
#include "fuzz.h"
#include "args.h"

#define FUZZ_ARGS_MAX 16
#define FUZZ_ARG_TEXT_MAX 64

static char s_text[FUZZ_ARGS_MAX][FUZZ_ARG_TEXT_MAX];
static char *s_argv[FUZZ_ARGS_MAX + 1];

static const char *const s_prefixes[] = {
    "", "--appdata=", "--dev=", "--channel=", "--permit-join=", "--ddf-root=", "--dbg-", "--http-port=", "-platform", "--help", "--dev=none",
    "--http-listen=", "--baudrate=", "--pan=0x", "--http-root=", "--graphics-root="
};

/* 1 when value lies within one of the arguments */
static int fuzzInArgv(const char *value, int argc)
{
    int i;

    for (i = 0; i < argc; i++)
    {
        if (value >= s_argv[i] && value < s_argv[i] + FUZZ_ARG_TEXT_MAX)
            return 1;
    }

    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    AppArgs args;
    size_t pos = 0;
    size_t len;
    int argc = 1;
    int bad;
    const char *prefix;

    strcpy(s_text[0], "deconz");
    s_argv[0] = s_text[0];

    while (pos < size && argc < FUZZ_ARGS_MAX)
    {
        prefix = s_prefixes[data[pos] % (sizeof(s_prefixes) / sizeof(s_prefixes[0]))];
        pos++;
        len = strlen(prefix);
        memcpy(s_text[argc], prefix, len);

        while (pos < size && data[pos] != 0 && len < FUZZ_ARG_TEXT_MAX - 1)
        {
            s_text[argc][len] = (char)data[pos];
            len++;
            pos++;
        }

        s_text[argc][len] = '\0';
        s_argv[argc] = s_text[argc];
        argc++;
        pos++;
    }

    s_argv[argc] = 0;

    if (Args_Parse(argc, s_argv, &args, &bad) != DC_OK)
    {
        FUZZ_REQUIRE(bad >= 1 && bad < argc);
        return 0;
    }

    FUZZ_REQUIRE(args.channel == 0 || (args.channel >= ARGS_CHANNEL_MIN && args.channel <= ARGS_CHANNEL_MAX));
    FUZZ_REQUIRE(args.permitSeconds <= ARGS_PERMIT_MAX);
    FUZZ_REQUIRE(!args.appdata || (fuzzInArgv(args.appdata, argc) && args.appdata[0] != '\0'));
    FUZZ_REQUIRE(!args.dev || (fuzzInArgv(args.dev, argc) && args.dev[0] != '\0'));
    FUZZ_REQUIRE(!args.ddfRoot || (fuzzInArgv(args.ddfRoot, argc) && args.ddfRoot[0] != '\0'));
    FUZZ_REQUIRE(!args.httpRoot || (fuzzInArgv(args.httpRoot, argc) && args.httpRoot[0] != '\0'));
    FUZZ_REQUIRE(!args.graphicsRoot || (fuzzInArgv(args.graphicsRoot, argc) && args.graphicsRoot[0] != '\0'));
    FUZZ_REQUIRE(args.panId != 0xffff);
    FUZZ_REQUIRE(args.baud == 0 || args.baud == 9600 || args.baud == 19200 || args.baud == 38400 ||
                 args.baud == 57600 || args.baud == 115200 || args.baud == 230400 || args.baud == 460800 ||
                 args.baud == 921600);
    FUZZ_REQUIRE(!args.httpListen || (fuzzInArgv(args.httpListen, argc) && args.httpListen[0] != '\0'));
    FUZZ_REQUIRE(!args.hasNoNetwork || strcmp(args.dev, "none") == 0);
    return 0;
}
