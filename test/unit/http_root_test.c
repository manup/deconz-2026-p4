/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A web root (src/http/http_root.h): a request's path decoded once into the path under
   the root it names, "/" and a last "/" the index; refused for "..", ".", a hidden
   segment, an empty one, a backslash, a colon, a control octet, NUL, a bad escape, or a
   path not starting with "/", escaped or not; too long for its room. Types by extension,
   of any case, and octet-stream for the rest. On a root the suite writes: a file opened
   with its type, size and tag, the tag new once the file is written again; a directory
   its index, one without an index nothing, never a listing; a hidden file, one not there,
   a path out of the root and a root not there nothing. */

#include <string.h>
#include "harness.h"
#include "pl.h"
#include "http_root.h"

static int testPath(const char *path, const char *expected)
{
    char out[PL_PATH_MAX];
    uint32_t length = 7;

    if (HttpRoot_Path(DcStr_Bounded(path, 256), out, sizeof(out), &length) != DC_OK)
        return 0;

    return length == strlen(expected) && strcmp(out, expected) == 0;
}

static int testRefused(const char *path)
{
    char out[PL_PATH_MAX];
    uint32_t length = 7;

    return HttpRoot_Path(DcStr_Bounded(path, 256), out, sizeof(out), &length) == DC_ERR_INVALID && out[0] == '\0' &&
           length == 0;
}

static void testPaths(void)
{
    char small[12];
    uint32_t length;

    CHECK(testPath("/", "index.html") && testPath("/js/", "js/index.html"), "/ and a last / name the index");
    CHECK(testPath("/js/main.js", "js/main.js") && testPath("/a/b/c.txt", "a/b/c.txt"), "a file by its path");
    CHECK(testPath("/a%20b.html", "a b.html") && testPath("/%6Ds/main.js", "ms/main.js") &&
              testPath("/caf%C3%A9.svg", "caf\xc3\xa9.svg"),
          "escapes decoded, of either case");
    CHECK(testPath("/a%252e.js", "a%2e.js"), "decoded once: an escaped % stays a %");
    CHECK(testPath("/a%2Fb.js", "a/b.js"), "an escaped / separates as a / does");
    CHECK(testPath("/x.y/z.", "x.y/z.") && testPath("/~me", "~me"), "a dot past a segment's start is a name's");

    CHECK(testRefused("/..") && testRefused("/js/../index.html") && testRefused("/%2e%2e/x") &&
              testRefused("/%2E%2e%2Fx") && testRefused("/a/%2e%2e"),
          ".. refused, escaped or not");
    CHECK(testRefused("/.") && testRefused("/./index.html") && testRefused("/a/%2e/b"), ". refused");
    CHECK(testRefused("/.git/config") && testRefused("/.env") && testRefused("/a/.hidden.js") &&
              testRefused("/%2egit/config"),
          "a hidden segment refused");
    CHECK(testRefused("//etc/passwd") && testRefused("/a//b") && testRefused("/a%2F%2Fb") && testRefused("/a/%2F"),
          "an empty segment refused but a last one");
    CHECK(testRefused("/a\\b") && testRefused("/a%5cb") && testRefused("/..%5c..%5cx"), "a backslash refused");
    CHECK(testRefused("/a%00.js") && testRefused("/a%0a") && testRefused("/a%7f") && testRefused("/a\x01"),
          "NUL and every control octet refused");
    CHECK(testRefused("/c:/x") && testRefused("/a%3ab") && testRefused("/index.html::$DATA"), "a colon refused");
    CHECK(testRefused("/a%") && testRefused("/a%4") && testRefused("/a%g1") && testRefused("/a%%41"),
          "an escape not of two hex digits refused");
    CHECK(testRefused("") && testRefused("*") && testRefused("js/main.js") && testRefused("http://h/x"),
          "a path not starting with / refused");

    CHECK(HttpRoot_Path(DC_STR("/0123456789ab"), small, sizeof(small), &length) == DC_ERR_NO_SPACE && small[0] == '\0',
          "one longer than its room refused, the room left empty");
    CHECK(HttpRoot_Path(DC_STR("/0123456789a"), small, sizeof(small), &length) == DC_OK && length == 11,
          "one that fits its room with its terminator taken");
    CHECK(HttpRoot_Path(DC_STR("/a/"), small, sizeof(small), &length) == DC_ERR_NO_SPACE,
          "the index's name counts too");
}

static int testType(const char *name, const char *type)
{
    return DcStr_EqualText(HttpRoot_Type(DcStr_Bounded(name, 64)), type);
}

static void testTypes(void)
{
    CHECK(testType("index.html", "text/html; charset=utf-8") && testType("css/app.css", "text/css; charset=utf-8") &&
              testType("js/main.js", "text/javascript; charset=utf-8") && testType("a.json", "application/json") &&
              testType("a.svg", "image/svg+xml"),
          "the page's own five");
    CHECK(testType("a.png", "image/png") && testType("a.jpg", "image/jpeg") && testType("a.jpeg", "image/jpeg") &&
              testType("a.gif", "image/gif") && testType("a.webp", "image/webp") && testType("a.ico", "image/x-icon"),
          "images");
    CHECK(testType("a.woff", "font/woff") && testType("a.woff2", "font/woff2"), "fonts");
    CHECK(testType("a.js.map", "application/json") && testType("a.txt", "text/plain; charset=utf-8") &&
              testType("a.wasm", "application/wasm") && testType("app.webmanifest", "application/manifest+json") &&
              testType("a.mjs", "text/javascript; charset=utf-8"),
          "maps, text, WebAssembly, a manifest and modules");
    CHECK(testType("INDEX.HTML", "text/html; charset=utf-8") && testType("a.Png", "image/png"), "of any case");
    CHECK(testType("a.exe", "application/octet-stream") && testType("Makefile", "application/octet-stream") &&
              testType("a.d/b", "application/octet-stream") && testType("a.", "application/octet-stream"),
          "anything else octets");
}

static char s_root[PL_PATH_MAX];

static int testWrite(const char *name, const char *text)
{
    char path[PL_PATH_MAX];

    return Pl_PathJoin(path, sizeof(path), s_root, name) == DC_OK &&
           Pl_WriteFile(path, (const uint8_t *)text, (uint32_t)strlen(text), 0) == DC_OK;
}

static int testDir(const char *name)
{
    char path[PL_PATH_MAX];

    return Pl_PathJoin(path, sizeof(path), s_root, name) == DC_OK && Pl_MakeDirs(path) == DC_OK;
}

/* the octets of the file path names under the root, its type and tag; 0 for none */
static int testServe(const char *path, char *out, uint32_t cap, HttpRootFile *file)
{
    uint32_t count = 0;

    if (HttpRoot_Open(s_root, DcStr_Bounded(path, 256), file) != DC_OK)
        return 0;

    if (Pl_FileRead(&file->file, (uint8_t *)out, cap - 1, &count) != DC_OK)
        count = 0;

    out[count] = '\0';
    Pl_FileClose(&file->file);
    return count == file->size;
}

static void testOpen(void)
{
    char tag[HTTP_ROOT_ETAG_MAX];
    char out[64];
    HttpRootFile file;

    CHECK(testDir("js") && testDir("empty") && testDir("docs") && testWrite("index.html", "<!doctype html>") &&
              testWrite("js/main.js", "export {};") && testWrite(".env", "secret") && testWrite("js/.map", "x") &&
              testWrite("docs/index.html", "docs"),
          "a root of the suite's own");

    CHECK(testServe("/js/main.js", out, sizeof(out), &file) && strcmp(out, "export {};") == 0 &&
              DcStr_EqualText(file.type, "text/javascript; charset=utf-8") && file.size == 10,
          "a file opened, its type and size");
    CHECK(file.etagLength > 2 && file.etagLength < HTTP_ROOT_ETAG_MAX && file.etag[0] == '"' &&
              file.etag[file.etagLength - 1] == '"' && strlen(file.etag) == file.etagLength,
          "its tag quoted");
    memcpy(tag, file.etag, sizeof(tag));
    CHECK(testServe("/js/main.js", out, sizeof(out), &file) && strcmp(file.etag, tag) == 0,
          "the same tag while it is the same file");
    CHECK(testWrite("js/main.js", "export {a};") && testServe("/js/main.js", out, sizeof(out), &file) &&
              strcmp(out, "export {a};") == 0 && strcmp(file.etag, tag) != 0,
          "written again: its new octets, a new tag");

    CHECK(testServe("/", out, sizeof(out), &file) && strcmp(out, "<!doctype html>") == 0 &&
              DcStr_EqualText(file.type, "text/html; charset=utf-8"),
          "/ is the index");
    CHECK(testServe("/docs/", out, sizeof(out), &file) && strcmp(out, "docs") == 0 &&
              testServe("/docs", out, sizeof(out), &file) && strcmp(out, "docs") == 0 &&
              DcStr_EqualText(file.type, "text/html; charset=utf-8"),
          "a directory its index, with or without its last /");
    CHECK(HttpRoot_Open(s_root, DC_STR("/empty/"), &file) == DC_ERR_NOT_FOUND &&
              HttpRoot_Open(s_root, DC_STR("/empty"), &file) == DC_ERR_NOT_FOUND && file.file.handle == -1,
          "one without an index nothing: no listing");
    CHECK(HttpRoot_Open(s_root, DC_STR("/.env"), &file) == DC_ERR_NOT_FOUND &&
              HttpRoot_Open(s_root, DC_STR("/js/.map"), &file) == DC_ERR_NOT_FOUND,
          "a hidden file nothing");
    CHECK(HttpRoot_Open(s_root, DC_STR("/nothing.js"), &file) == DC_ERR_NOT_FOUND &&
              HttpRoot_Open(s_root, DC_STR("/js/main.js/x"), &file) == DC_ERR_NOT_FOUND,
          "a file not there nothing");
    CHECK(HttpRoot_Open(s_root, DC_STR("/../http_root/index.html"), &file) == DC_ERR_NOT_FOUND &&
              HttpRoot_Open(s_root, DC_STR("/%2e%2e/http_root/index.html"), &file) == DC_ERR_NOT_FOUND,
          "a path out of the root nothing, though it leads back in");
    CHECK(HttpRoot_Open("/nowhere/of/this/suite", DC_STR("/"), &file) == DC_ERR_NOT_FOUND, "a root not there nothing");
}

int main(int argc, char **argv)
{
    testPaths();
    testTypes();
    CHECK(argc == 2 && Pl_PathJoin(s_root, sizeof(s_root), argv[1], "") == DC_OK && Pl_MakeDirs(s_root) == DC_OK,
          "a directory of its own");

    if (argc == 2)
        testOpen();

    return Harness_Finish("http_root");
}
