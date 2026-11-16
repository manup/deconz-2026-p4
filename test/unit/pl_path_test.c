/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/platform/pl_path: a directory and a name joined, either empty, and a path that
   does not fit refused whole. */

#include <string.h>
#include "harness.h"
#include "pl.h"

static void testJoin(void)
{
    char out[16];

    CHECK(Pl_PathJoin(out, sizeof(out), "/tmp/p4", "zll.db") == DC_OK && strcmp(out, "/tmp/p4/zll.db") == 0,
          "a directory and a name, a separator between");
    CHECK(Pl_PathJoin(out, sizeof(out), "", "ikea/a.json") == DC_OK && strcmp(out, "ikea/a.json") == 0,
          "no directory: the name alone");
    CHECK(Pl_PathJoin(out, sizeof(out), "/tmp/p4", "") == DC_OK && strcmp(out, "/tmp/p4") == 0,
          "no name: the directory alone");
    CHECK(Pl_PathJoin(out, sizeof(out), "/tmp/p4", "devices") == DC_OK && strlen(out) == 15,
          "fifteen octets and the terminator fit sixteen");
    CHECK(Pl_PathJoin(out, sizeof(out), "/tmp/p4", "devices2") == DC_ERR_NO_SPACE && out[0] == '\0',
          "one more is refused, nothing left of it");
}

int main(void)
{
    testJoin();
    return Harness_Finish("pl_path");
}
