/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A DDF compiled from any text: the input itself, or, for half of the inputs, a DDF
   like the bench plug's damaged at the places and with the octets the input gives.

   Held: a refusal says why and leaves the arena as it was; a device compiled lies in
   the arena, has a sub-device or more, each with a type and items that have names,
   every function's attributes within DDF_AT_MAX, and no report kept outside its
   binding's count. */

#include "dc_mem.h"
#include "fuzz.h"
#include "ddf_compile.h"

#define FUZZ_COMPILE_MAX 2048
#define FUZZ_COMPILE_ARENA (64 * 1024)
#define FUZZ_COMPILE_TOKENS 1024

static const char s_template[] =
    "{\"modelid\": \"PLUG EU EM T\", \"subdevices\": [{\"type\": \"$TYPE_SMART_PLUG\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], \"items\": [{\"name\": \"state/on\", \"refresh.interval\": 360}, "
    "{\"name\": \"state/power\", \"default\": 0, \"parse\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0B04\", "
    "\"at\": [\"0x050B\", \"0x0605\"], \"eval\": \"Item.val = Attr.val\"}}, {\"name\": \"config/x\", \"static\": 3}]}, "
    "{\"type\": \"ZHAPower\", \"restapi\": \"/sensors\", \"uuid\": [\"$address.ext\", \"0x01\", \"0x0b04\"], "
    "\"fingerprint\": {\"profile\": \"0x0104\", \"device\": \"0x010A\", \"endpoint\": \"0x01\", \"in\": [\"0x0B04\"]}, "
    "\"items\": [{\"name\": \"state/current\", \"parse\": {\"fn\": \"numtostr\", \"srcitem\": \"state/x\", \"op\": \"le\", "
    "\"to\": [1, \"a\", 2, \"b\"]}}]}], \"bindings\": [{\"bind\": \"unicast\", \"src.ep\": 1, \"cl\": \"0x0006\", "
    "\"report\": [{\"at\": \"0x0000\", \"dt\": \"0x10\", \"min\": 1, \"max\": 300, \"change\": \"0x01\"}]}]}";

static const char s_generic[] =
    "{\"id\": \"state/on\", \"datatype\": \"Bool\", \"access\": \"RW\", \"public\": true, \"default\": false, "
    "\"parse\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0006\", \"at\": \"0x0000\"}, \"refresh.interval\": 5}";

static DdfIndex s_index;
static DdfGeneric s_genericItems;
static Arena s_arena;
static cj_token s_tokens[FUZZ_COMPILE_TOKENS];
ARENA_STORAGE(s_storage, FUZZ_COMPILE_ARENA);

static uint32_t fuzzText(const uint8_t *data, size_t size, char *text)
{
    FuzzInput in;
    uint32_t length;
    uint32_t edits;
    uint32_t i;

    Fuzz_Begin(&in, data, size);

    if ((Fuzz_Byte(&in) & 1) == 0)
    {
        length = (uint32_t)size;

        if (length > FUZZ_COMPILE_MAX)
            length = FUZZ_COMPILE_MAX;

        Dc_memcpy(text, data, length);
        return length;
    }

    length = (uint32_t)(sizeof(s_template) - 1);
    Dc_memcpy(text, s_template, length);
    edits = 1 + Fuzz_Byte(&in) % 4;

    for (i = 0; i < edits; i++)
        text[(Fuzz_Byte(&in) | (Fuzz_Byte(&in) << 8)) % length] = (char)Fuzz_Byte(&in);

    return length;
}

static int fuzzInArena(const void *p)
{
    const uint8_t *at = (const uint8_t *)p;

    return at >= s_arena.base && at < s_arena.base + s_arena.used;
}

static void fuzzCheckFunction(const DdfFunction *f)
{
    FUZZ_REQUIRE(f->fn <= DDF_FN_SCRIPTED && f->atCount <= DDF_AT_MAX && f->toCount <= DDF_NUMTOSTR_MAX);
    FUZZ_REQUIRE(f->fieldCount <= DDF_FIELD_MAX && (f->fieldCount == 0 || fuzzInArena(f->fields)));
    FUZZ_REQUIRE((f->fn == DDF_FN_SCRIPTED) == (f->name != 0));
    FUZZ_REQUIRE(!f->eval || fuzzInArena(f->eval));
    FUZZ_REQUIRE(f->toCount == 0 || fuzzInArena(f->to));
}

static void fuzzCheck(const DdfDevice *device)
{
    const DdfSubDevice *sub;
    uint32_t i;
    uint32_t j;

    FUZZ_REQUIRE(fuzzInArena(device) && device->subDeviceCount >= 1 && fuzzInArena(device->subDevices));

    for (i = 0; i < device->subDeviceCount; i++)
    {
        sub = &device->subDevices[i];
        FUZZ_REQUIRE(sub->type != 0 && sub->itemCount >= 1 && fuzzInArena(sub->items));

        for (j = 0; j < sub->itemCount; j++)
        {
            FUZZ_REQUIRE(sub->items[j].name != 0);
            fuzzCheckFunction(&sub->items[j].parse);
            fuzzCheckFunction(&sub->items[j].read);
            fuzzCheckFunction(&sub->items[j].write);
        }
    }

    for (i = 0; i < device->bindingCount; i++)
        FUZZ_REQUIRE(device->bindings[i].reportCount == 0 || fuzzInArena(device->bindings[i].reports));
}

static struct DcAtoms *s_atoms;

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char text[FUZZ_COMPILE_MAX];
    const DdfDevice *device = 0;
    DdfCompileReport report;
    uint32_t length = fuzzText(data, size, text);
    uint32_t used;
    DcStatus status;

    s_atoms = Fuzz_Atoms();
    DdfIndex_Init(&s_index, s_atoms);
    Arena_Init(&s_arena, s_storage, FUZZ_COMPILE_ARENA);
    DdfGeneric_Init(&s_genericItems, s_atoms);
    DdfGeneric_AddFile(&s_genericItems, s_generic, sizeof(s_generic) - 1, "generic/items/x.json", 0, &s_arena,
                       s_tokens, FUZZ_COMPILE_TOKENS,
                       &report);
    used = s_arena.used;
    status = Ddf_Compile(text, length, "fuzz.json", &s_index, &s_genericItems, 0, &s_arena, s_tokens,
                         FUZZ_COMPILE_TOKENS, &device, &report);

    if (status != DC_OK)
    {
        FUZZ_REQUIRE(status == DC_ERR_INVALID || status == DC_ERR_NO_SPACE);
        FUZZ_REQUIRE(report.refusal != 0 && s_arena.used == used && device == 0);
        return 0;
    }

    fuzzCheck(device);
    return 0;
}
