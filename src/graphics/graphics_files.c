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
#include "u_sstream_ex.h"
#include "graphics_files.h"

#define GRAPHICS_PART_DIR ".part"
#define GRAPHICS_SUFFIX ".grph"
#define GRAPHICS_SUFFIX_LENGTH 5

static int graphicsIsNameOctet(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

int GraphicsFiles_IsName(DcStr name)
{
    uint32_t slash = 0;
    uint32_t slashes = 0;
    uint32_t i;

    if (name.length == 0 || name.length > GRAPHICS_NAME_MAX)
        return 0;

    for (i = 0; i < name.length; i++)
    {
        if (name.text[i] == '/')
        {
            slash = i;
            slashes += 1;
        }
        else if (!graphicsIsNameOctet(name.text[i]))
        {
            return 0;
        }
    }

    return slashes == 1 && slash > 0 && slash + 1 < name.length &&
           !DcStr_Equal(DcStr_Make(name.text, slash), DC_STR(GRAPHICS_STYLES));
}

int GraphicsFiles_IsStyle(DcStr style)
{
    uint32_t i;

    if (style.length == 0 || style.length > GRAPHICS_STYLE_MAX)
        return 0;

    for (i = 0; i < style.length; i++)
    {
        if (!graphicsIsNameOctet(style.text[i]))
            return 0;
    }

    return 1;
}

void GraphicsFiles_Init(GraphicsFiles *files, const char *shipped, const char *uploads)
{
    Dc_memset(files, 0, sizeof(*files));

    if (shipped && Dc_strnlen(shipped, PL_PATH_MAX) < PL_PATH_MAX)
        Dc_memcpy(files->shipped, shipped, Dc_strnlen(shipped, PL_PATH_MAX));

    if (uploads && Dc_strnlen(uploads, PL_PATH_MAX) < PL_PATH_MAX)
        Dc_memcpy(files->uploads, uploads, Dc_strnlen(uploads, PL_PATH_MAX));
}

/* The order of a style and name against an entry's: by style, the library's first, then
   by name. */
static int graphicsCompare(DcStr style, DcStr name, const GraphicsFile *file)
{
    int c = DcStr_Compare(style, DcStr_Bounded(file->style, sizeof(file->style)));

    if (c != 0)
        return c;

    return DcStr_Compare(name, DcStr_Bounded(file->name, sizeof(file->name)));
}

/* The index of a style and name, or where it would go, by its order; *found whether it is there. */
static uint32_t graphicsPlace(const GraphicsFiles *files, DcStr style, DcStr name, int *found)
{
    uint32_t lo = 0;
    uint32_t hi = files->count;
    uint32_t mid;
    int c;

    *found = 0;

    while (lo < hi)
    {
        mid = (lo + hi) / 2;
        c = graphicsCompare(style, name, &files->files[mid]);

        if (c == 0)
        {
            *found = 1;
            return mid;
        }

        if (c < 0)
            hi = mid;
        else
            lo = mid + 1;
    }

    return lo;
}

/* The entry of a style and name, made in its order when it is not there; 0 when the index
   is full. */
static GraphicsFile *graphicsEntry(GraphicsFiles *files, DcStr style, DcStr name)
{
    int found = 0;
    uint32_t at = graphicsPlace(files, style, name, &found);
    GraphicsFile *file;

    if (found)
        return &files->files[at];

    if (files->count == GRAPHICS_FILES_MAX)
        return 0;

    Dc_memmove(&files->files[at + 1], &files->files[at], (files->count - at) * (uint32_t)sizeof(GraphicsFile));
    files->count += 1;
    file = &files->files[at];
    Dc_memset(file, 0, sizeof(*file));
    Dc_memcpy(file->name, name.text, name.length);
    Dc_memcpy(file->style, style.text, style.length);
    return file;
}

static void graphicsDrop(GraphicsFiles *files, const GraphicsFile *file)
{
    uint32_t at = (uint32_t)(file - files->files);

    Dc_memmove(&files->files[at], &files->files[at + 1], (files->count - at - 1) * (uint32_t)sizeof(GraphicsFile));
    files->count -= 1;
}

const GraphicsFile *GraphicsFiles_Find(const GraphicsFiles *files, DcStr style, DcStr name)
{
    int found = 0;
    uint32_t at = graphicsPlace(files, style, name, &found);

    if (!found)
        return 0;

    return &files->files[at];
}

const GraphicsFile *GraphicsFiles_Serve(const GraphicsFiles *files, DcStr style, DcStr name)
{
    const GraphicsFile *file = 0;

    if (GraphicsFiles_IsStyle(style))
        file = GraphicsFiles_Find(files, style, name);

    if (!file)
        file = GraphicsFiles_Find(files, DC_STR(""), name);

    return file;
}

/* root, or root/styles/<style> for a style's files */
static DcStatus graphicsTree(const char *root, DcStr style, char *out, uint32_t cap)
{
    char relative[sizeof(GRAPHICS_STYLES) + GRAPHICS_STYLE_MAX + 1];
    U_SStream ss;

    if (style.length == 0)
        return Pl_PathJoin(out, cap, root, "");

    U_sstream_init(&ss, relative, sizeof(relative));
    U_sstream_put_str(&ss, GRAPHICS_STYLES "/");
    U_sstream_put_strn(&ss, style.text, style.length);

    if (ss.status != U_SSTREAM_OK)
        return DC_ERR_NO_SPACE;

    return Pl_PathJoin(out, cap, root, relative);
}

/* root[/styles/<style>]/<kind>/<name>.grph */
static DcStatus graphicsPath(const char *root, DcStr style, DcStr name, char *out, uint32_t cap)
{
    char relative[GRAPHICS_NAME_MAX + GRAPHICS_SUFFIX_LENGTH + 1];
    char tree[PL_PATH_MAX];

    if (graphicsTree(root, style, tree, sizeof(tree)) != DC_OK)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(relative, name.text, name.length);
    Dc_memcpy(relative + name.length, GRAPHICS_SUFFIX, GRAPHICS_SUFFIX_LENGTH + 1);
    return Pl_PathJoin(out, cap, tree, relative);
}

DcStatus GraphicsFiles_Where(const GraphicsFiles *files, const GraphicsFile *file, char *path, uint32_t cap,
                             uint32_t *size, const uint8_t **hash)
{
    DcStr name = DcStr_Bounded(file->name, sizeof(file->name));
    DcStr style = DcStr_Bounded(file->style, sizeof(file->style));

    if (file->isUploaded)
    {
        *size = file->uploadSize;
        *hash = file->uploadHash;
        return graphicsPath(files->uploads, style, name, path, cap);
    }

    *size = file->shippedSize;
    *hash = file->shippedHash;
    return graphicsPath(files->shipped, style, name, path, cap);
}

/* The file at path checked, read in pieces: its verdict, its length and SHA-1 when GOOD;
   DC_ERR_IO when it cannot be opened or read, no verdict then. */
static DcStatus graphicsCheckFile(const char *path, GraphicsCheckVerdict *verdict, uint32_t *length,
                                  uint8_t hash[DC_SHA1_SIZE])
{
    uint8_t piece[GRAPHICS_PIECE];
    GraphicsCheck check;
    PlFile file;
    DcStatus status;
    uint32_t count = 0;
    uint64_t total = 0;

    *length = 0;
    *verdict = GRAPHICS_CHECK_GOING;

    if (Pl_FileOpen(&file, path) != DC_OK)
        return DC_ERR_IO;

    GraphicsCheck_Init(&check);

    while ((status = Pl_FileRead(&file, piece, sizeof(piece), &count)) == DC_OK && count > 0 &&
           total <= GRAPHICS_FILE_BYTES_MAX)
    {
        total += count;
        if (GraphicsCheck_Feed(&check, piece, count) != GRAPHICS_CHECK_GOING)
            break;
    }

    Pl_FileClose(&file);

    if (status != DC_OK)
        return DC_ERR_IO;

    *verdict = GRAPHICS_CHECK_SIZE;

    if (total <= GRAPHICS_FILE_BYTES_MAX)
    {
        *length = (uint32_t)total;
        *verdict = GraphicsCheck_Finish(&check, hash);
    }

    return DC_OK;
}

/* Each <kind>/<name>.grph under tree into the index, of style, empty for the library's, as
   shipped or uploaded. */
static void graphicsScanTree(GraphicsFiles *files, const char *tree, DcStr style, int isUpload)
{
    char kind[GRAPHICS_NAME_MAX + 1];
    char leaf[GRAPHICS_NAME_MAX + GRAPHICS_SUFFIX_LENGTH + 1];
    char name[GRAPHICS_NAME_MAX + 1];
    char dir[PL_PATH_MAX];
    char path[PL_PATH_MAX];
    uint8_t hash[DC_SHA1_SIZE];
    uint32_t size = 0;
    uint32_t kindLength;
    uint32_t leafLength;
    GraphicsCheckVerdict verdict;
    GraphicsFile *file;
    DcStatus next;
    PlDir kinds;
    PlDir leaves;
    int isDirectory = 0;

    if (tree[0] == '\0' || Pl_DirOpen(&kinds, tree) != DC_OK)
        return;

    /* an entry whose name is too long for one of the library's skipped, not the end */
    while ((next = Pl_DirNext(&kinds, kind, sizeof(kind), &isDirectory)) != DC_ERR_NOT_FOUND)
    {
        if (next != DC_OK || !isDirectory || Pl_PathJoin(dir, sizeof(dir), tree, kind) != DC_OK ||
            Pl_DirOpen(&leaves, dir) != DC_OK)
            continue;

        kindLength = Dc_strnlen(kind, sizeof(kind));

        while ((next = Pl_DirNext(&leaves, leaf, sizeof(leaf), &isDirectory)) != DC_ERR_NOT_FOUND)
        {
            if (next != DC_OK)
                continue;

            leafLength = Dc_strnlen(leaf, sizeof(leaf));

            if (isDirectory || leafLength <= GRAPHICS_SUFFIX_LENGTH ||
                !Dc_streq(leaf + leafLength - GRAPHICS_SUFFIX_LENGTH, GRAPHICS_SUFFIX) ||
                kindLength + 1 + leafLength - GRAPHICS_SUFFIX_LENGTH > GRAPHICS_NAME_MAX)
                continue;

            Dc_memcpy(name, kind, kindLength);
            name[kindLength] = '/';
            Dc_memcpy(name + kindLength + 1, leaf, leafLength - GRAPHICS_SUFFIX_LENGTH);
            name[kindLength + 1 + leafLength - GRAPHICS_SUFFIX_LENGTH] = '\0';

            files->stats.scanned += 1;

            if (!GraphicsFiles_IsName(DcStr_Bounded(name, sizeof(name))) || Pl_PathJoin(path, sizeof(path), dir, leaf) != DC_OK ||
                graphicsCheckFile(path, &verdict, &size, hash) != DC_OK || verdict != GRAPHICS_CHECK_GOOD)
            {
                files->stats.refused += 1;
                continue;
            }

            file = graphicsEntry(files, style, DcStr_Bounded(name, sizeof(name)));

            if (!file)
            {
                files->stats.refused += 1;
                continue;
            }

            if (isUpload)
            {
                file->isUploaded = 1;
                file->uploadSize = size;
                Dc_memcpy(file->uploadHash, hash, sizeof(hash));
                files->uploadBytes += size;
            }
            else
            {
                file->isShipped = 1;
                file->shippedSize = size;
                Dc_memcpy(file->shippedHash, hash, sizeof(hash));
            }
        }

        Pl_DirClose(&leaves);
    }

    Pl_DirClose(&kinds);
}

/* The library under root, then each style's under root/styles, as shipped or uploaded. */
static void graphicsScanRoot(GraphicsFiles *files, const char *root, int isUpload)
{
    char style[GRAPHICS_STYLE_MAX + 1];
    char styles[PL_PATH_MAX];
    char tree[PL_PATH_MAX];
    PlDir dir;
    DcStatus next;
    int isDirectory = 0;

    graphicsScanTree(files, root, DC_STR(""), isUpload);

    if (root[0] == '\0' || Pl_PathJoin(styles, sizeof(styles), root, GRAPHICS_STYLES) != DC_OK ||
        Pl_DirOpen(&dir, styles) != DC_OK)
        return;

    /* a name too long for a style's skipped, not the end */
    while ((next = Pl_DirNext(&dir, style, sizeof(style), &isDirectory)) != DC_ERR_NOT_FOUND)
    {
        if (next == DC_OK && isDirectory && GraphicsFiles_IsStyle(DcStr_Bounded(style, sizeof(style))) &&
            Pl_PathJoin(tree, sizeof(tree), styles, style) == DC_OK)
            graphicsScanTree(files, tree, DcStr_Bounded(style, sizeof(style)), isUpload);
    }

    Pl_DirClose(&dir);
}

/* The part files a run left behind, removed. */
static void graphicsRemoveParts(GraphicsFiles *files)
{
    char dir[PL_PATH_MAX];
    char path[PL_PATH_MAX];
    char leaf[64];
    PlDir parts;
    DcStatus next;
    int isDirectory = 0;

    if (files->uploads[0] == '\0' || Pl_PathJoin(dir, sizeof(dir), files->uploads, GRAPHICS_PART_DIR) != DC_OK ||
        Pl_DirOpen(&parts, dir) != DC_OK)
        return;

    while ((next = Pl_DirNext(&parts, leaf, sizeof(leaf), &isDirectory)) != DC_ERR_NOT_FOUND)
    {
        if (next == DC_OK && !isDirectory && Pl_PathJoin(path, sizeof(path), dir, leaf) == DC_OK && Pl_FileRemove(path) == DC_OK)
            files->stats.parts += 1;
    }

    Pl_DirClose(&parts);
}

void GraphicsFiles_Scan(GraphicsFiles *files)
{
    files->count = 0;
    files->uploadBytes = 0;
    graphicsRemoveParts(files);
    graphicsScanRoot(files, files->shipped, 0);
    graphicsScanRoot(files, files->uploads, 1);
}

GraphicsFilesVerdict GraphicsFiles_Take(const GraphicsFiles *files, DcStr style, DcStr name, uint64_t length)
{
    const GraphicsFile *file;
    uint64_t total = files->uploadBytes + length;

    if (!GraphicsFiles_IsName(name))
        return GRAPHICS_FILES_NAME;

    if (style.length > 0 && !GraphicsFiles_IsStyle(style))
        return GRAPHICS_FILES_STYLE;

    if (length == 0 || length > GRAPHICS_FILE_BYTES_MAX)
        return GRAPHICS_FILES_TOO_LARGE;

    file = GraphicsFiles_Find(files, style, name);

    if (file && file->isUploaded)
        total -= file->uploadSize;
    else if (!file && files->count == GRAPHICS_FILES_MAX)
        return GRAPHICS_FILES_FULL;

    if (total > GRAPHICS_UPLOADS_BYTES_MAX)
        return GRAPHICS_FILES_FULL;

    return GRAPHICS_FILES_OK;
}

DcStatus GraphicsFiles_PartPath(const GraphicsFiles *files, uint32_t tag, char *out, uint32_t cap)
{
    char dir[PL_PATH_MAX];
    char leaf[32];
    U_SStream ss;

    if (files->uploads[0] == '\0')
        return DC_ERR_STATE;

    if (Pl_PathJoin(dir, sizeof(dir), files->uploads, GRAPHICS_PART_DIR) != DC_OK || Pl_MakeDirs(dir) != DC_OK)
        return DC_ERR_IO;

    U_sstream_init(&ss, leaf, sizeof(leaf));
    U_sstream_put_str(&ss, "in-");
    U_sstream_put_hex_u64(&ss, tag, 8, 0);
    U_sstream_put_str(&ss, ".part");
    return Pl_PathJoin(out, cap, dir, leaf);
}

GraphicsFilesVerdict GraphicsFiles_Put(GraphicsFiles *files, DcStr style, DcStr name, const char *part, uint64_t length,
                                       int *isNew, GraphicsCheckVerdict *check)
{
    GraphicsFilesVerdict verdict = GraphicsFiles_Take(files, style, name, length);
    char tree[PL_PATH_MAX];
    char kindDir[PL_PATH_MAX];
    char kind[GRAPHICS_NAME_MAX + 1];
    char path[PL_PATH_MAX];
    uint8_t hash[DC_SHA1_SIZE];
    uint32_t size = 0;
    uint32_t slash = 0;
    GraphicsFile *file;

    *isNew = 0;
    *check = GRAPHICS_CHECK_GOING;

    if (verdict == GRAPHICS_FILES_OK && graphicsCheckFile(part, check, &size, hash) != DC_OK)
        verdict = GRAPHICS_FILES_IO;
    else if (verdict == GRAPHICS_FILES_OK && (*check != GRAPHICS_CHECK_GOOD || size != length))
        verdict = GRAPHICS_FILES_BAD;

    while (verdict == GRAPHICS_FILES_OK && slash < name.length && name.text[slash] != '/')
        slash += 1;

    if (verdict == GRAPHICS_FILES_OK)
    {
        Dc_memcpy(kind, name.text, slash);
        kind[slash] = '\0';

        if (graphicsTree(files->uploads, style, tree, sizeof(tree)) != DC_OK ||
            Pl_PathJoin(kindDir, sizeof(kindDir), tree, kind) != DC_OK || Pl_MakeDirs(kindDir) != DC_OK ||
            graphicsPath(files->uploads, style, name, path, sizeof(path)) != DC_OK || Pl_FileRename(part, path) != DC_OK)
            verdict = GRAPHICS_FILES_IO;
    }

    if (verdict != GRAPHICS_FILES_OK)
    {
        (void)Pl_FileRemove(part);
        files->stats.badPuts += 1;
        return verdict;
    }

    *isNew = GraphicsFiles_Find(files, style, name) == 0;
    file = graphicsEntry(files, style, name);

    if (file->isUploaded)
        files->uploadBytes -= file->uploadSize;

    file->isUploaded = 1;
    file->uploadSize = size;
    Dc_memcpy(file->uploadHash, hash, sizeof(hash));
    files->uploadBytes += size;
    files->stats.put += 1;
    return GRAPHICS_FILES_OK;
}

GraphicsFilesVerdict GraphicsFiles_Remove(GraphicsFiles *files, DcStr style, DcStr name)
{
    const GraphicsFile *found = GraphicsFiles_Find(files, style, name);
    GraphicsFile *file;
    char path[PL_PATH_MAX];

    if (!found)
        return GRAPHICS_FILES_NOT_FOUND;

    if (!found->isUploaded)
        return GRAPHICS_FILES_SHIPPED;

    if (graphicsPath(files->uploads, style, name, path, sizeof(path)) != DC_OK || Pl_FileRemove(path) == DC_ERR_IO)
        return GRAPHICS_FILES_IO;

    file = &files->files[found - files->files];
    files->uploadBytes -= file->uploadSize;
    files->stats.removed += 1;

    if (file->isShipped)
    {
        file->isUploaded = 0;
        file->uploadSize = 0;
        Dc_memset(file->uploadHash, 0, sizeof(file->uploadHash));
    }
    else
    {
        graphicsDrop(files, file);
    }

    return GRAPHICS_FILES_OK;
}

void GraphicsFiles_HashText(const uint8_t hash[DC_SHA1_SIZE], char out[GRAPHICS_HASH_TEXT + 1])
{
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, out, GRAPHICS_HASH_TEXT + 1);

    for (i = 0; i < DC_SHA1_SIZE; i++)
        U_sstream_put_hex_u64(&ss, hash[i], 2, 0);
}
