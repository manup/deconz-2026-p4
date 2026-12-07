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
#include "http_root.h"

typedef struct HttpRootType
{
    const char *extension;
    const char *type;
} HttpRootType;

/* modules need text/javascript */
static const HttpRootType s_types[] = {
    {"html", "text/html; charset=utf-8"},
    {"css", "text/css; charset=utf-8"},
    {"js", "text/javascript; charset=utf-8"},
    {"mjs", "text/javascript; charset=utf-8"},
    {"json", "application/json"},
    {"map", "application/json"},
    {"webmanifest", "application/manifest+json"},
    {"txt", "text/plain; charset=utf-8"},
    {"svg", "image/svg+xml"},
    {"png", "image/png"},
    {"jpg", "image/jpeg"},
    {"jpeg", "image/jpeg"},
    {"gif", "image/gif"},
    {"webp", "image/webp"},
    {"ico", "image/x-icon"},
    {"woff", "font/woff"},
    {"woff2", "font/woff2"},
    {"wasm", "application/wasm"},
};

static int httpRootIsRefused(uint8_t octet)
{
    return octet < 0x20 || octet == 0x7f || octet == '\\' || octet == ':';
}

/* path decoded into out as HttpRoot_Path takes it; out left as far as it was written when refused. */
static DcStatus httpRootDecode(DcStr path, char *out, uint32_t cap, uint32_t *length)
{
    uint32_t segmentAt = 0;
    uint32_t used = 0;
    uint32_t i;
    int high;
    int low;
    uint8_t octet;

    if (path.length == 0 || path.text[0] != '/')
        return DC_ERR_INVALID;

    for (i = 1; i < path.length; i++)
    {
        octet = (uint8_t)path.text[i];

        if (octet == '%')
        {
            if (path.length - i < 3)
                return DC_ERR_INVALID;

            high = U_digit_value(path.text[i + 1], 16);
            low = U_digit_value(path.text[i + 2], 16);

            if (high < 0 || low < 0)
                return DC_ERR_INVALID;

            octet = (uint8_t)(high << 4 | low);
            i += 2;
        }

        if (octet == '/' && used == segmentAt)
            return DC_ERR_INVALID;

        if (octet != '/' && (httpRootIsRefused(octet) || (octet == '.' && used == segmentAt)))
            return DC_ERR_INVALID;

        if (used + 1 >= cap)
            return DC_ERR_NO_SPACE;

        out[used] = (char)octet;
        used++;

        if (octet == '/')
            segmentAt = used;
    }

    if (used == segmentAt)
    {
        if (used + sizeof(HTTP_ROOT_INDEX) > cap)
            return DC_ERR_NO_SPACE;

        Dc_memcpy(out + used, HTTP_ROOT_INDEX, sizeof(HTTP_ROOT_INDEX) - 1);
        used += (uint32_t)sizeof(HTTP_ROOT_INDEX) - 1;
    }

    out[used] = '\0';
    *length = used;
    return DC_OK;
}

DcStatus HttpRoot_Path(DcStr path, char *out, uint32_t cap, uint32_t *length)
{
    DcStatus status;

    *length = 0;

    if (cap == 0)
        return DC_ERR_NO_SPACE;

    status = httpRootDecode(path, out, cap, length);

    if (status != DC_OK)
        out[0] = '\0';

    return status;
}

DcStr HttpRoot_Type(DcStr name)
{
    DcStr extension = DC_STR("");
    uint32_t i;

    for (i = name.length; i > 0 && name.text[i - 1] != '/'; i--)
    {
        if (name.text[i - 1] == '.')
        {
            extension = DcStr_Make(name.text + i, name.length - i);
            break;
        }
    }

    for (i = 0; i < sizeof(s_types) / sizeof(s_types[0]); i++)
    {
        if (DcStr_EqualCaseless(extension, DcStr_Bounded(s_types[i].extension, 16)))
            return DcStr_Bounded(s_types[i].type, 64);
    }

    return DC_STR("application/octet-stream");
}

uint32_t HttpRoot_Etag(const PlFileInfo *info, char *out)
{
    U_SStream ss;

    U_sstream_init(&ss, out, HTTP_ROOT_ETAG_MAX);
    U_sstream_put_char(&ss, '"');
    U_sstream_put_hex_u64(&ss, info->id, 1, 0);
    U_sstream_put_char(&ss, '-');
    U_sstream_put_hex_u64(&ss, info->changedNs, 1, 0);
    U_sstream_put_char(&ss, '-');
    U_sstream_put_hex_u64(&ss, info->size, 1, 0);
    U_sstream_put_char(&ss, '"');
    return ss.pos;
}

/* 1 when real is the root or lies under it, no segment of it there starting with a dot. */
static int httpRootIsUnder(DcStr root, const char *real)
{
    DcStr rest = DcStr_Bounded(real, PL_PATH_MAX);
    DcStr segment;

    if (!DcStr_StartsWith(rest, root))
        return 0;

    rest = DcStr_Make(rest.text + root.length, rest.length - root.length);

    /* every root but "/" is followed by a separator */
    if (root.length > 1 && rest.length > 0)
    {
        if (rest.text[0] != '/')
            return 0;

        rest = DcStr_Make(rest.text + 1, rest.length - 1);
    }

    while (DcStr_Split(&rest, '/', &segment))
    {
        if (segment.length > 0 && segment.text[0] == '.')
            return 0;
    }

    return 1;
}

/* The regular file at candidate opened, its real path in real, when that lies under the
   root; DC_ERR_INVALID with info's kind for a directory or anything else there. */
static DcStatus httpRootOpenUnder(DcStr root, const char *candidate, char *real, PlFile *file, PlFileInfo *info)
{
    DcStatus status;

    info->kind = PL_FILE_OTHER;

    if (Pl_RealPath(candidate, real, PL_PATH_MAX) != DC_OK || !httpRootIsUnder(root, real))
        return DC_ERR_NOT_FOUND;

    status = Pl_FileOpenRegular(file, real, info);

    if (status != DC_OK)
        return status;

    /* a directory on the way may have become a link since it was resolved: where the open
       file lies is what counts */
    if (Pl_FilePath(file, real, PL_PATH_MAX) != DC_OK || !httpRootIsUnder(root, real))
    {
        Pl_FileClose(file);
        return DC_ERR_NOT_FOUND;
    }

    return DC_OK;
}

DcStatus HttpRoot_Open(const char *root, DcStr path, HttpRootFile *out)
{
    char name[PL_PATH_MAX];
    char rootReal[PL_PATH_MAX];
    char candidate[PL_PATH_MAX];
    char real[PL_PATH_MAX];
    DcStr served;
    DcStr rootView;
    PlFileInfo info;
    uint32_t nameLength;
    DcStatus status;

    out->file.handle = -1;

    if (HttpRoot_Path(path, name, sizeof(name), &nameLength) != DC_OK ||
        Pl_RealPath(root, rootReal, sizeof(rootReal)) != DC_OK ||
        Pl_PathJoin(candidate, sizeof(candidate), rootReal, name) != DC_OK)
        return DC_ERR_NOT_FOUND;

    rootView = DcStr_Bounded(rootReal, sizeof(rootReal));
    served = DcStr_Make(name, nameLength);
    status = httpRootOpenUnder(rootView, candidate, real, &out->file, &info);

    if (status == DC_ERR_INVALID && info.kind == PL_FILE_DIRECTORY)
    {
        if (Pl_PathJoin(candidate, sizeof(candidate), real, HTTP_ROOT_INDEX) != DC_OK)
            return DC_ERR_NOT_FOUND;

        served = DC_STR(HTTP_ROOT_INDEX);
        status = httpRootOpenUnder(rootView, candidate, real, &out->file, &info);
    }

    if (status != DC_OK)
        return DC_ERR_NOT_FOUND;

    if (info.size > HTTP_ROOT_FILE_BYTES_MAX)
    {
        Pl_FileClose(&out->file);
        return DC_ERR_NO_SPACE;
    }

    out->size = info.size;
    out->type = HttpRoot_Type(served);
    out->etagLength = HttpRoot_Etag(&info, out->etag);
    return DC_OK;
}
