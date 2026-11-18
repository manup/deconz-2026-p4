/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The process's resident memory as the system counts it (Pl_ProcessMemory): some is
   counted, the peak is never below what is resident now, and static storage the process
   touches is counted as it is touched. */

#include <string.h>
#include "harness.h"
#include "pl.h"

#define TEST_TOUCHED (8u * 1024 * 1024)

static uint8_t s_storage[TEST_TOUCHED];

int main(void)
{
    uint64_t before;
    uint64_t after;
    uint64_t peak;

    CHECK(Pl_ProcessMemory(&before, &peak) == DC_OK, "the system counts it");
    CHECK(before > 0 && peak >= before, "some is resident, the peak not below it");

    memset(s_storage, 0x5a, sizeof(s_storage));
    CHECK(Pl_ProcessMemory(&after, &peak) == DC_OK, "again");
    CHECK(after >= before + TEST_TOUCHED / 2 && peak >= after, "8 MiB touched are counted");
    CHECK(s_storage[TEST_TOUCHED - 1] == 0x5a, "the storage is the process's");
    return Harness_Finish("pl_process");
}
