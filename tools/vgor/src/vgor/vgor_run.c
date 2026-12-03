/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "grph.h"
#include "pl.h"
#include "u_sstream_ex.h"
#include "vgor.h"
#include "vgor_inner.h"

typedef struct VgorCommand
{
    const char *name;
    const char *usage;
    int (*run)(int argc, const char *const *argv);
} VgorCommand;

static const VgorCommand s_commands[] = {
    { "check", "vgor check <file>... [--root <dir>]...", VgorCheck_Run },
    { "compile", "vgor compile <text> <file>", VgorText_Compile },
    { "decompile", "vgor decompile <file> <text>", VgorText_Decompile },
    { "render", "vgor render <file> <picture.png> [--symbol <name>] [--input [<chain>:]<name>=<value>]... "
                "[--time <ms>] [--size <w>x<h>] [--dark] [--root <dir>]...", VgorRender_Run }
};

#define VGOR_COMMAND_COUNT ((uint32_t)(sizeof(s_commands) / sizeof(s_commands[0])))

ARENA_STORAGE(s_arenaStorage, VGOR_ARENA_SIZE);
static uint8_t s_in[GRPH_TEXT_MAX];
static uint8_t s_out[GRPH_TEXT_MAX];
static Arena s_arena;

Arena *VgorRun_Arena(void)
{
    return &s_arena;
}

uint8_t *VgorRun_Out(void)
{
    return s_out;
}

DcStatus VgorFile_Write(const char *path, const uint8_t *data, uint32_t length)
{
    VgorLine line;
    DcStatus status = Pl_WriteFile(path, data, length, 0);

    if (status == DC_OK)
        return DC_OK;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, path);
    U_sstream_put_str(&line.ss, ": cannot be written");
    VgorSay_End(&line);
    return status;
}

static DcStatus vgorRead(const char *path, uint32_t cap, const char *tooLarge, const uint8_t **octets,
                         uint32_t *length)
{
    VgorLine line;
    DcStatus status = Pl_ReadFile(path, s_in, cap, length);

    *octets = s_in;

    if (status == DC_OK)
        return DC_OK;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, path);

    if (status == DC_ERR_NO_SPACE)
        U_sstream_put_str(&line.ss, tooLarge);
    else
        U_sstream_put_str(&line.ss, ": cannot be read");

    VgorSay_End(&line);
    return status;
}

DcStatus VgorFile_Read(const char *path, const uint8_t **octets, uint32_t *length)
{
    return vgorRead(path, GRPH_FILE_MAX, ": larger than 1 MiB, the most a gateway takes", octets, length);
}

DcStatus VgorFile_ReadText(const char *path, const uint8_t **octets, uint32_t *length)
{
    return vgorRead(path, GRPH_TEXT_MAX, ": larger than 2 MiB, the most vgor compiles", octets, length);
}

static void vgorUsage(void)
{
    uint32_t i;

    VgorSay_Text("usage:");

    for (i = 0; i < VGOR_COMMAND_COUNT; i++)
        VgorSay_Text(s_commands[i].usage);
}

int Vgor_Run(int argc, const char *const *argv)
{
    uint32_t i;

    if (Arena_Init(&s_arena, s_arenaStorage, VGOR_ARENA_SIZE) != DC_OK)
        return VGOR_EXIT_WRONG;

    if (argc < 2)
    {
        vgorUsage();
        return VGOR_EXIT_WRONG;
    }

    for (i = 0; i < VGOR_COMMAND_COUNT; i++)
    {
        if (Dc_streq(argv[1], s_commands[i].name))
            return s_commands[i].run(argc - 2, argv + 2);
    }

    vgorUsage();
    return VGOR_EXIT_WRONG;
}
