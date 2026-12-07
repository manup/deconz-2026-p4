/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GRAPHICS_FILES_H
#define GRAPHICS_FILES_H

/* The graphic files' library: those that come with the program under its shipped root,
   and those uploaded, in uploads/<kind>/<name>.grph, an upload before a shipped file of
   its name. A drawing style's files lie in styles/<style>/<kind>/<name>.grph under either
   root; a name asked in a style is served from the style's file, uploaded before shipped,
   else from the library's. An index of them in the caller's struct, each file's size and
   SHA-1, made by a scan at the start, each file checked as GraphicsCheck checks one and a
   bad one left out; then kept by the calls that put and remove an upload. Not an actor:
   its owner calls it on its own thread.

   An upload comes as a part file, written by whoever took its body to
   uploads/.part/in-<tag>.part: GraphicsFiles_Take says first whether it may come, by its
   style, its name, its length and the uploads' total; GraphicsFiles_Put checks it, read
   back in pieces, and moves it into place or removes it. The scan removes the part files
   a run left behind. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "dc_digest.h"
#include "pl.h"
#include "graphics_check.h"

#define GRAPHICS_FILES_MAX 1024                         /* the library's and the styles' files, shipped and uploaded */
#define GRAPHICS_NAME_MAX 64                            /* "<kind>/<name>" */
#define GRAPHICS_STYLE_MAX 32
#define GRAPHICS_STYLES "styles"                        /* the styles' folder under a root, never a kind */
#define GRAPHICS_FILE_BYTES_MAX (1024u * 1024u)         /* a file */
#define GRAPHICS_UPLOADS_BYTES_MAX (32u * 1024u * 1024u) /* the uploads together */
#define GRAPHICS_HASH_TEXT 40                           /* a SHA-1 in hex digits */
#define GRAPHICS_PIECE 4096u                            /* read at a time */

typedef enum GraphicsFilesVerdict
{
    GRAPHICS_FILES_OK = 0,
    GRAPHICS_FILES_NAME = 1,        /* not a name of <kind>/<name> */
    GRAPHICS_FILES_TOO_LARGE = 2,   /* past GRAPHICS_FILE_BYTES_MAX, or none */
    GRAPHICS_FILES_FULL = 3,        /* the uploads past GRAPHICS_UPLOADS_BYTES_MAX with it, or the index full */
    GRAPHICS_FILES_BAD = 4,         /* its check refused it, or its length was not the one taken */
    GRAPHICS_FILES_IO = 5,          /* the file system refused */
    GRAPHICS_FILES_SHIPPED = 6,     /* only shipped: nothing to remove */
    GRAPHICS_FILES_NOT_FOUND = 7,
    GRAPHICS_FILES_STYLE = 8        /* not a style's name */
} GraphicsFilesVerdict;

typedef struct GraphicsFile
{
    char name[GRAPHICS_NAME_MAX + 1];
    char style[GRAPHICS_STYLE_MAX + 1];     /* empty: the library's */
    uint8_t isShipped;
    uint8_t isUploaded;
    uint32_t shippedSize;
    uint32_t uploadSize;
    uint8_t shippedHash[DC_SHA1_SIZE];
    uint8_t uploadHash[DC_SHA1_SIZE];
} GraphicsFile;

typedef struct GraphicsFilesStats
{
    uint32_t scanned;
    uint32_t refused;               /* files the scan found bad, or past the index */
    uint32_t parts;                 /* part files a run left, removed */
    uint32_t put;
    uint32_t badPuts;
    uint32_t removed;
} GraphicsFilesStats;

typedef struct GraphicsFiles
{
    char shipped[PL_PATH_MAX];      /* empty: none */
    char uploads[PL_PATH_MAX];      /* empty: none taken */
    uint32_t count;
    uint64_t uploadBytes;
    GraphicsFile files[GRAPHICS_FILES_MAX];   /* by style, the library first, then by name */
    GraphicsFilesStats stats;
} GraphicsFiles;

/* 1 for a name of the library's form: two parts of a-z, 0-9 and '-', neither empty,
   joined by one '/', GRAPHICS_NAME_MAX octets at most, its kind not GRAPHICS_STYLES. With
   no '.' nor another '/', a name never leaves its directory. */
int GraphicsFiles_IsName(DcStr name);

/* 1 for a style's name: one part of a name, GRAPHICS_STYLE_MAX octets at most. */
int GraphicsFiles_IsStyle(DcStr style);

/* An empty index of the roots named, either 0 or empty for none. */
void GraphicsFiles_Init(GraphicsFiles *files, const char *shipped, const char *uploads);

/* The index made anew of what the roots hold; the part files left removed. */
void GraphicsFiles_Scan(GraphicsFiles *files);

/* The file of a style, empty for the library's, and a name; 0 for none. */
const GraphicsFile *GraphicsFiles_Find(const GraphicsFiles *files, DcStr style, DcStr name);

/* The file a name asked in a style is served from: the style's, else the library's; the
   library's for a style not known or not a style's name, or empty; 0 for none. */
const GraphicsFile *GraphicsFiles_Serve(const GraphicsFiles *files, DcStr style, DcStr name);

/* Where a file is read from, its upload before its shipped file, its size and SHA-1. */
DcStatus GraphicsFiles_Where(const GraphicsFiles *files, const GraphicsFile *file, char *path, uint32_t cap,
                             uint32_t *size, const uint8_t **hash);

/* Whether an upload of name in style, empty for the library, length octets, may come:
   OK, NAME, STYLE, TOO_LARGE or FULL. */
GraphicsFilesVerdict GraphicsFiles_Take(const GraphicsFiles *files, DcStr style, DcStr name, uint64_t length);

/* The part file of a connection's tag, its directory made: DC_ERR_IO when it cannot be,
   DC_ERR_STATE without an uploads root. */
DcStatus GraphicsFiles_PartPath(const GraphicsFiles *files, uint32_t tag, char *out, uint32_t cap);

/* The part file at part, length octets taken, checked and moved to the place of name in
   style, or removed: OK, and isNew when no file of the style and name, shipped or
   uploaded, was there; BAD with the check's verdict; FULL, NAME, STYLE, TOO_LARGE as Take
   says; IO. */
GraphicsFilesVerdict GraphicsFiles_Put(GraphicsFiles *files, DcStr style, DcStr name, const char *part, uint64_t length,
                                       int *isNew, GraphicsCheckVerdict *check);

/* The upload of name in style removed, a shipped file of the style and name shown again:
   OK; SHIPPED for one only shipped; NOT_FOUND; IO. */
GraphicsFilesVerdict GraphicsFiles_Remove(GraphicsFiles *files, DcStr style, DcStr name);

/* A SHA-1 as GRAPHICS_HASH_TEXT lower-case hex digits and a terminator. */
void GraphicsFiles_HashText(const uint8_t hash[DC_SHA1_SIZE], char out[GRAPHICS_HASH_TEXT + 1]);

#endif /* GRAPHICS_FILES_H */
