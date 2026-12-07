/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The files built into the program (src/http/http_files.h): the lookup and what it
   refuses. */

#include "harness.h"
#include "http_files.h"

static void testLookup(void)
{
    static const uint8_t page[] = "<html>";
    static const HttpFile rows[] = {
        {"/device.json", 12, "application/json", page, 6, "\"1\""},
        {"/js/main.js", 11, "text/javascript; charset=utf-8", page, 6, "\"2\""},
    };
    HttpFiles files = {rows, 2};

    CHECK(HttpFiles_Find(&files, DC_STR("/device.json")) == &rows[0] && HttpFiles_Find(&files, DC_STR("/js/main.js")) == &rows[1],
          "a file by its path");
    CHECK(HttpFiles_Find(&files, DC_STR("/")) == 0, "/ names none");
    CHECK(HttpFiles_Find(&files, DC_STR("/js/Main.js")) == 0, "paths are case-sensitive");
    CHECK(HttpFiles_Find(&files, DC_STR("/js/../device.json")) == 0, "a path with .. is none");
    CHECK(HttpFiles_Find(&files, DC_STR("/js/%6Dain.js")) == 0 && HttpFiles_Find(&files, DC_STR("\\device.json")) == 0,
          "nor one with % or a backslash");
    CHECK(HttpFiles_Find(&files, DC_STR("")) == 0 && HttpFiles_Find(&files, DC_STR("/stats")) == 0, "nor one not there");
}

int main(void)
{
    testLookup();
    return Harness_Finish("http_files");
}
