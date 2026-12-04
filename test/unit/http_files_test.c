/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The files built into the program (src/http/http_files.h): the lookup, what it
   refuses, and the web app's table as cmake/embed_files.cmake made it: every file's
   tag its SHA-1, its type by its extension, the suites left out. */

#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "dc_digest.h"
#include "webapp_files.h"

static void testLookup(void)
{
    static const uint8_t page[] = "<html>";
    static const HttpFile rows[] = {
        {"/index.html", 11, "text/html; charset=utf-8", page, 6, "\"1\""},
        {"/js/main.js", 11, "text/javascript; charset=utf-8", page, 6, "\"2\""},
    };
    HttpFiles files = {rows, 2};

    CHECK(HttpFiles_Find(&files, DC_STR("/")) == &rows[0], "/ is the index");
    CHECK(HttpFiles_Find(&files, DC_STR("/js/main.js")) == &rows[1], "a file by its path");
    CHECK(HttpFiles_Find(&files, DC_STR("/js/Main.js")) == 0, "paths are case-sensitive");
    CHECK(HttpFiles_Find(&files, DC_STR("/js/../index.html")) == 0, "a path with .. is none");
    CHECK(HttpFiles_Find(&files, DC_STR("/js/%6Dain.js")) == 0 && HttpFiles_Find(&files, DC_STR("\\index.html")) == 0,
          "nor one with % or a backslash");
    CHECK(HttpFiles_Find(&files, DC_STR("")) == 0 && HttpFiles_Find(&files, DC_STR("/stats")) == 0, "nor one not there");
}

static int testEndsWith(const HttpFile *file, const char *suffix)
{
    return DcStr_EndsWith(DcStr_Make(file->path, file->pathLength), DcStr_Make(suffix, (uint32_t)strlen(suffix)));
}

static void testWebappTable(void)
{
    const HttpFiles *files = WebappFiles();
    const HttpFile *file;
    uint8_t digest[DC_SHA1_SIZE];
    char tag[DC_SHA1_SIZE * 2 + 3];
    DcSha1 sha1;
    uint32_t tagged = 0;
    uint32_t typed = 0;
    uint32_t i;
    uint32_t j;

    CHECK(files->count >= 10, "the page's files");
    CHECK(HttpFiles_Find(files, DC_STR("/")) != 0 && HttpFiles_Find(files, DC_STR("/js/main.js")) != 0 &&
              HttpFiles_Find(files, DC_STR("/css/app.css")) != 0,
          "its index, its module and its stylesheet");

    for (i = 0; i < files->count; i++)
    {
        file = &files->files[i];
        DcSha1_Init(&sha1);
        DcSha1_Update(&sha1, file->octets, file->length);
        DcSha1_Final(&sha1, digest);
        tag[0] = '"';

        for (j = 0; j < DC_SHA1_SIZE; j++)
            snprintf(tag + 1 + j * 2, 3, "%02x", digest[j]);

        tag[DC_SHA1_SIZE * 2 + 1] = '"';
        tag[DC_SHA1_SIZE * 2 + 2] = '\0';

        if (strcmp(tag, file->etag) == 0 && file->pathLength == strlen(file->path))
            tagged++;

        if ((testEndsWith(file, ".js") && strcmp(file->type, "text/javascript; charset=utf-8") == 0) ||
            (testEndsWith(file, ".css") && strcmp(file->type, "text/css; charset=utf-8") == 0) ||
            (testEndsWith(file, ".html") && strcmp(file->type, "text/html; charset=utf-8") == 0) ||
            (testEndsWith(file, ".json") && strcmp(file->type, "application/json") == 0))
            typed++;

        CHECK(strncmp(file->path, "/test/", 6) != 0, "the page's suites are not in it");
    }

    CHECK(tagged == files->count, "every file's tag is its SHA-1, its path's length its own");
    CHECK(typed == files->count, "every file's type by its extension");
}

int main(void)
{
    testLookup();
    testWebappTable();
    return Harness_Finish("http_files");
}
