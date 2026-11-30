/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* ddfscan: a DDF directory indexed as deconz indexes it (src/ddf/), after the built-in
   generic items (ddf_items.h), then every DDF of it compiled as a device would ask for it,
   with what was read, the bytes each DDF takes in the arena and, given a manufacturer and
   a model, which DDF they match.

     ddfscan <directory> [<manufacturer> <model> [gold|all]] */

#include <stdio.h>
#include <string.h>
#include "ddf_items.h"
#include "ddf_load.h"
#include "ddf_scan.h"
#include "harness_atoms.h"

#define DDFSCAN_ARENA_BYTES (32u * 1024 * 1024)

static DdfIndex s_index;
static DdfScan s_scan;
static DdfReader s_reader;
static DdfLoad s_load;
static uint32_t s_bytes[DDF_INDEX_MAX];     /* each DDF compiled, in the arena */
static DdfGeneric s_generic;
static Arena s_arena;
ARENA_STORAGE(s_arenaStorage, DDFSCAN_ARENA_BYTES);

/* What a compiled DDF holds, in counts. */
static void ddfscanDevice(const DdfDevice *device)
{
    uint32_t items = 0;
    uint32_t i;

    for (i = 0; i < device->subDeviceCount; i++)
        items += device->subDevices[i].itemCount;

    printf("  compiled: %u sub-devices, %u items, %u bindings\n", (unsigned)device->subDeviceCount,
           (unsigned)items, (unsigned)device->bindingCount);

    for (i = 0; i < device->subDeviceCount; i++)
        printf("    %s on endpoint %u, %u items\n", DcAtoms_Text(Harness_Atoms(), device->subDevices[i].type).text,
               (unsigned)device->subDevices[i].endpoint, (unsigned)device->subDevices[i].itemCount);
}

static const char *ddfscanStatus(uint8_t status)
{
    static const char *const names[] = { "unknown", "Draft", "Bronze", "Silver", "Gold" };

    if (status > DDF_STATUS_GOLD)
        return "?";

    return names[status];
}

static void ddfscanMatch(const char *manufacturer, const char *model, uint32_t mask)
{
    DdfMatch match;
    const char *script;
    uint32_t i;

    DdfIndex_Match(&s_index, manufacturer, model, mask, &match);
    printf("match \"%s\" \"%s\": %u candidates, %u with a matchexpr\n", manufacturer, model, (unsigned)match.count,
           (unsigned)match.withScript);

    for (i = 0; i < match.count; i++)
    {
        script = DdfIndex_MatchExpr(&s_index, match.candidates[i]);
        printf("  %s (%s)", DdfIndex_Path(&s_index, match.candidates[i]),
               ddfscanStatus(s_index.entries[match.candidates[i]].status));

        if (script)
            printf(", matchexpr: %s", script);

        printf("\n");
    }

    if (!match.hasChoice)
        printf("chosen: none\n");
    else if (match.isTentative)
        printf("chosen: %s (tentative)\n", DdfIndex_Path(&s_index, match.chosen));
    else
        printf("chosen: %s\n", DdfIndex_Path(&s_index, match.chosen));

    if (match.hasChoice && DdfLoad_Compiled(&s_load, match.chosen))
        ddfscanDevice(DdfLoad_Compiled(&s_load, match.chosen));
}

/* Every DDF compiled, and what each takes: the median, the 90th percentile, the largest. */
static void ddfscanCompile(void)
{
    const DdfDevice *device;
    const char *refusal;
    uint32_t largest = 0;
    uint32_t count = 0;
    uint32_t total = 0;
    uint32_t before;
    uint32_t bytes;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < s_index.entryCount; i++)
    {
        before = s_arena.used;

        if (DdfLoad_Device(&s_load, i, &device) != DC_OK)
        {
            refusal = DdfLoad_Entry(&s_load, i)->refusal;

            if (!refusal)
                refusal = "unreadable or changed";

            printf("not compiled: %s: %s\n", DdfIndex_Path(&s_index, i), refusal);
            continue;
        }

        bytes = s_arena.used - before;
        total += bytes;

        if (count == 0 || bytes > s_bytes[count - 1])
            largest = i;

        /* insertion into ascending order */
        for (j = count; j > 0 && s_bytes[j - 1] > bytes; j--)
            s_bytes[j] = s_bytes[j - 1];

        s_bytes[j] = bytes;
        count++;
    }

    if (count == 0)
        return;

    printf("DDFs compiled %u, %u bytes; one: median %u, 90th percentile %u, largest %u (%s)\n", (unsigned)count,
           (unsigned)total, (unsigned)s_bytes[count / 2], (unsigned)s_bytes[count * 9 / 10],
           (unsigned)s_bytes[count - 1], DdfIndex_Path(&s_index, largest));
}

int main(int argc, char **argv)
{
    DcAtomStats atoms;
    const char *refusal = 0;
    uint32_t builtIn;
    uint32_t mask = DDF_STATUS_DEFAULT;

    if (argc != 2 && argc != 4 && argc != 5)
    {
        printf("usage: ddfscan <directory> [<manufacturer> <model> [gold|all]]\n");
        return 2;
    }

    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    Arena_Init(&s_arena, s_arenaStorage, DDFSCAN_ARENA_BYTES);
    DdfScan_Init(&s_scan, &s_reader);
    (void)DdfScan_Constants(&s_scan, &s_index, argv[1]);
    builtIn = DdfItems_Load(&s_generic, &s_arena, s_reader.tokens, DDF_TOKEN_MAX, &refusal);

    if (refusal)
        printf("built-in item refused: %s\n", refusal);

    if (DdfScan_Directory(&s_scan, &s_index, argv[1], DDF_LOCATION_SYSTEM) != DC_OK)
    {
        printf("ddfscan: %s is no directory\n", argv[1]);
        return 1;
    }

    printf("directories %u, json files %u, bundles %u, unreadable %u, skipped %u\n",
           (unsigned)s_scan.stats.directories, (unsigned)s_scan.stats.files, (unsigned)s_scan.stats.bundles,
           (unsigned)s_scan.stats.unreadable, (unsigned)s_scan.stats.skipped);
    printf("DDFs %u, pairs %u, constants %u, pool %u of %u bytes; not devices %u, refused %u, full %u\n",
           (unsigned)s_index.entryCount, (unsigned)s_index.pairCount, (unsigned)s_index.constantCount,
           (unsigned)s_index.poolUsed, (unsigned)DDF_POOL_BYTES, (unsigned)s_index.stats.notDevices,
           (unsigned)s_index.stats.refused, (unsigned)s_index.stats.full);
    printf("generic items %u built in, arena %u bytes\n", (unsigned)builtIn, (unsigned)s_arena.used);
    DdfLoad_Init(&s_load, &s_index, &s_generic, &s_arena, &s_reader, argv[1], 0);
    ddfscanCompile();
    printf("refused: %u unreadable, %u changed, %u invalid, %u full; arena %u bytes\n",
           (unsigned)s_load.stats.unreadable, (unsigned)s_load.stats.changed, (unsigned)s_load.stats.invalid,
           (unsigned)s_load.stats.full, (unsigned)s_arena.used);

    DcAtoms_Stats(s_index.atoms, &atoms);
    printf("atoms %u, %u of %u bytes; refused full %u, long %u\n", (unsigned)atoms.count, (unsigned)atoms.poolUsed,
           (unsigned)DC_ATOM_POOL_BYTES, (unsigned)atoms.refusedFull, (unsigned)atoms.refusedLong);
    printf("JavaScript: %u compiled, %u not; functions unknown %u\n", (unsigned)s_load.stats.scripts,
           (unsigned)s_load.stats.scriptsRefused, (unsigned)s_load.stats.functionsUnknown);

    if (argc == 5 && strcmp(argv[4], "all") == 0)
        mask = 0xffffffffu;

    if (argc >= 4)
        ddfscanMatch(argv[2], argv[3], mask);

    return 0;
}
