/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The core's sink: every entry set, so no write meets an empty one. */

#include "harness.h"
#include "dc_mem.h"
#include "core_action.h"

/* every entry of the sink is a function's pointer; each read as one, the sink's new ones among
   them without naming them here */
typedef void (*TestEntry)(void);

static void testEverySet(void)
{
    const RuleActionSink *sink = CoreAction_Sink();
    const char *bytes = (const char *)(const void *)sink;
    TestEntry entry;
    uint32_t empty = 0;
    uint32_t i;

    for (i = 0; i < sizeof(*sink) / sizeof(entry); i++)
    {
        Dc_memcpy(&entry, bytes + i * sizeof(entry), sizeof(entry));

        if (!entry)
            empty++;
    }

    CHECK(sizeof(*sink) % sizeof(entry) == 0 && empty == 0, "every entry of the sink set");
}

int main(void)
{
    testEverySet();
    return Harness_Finish("core_action");
}
