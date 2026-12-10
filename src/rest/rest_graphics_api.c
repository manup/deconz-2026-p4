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
#include "rest_graphics_api.h"

/* "/graphics/<kind>/<name>?style=<style>" */
#define REST_GRAPHICS_ADDRESS_MAX (sizeof("/graphics/?style=") + GRAPHICS_NAME_MAX + GRAPHICS_STYLE_MAX)

/* The library, the core thread's. */
static GraphicsFiles s_files;

/* The event the last call made, until the actor takes it. */
static struct
{
    int has;
    const char *what;               /* "added", "changed", "deleted" */
    char name[GRAPHICS_NAME_MAX + 1];
    char style[GRAPHICS_STYLE_MAX + 1];   /* empty: the library's */
    char hash[GRAPHICS_HASH_TEXT + 1];
} s_event;

void RestGraphicsApi_Init(const char *shipped, const char *uploads)
{
    GraphicsFiles_Init(&s_files, shipped, uploads);
    GraphicsFiles_Scan(&s_files);
    s_event.has = 0;
}

static int restGraphicsIsFile(const RestRoute *route)
{
    return DcStr_EqualText(route->path.resource, "graphics") && route->path.partCount == 2;
}

int RestGraphicsApi_TakesFile(uint8_t method, DcStr path)
{
    RestRoute route;

    if (method != HTTP_METHOD_PUT)
        return 0;

    RestRoute_Parse(path, (HttpMethod)method, &route);
    return route.kind != REST_ROUTE_NONE && restGraphicsIsFile(&route);
}

/* "<kind>/<name>" of the path's two parts into out; its view, empty when it does not fit. */
static DcStr restGraphicsName(const RestRoute *route, char out[GRAPHICS_NAME_MAX + 1])
{
    DcStr kind = route->path.parts[0];
    DcStr name = route->path.parts[1];

    if (kind.length + 1 + name.length > GRAPHICS_NAME_MAX)
        return DcStr_Make(out, 0);

    Dc_memcpy(out, kind.text, kind.length);
    out[kind.length] = '/';
    Dc_memcpy(out + kind.length + 1, name.text, name.length);
    out[kind.length + 1 + name.length] = '\0';
    return DcStr_Make(out, kind.length + 1 + name.length);
}

static void restGraphicsEvent(const char *what, DcStr style, DcStr name, const uint8_t *hash)
{
    s_event.has = 1;
    s_event.what = what;
    Dc_memcpy(s_event.name, name.text, name.length);
    s_event.name[name.length] = '\0';
    Dc_memcpy(s_event.style, style.text, style.length);
    s_event.style[style.length] = '\0';
    s_event.hash[0] = '\0';

    if (hash)
        GraphicsFiles_HashText(hash, s_event.hash);
}

int RestGraphicsApi_TakeEvent(JsonWrite *out)
{
    if (!s_event.has)
        return 0;

    s_event.has = 0;
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DcStr_Bounded(s_event.what, 8));

    if (s_event.hash[0] != '\0')
    {
        JsonWrite_Key(out, DC_STR("hash"));
        JsonWrite_String(out, DcStr_Bounded(s_event.hash, sizeof(s_event.hash)));
    }

    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Bounded(s_event.name, sizeof(s_event.name)));
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DC_STR("graphics"));

    if (s_event.style[0] != '\0')
    {
        JsonWrite_Key(out, DC_STR("style"));
        JsonWrite_String(out, DcStr_Bounded(s_event.style, sizeof(s_event.style)));
    }

    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_ObjectEnd(out);
    return 1;
}

/* A file's key in the list: its name for the library's, styles/<style>/<name> for a
   style's, which no name of the library is. */
static DcStr restGraphicsListKey(const GraphicsFile *file, char *out, uint32_t cap)
{
    U_SStream ss;
    DcStr style;
    DcStr name;

    if (file->style[0] == '\0')
        return DcStr_Bounded(file->name, sizeof(file->name));

    U_sstream_init(&ss, out, cap);
    style = DcStr_Bounded(file->style, sizeof(file->style));
    name = DcStr_Bounded(file->name, sizeof(file->name));
    U_sstream_put_str(&ss, GRAPHICS_STYLES "/");
    U_sstream_put_strn(&ss, style.text, style.length);
    U_sstream_put_char(&ss, '/');
    U_sstream_put_strn(&ss, name.text, name.length);
    return DcStr_Make(out, ss.pos);
}

/* Which share of the list a file is written in: the library's names before the styles' keys,
   the styles' files, then the library's names after them, so the keys go in their order. */
static uint32_t restGraphicsListShare(const GraphicsFile *file)
{
    if (file->style[0] != '\0')
        return 1;

    if (DcStr_Compare(DcStr_Bounded(file->name, sizeof(file->name)), DC_STR(GRAPHICS_STYLES "/")) < 0)
        return 0;

    return 2;
}

/* GET /graphics: every file by its key, in the keys' order: the library's by name, each
   style's file under styles/<style>/, by style and name; a style's file names its style. */
static void restGraphicsList(RestAnswer *answer)
{
    char key[sizeof(GRAPHICS_STYLES) + GRAPHICS_STYLE_MAX + 1 + GRAPHICS_NAME_MAX + 1];
    char hash[GRAPHICS_HASH_TEXT + 1];
    const GraphicsFile *file;
    uint32_t share;
    uint32_t i;

    answer->status = 200;
    JsonWrite_ObjectBegin(&answer->json);

    for (share = 0; share < 3; share++)
    {
        for (i = 0; i < s_files.count; i++)
        {
            file = &s_files.files[i];

            if (restGraphicsListShare(file) != share)
                continue;

            if (file->isUploaded)
                GraphicsFiles_HashText(file->uploadHash, hash);
            else
                GraphicsFiles_HashText(file->shippedHash, hash);

            JsonWrite_Key(&answer->json, restGraphicsListKey(file, key, sizeof(key)));
            JsonWrite_ObjectBegin(&answer->json);
            JsonWrite_Key(&answer->json, DC_STR("hash"));
            JsonWrite_String(&answer->json, DcStr_Bounded(hash, sizeof(hash)));
            JsonWrite_Key(&answer->json, DC_STR("shipped"));
            JsonWrite_Bool(&answer->json, file->isShipped);
            JsonWrite_Key(&answer->json, DC_STR("size"));

            if (file->isUploaded)
                JsonWrite_UInt(&answer->json, file->uploadSize);
            else
                JsonWrite_UInt(&answer->json, file->shippedSize);

            if (file->style[0] != '\0')
            {
                JsonWrite_Key(&answer->json, DC_STR("style"));
                JsonWrite_String(&answer->json, DcStr_Bounded(file->style, sizeof(file->style)));
            }

            JsonWrite_Key(&answer->json, DC_STR("uploaded"));
            JsonWrite_Bool(&answer->json, file->isUploaded);
            JsonWrite_ObjectEnd(&answer->json);
        }
    }

    JsonWrite_ObjectEnd(&answer->json);
}

static void restGraphicsNotThere(RestAnswer *answer, const RestRoute *route)
{
    RestApi_Error(answer, 404, REST_ERR_RESOURCE_NOT_AVAILABLE, route->path.address, DC_STR("resource not available"));
}

/* The style a call's query names, empty for none; *isNamed whether it names one at all. */
static DcStr restGraphicsStyle(const RestCall *call, int *isNamed)
{
    DcStr style = DC_STR("");

    *isNamed = Http_QueryValue(call->query, DC_STR("style"), &style);
    return style;
}

/* The address of a file, of its name and style checked rather than the path as it came:
   "/graphics/<kind>/<name>", "?style=<style>" after it for a style's file. */
static DcStr restGraphicsAddress(DcStr style, DcStr name, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/graphics/");
    U_sstream_put_strn(&ss, name.text, name.length);

    if (style.length > 0)
    {
        U_sstream_put_str(&ss, "?style=");
        U_sstream_put_strn(&ss, style.text, style.length);
    }

    return DcStr_Make(out, ss.pos);
}

/* GET /graphics/<kind>/<name>[?style=<style>]: the file, sent from where it lies; the
   library's for a style not known. */
static void restGraphicsGet(RestAnswer *answer, const RestRoute *route, DcStr style, DcStr name)
{
    char hash[GRAPHICS_HASH_TEXT + 1];
    const GraphicsFile *file = GraphicsFiles_Serve(&s_files, style, name);
    const uint8_t *digest = 0;
    uint32_t size = 0;

    if (!file || GraphicsFiles_Where(&s_files, file, answer->file, sizeof(answer->file), &size, &digest) != DC_OK)
    {
        answer->file[0] = '\0';
        restGraphicsNotThere(answer, route);
        return;
    }

    GraphicsFiles_HashText(digest, hash);
    answer->etag[0] = '"';
    Dc_memcpy(answer->etag + 1, hash, GRAPHICS_HASH_TEXT);
    answer->etag[GRAPHICS_HASH_TEXT + 1] = '"';
    answer->etag[GRAPHICS_HASH_TEXT + 2] = '\0';
    answer->fileLength = size;
    answer->status = 200;
    answer->isEmpty = 1;
}

/* A verdict that refuses an upload: its status and deCONZ v2's error. */
static void restGraphicsRefuse(RestAnswer *answer, const RestRoute *route, GraphicsFilesVerdict verdict,
                               GraphicsCheckVerdict check)
{
    switch (verdict)
    {
    case GRAPHICS_FILES_NAME:
        RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, route->path.address,
                      DC_STR("a graphic's name is <kind>/<name>, of a-z, 0-9 and -"));
        break;
    case GRAPHICS_FILES_STYLE:
        RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, route->path.address,
                      DC_STR("a style's name is one part of a-z, 0-9 and -, 32 octets at most"));
        break;
    case GRAPHICS_FILES_TOO_LARGE:
        RestApi_Error(answer, 413, REST_ERR_INVALID_VALUE, route->path.address,
                      DC_STR("a graphic is a body of 1 MiB at most"));
        break;
    case GRAPHICS_FILES_FULL:
        RestApi_Error(answer, 507, REST_ERR_TOO_MANY_ITEMS, route->path.address,
                      DC_STR("the uploads are 32 MiB at most, the index 1024 files"));
        break;
    case GRAPHICS_FILES_BAD:
        RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, route->path.address,
                      DcStr_Bounded(GraphicsCheck_Text(check), 64));
        break;
    default:
        RestApi_Error(answer, 500, REST_ERR_INTERNAL, route->path.address, DC_STR("the uploads could not be written"));
        break;
    }
}

/* PUT: a held body taken into its part file, or one written there put in place, of the
   library or of style. */
static void restGraphicsPut(const RestCall *call, DcStr style, DcStr name)
{
    const RestUpload *upload = call->upload;
    const GraphicsFile *file;
    GraphicsFilesVerdict verdict;
    GraphicsCheckVerdict check = GRAPHICS_CHECK_GOING;
    char part[PL_PATH_MAX];
    char hash[GRAPHICS_HASH_TEXT + 1];
    char address[REST_GRAPHICS_ADDRESS_MAX];
    int isNew = 0;

    if (!upload || (!upload->isHeld && upload->file.length == 0))
    {
        RestApi_Error(call->answer, 400, REST_ERR_INVALID_VALUE, call->route->path.address,
                      DC_STR("a graphic is uploaded as the body of its PUT"));
        return;
    }

    if (upload->isHeld)
    {
        verdict = GraphicsFiles_Take(&s_files, style, name, upload->length);

        if (verdict == GRAPHICS_FILES_OK && GraphicsFiles_PartPath(&s_files, upload->tag, part, sizeof(part)) != DC_OK)
            verdict = GRAPHICS_FILES_IO;

        if (verdict != GRAPHICS_FILES_OK)
        {
            restGraphicsRefuse(call->answer, call->route, verdict, check);
            return;
        }

        Dc_memcpy(call->answer->file, part, Dc_strnlen(part, sizeof(part)) + 1);
        call->answer->status = HTTP_MSG_TAKE;
        call->answer->isEmpty = 1;
        return;
    }

    if (upload->file.length >= sizeof(part))
    {
        restGraphicsRefuse(call->answer, call->route, GRAPHICS_FILES_IO, check);
        return;
    }

    Dc_memcpy(part, upload->file.text, upload->file.length);
    part[upload->file.length] = '\0';
    verdict = GraphicsFiles_Put(&s_files, style, name, part, upload->length, &isNew, &check);

    if (verdict != GRAPHICS_FILES_OK)
    {
        restGraphicsRefuse(call->answer, call->route, verdict, check);
        return;
    }

    file = GraphicsFiles_Find(&s_files, style, name);
    GraphicsFiles_HashText(file->uploadHash, hash);

    if (isNew)
        restGraphicsEvent("added", style, name, file->uploadHash);
    else
        restGraphicsEvent("changed", style, name, file->uploadHash);

    call->answer->status = 200;
    JsonWrite_ArrayBegin(&call->answer->json);
    RestApi_SuccessBegin(&call->answer->json, restGraphicsAddress(style, name, address, sizeof(address)));
    JsonWrite_ObjectBegin(&call->answer->json);
    JsonWrite_Key(&call->answer->json, DC_STR("hash"));
    JsonWrite_String(&call->answer->json, DcStr_Bounded(hash, sizeof(hash)));
    JsonWrite_Key(&call->answer->json, DC_STR("size"));
    JsonWrite_UInt(&call->answer->json, file->uploadSize);
    JsonWrite_ObjectEnd(&call->answer->json);
    RestApi_SuccessEnd(&call->answer->json);
    JsonWrite_ArrayEnd(&call->answer->json);
}

/* DELETE: the upload of the library or of style removed, a shipped file of its style and
   name shown again. */
static void restGraphicsDelete(const RestCall *call, DcStr style, DcStr name)
{
    static const char suffix[] = " deleted.";
    char text[REST_GRAPHICS_ADDRESS_MAX + sizeof(suffix)];
    GraphicsFilesVerdict verdict = GraphicsFiles_Remove(&s_files, style, name);
    const GraphicsFile *shown;
    DcStr address = call->route->path.address;
    DcStr fileAddress;

    if (verdict == GRAPHICS_FILES_NOT_FOUND)
    {
        restGraphicsNotThere(call->answer, call->route);
        return;
    }

    if (verdict == GRAPHICS_FILES_SHIPPED)
    {
        RestApi_Error(call->answer, 403, REST_ERR_PARAMETER_NOT_MODIFIABLE, address,
                      DC_STR("a graphic that comes with the program is not deleted"));
        return;
    }

    if (verdict != GRAPHICS_FILES_OK)
    {
        restGraphicsRefuse(call->answer, call->route, verdict, GRAPHICS_CHECK_GOING);
        return;
    }

    /* a shipped file shown again changed what the style and name give; else they are gone */
    shown = GraphicsFiles_Find(&s_files, style, name);

    if (shown)
        restGraphicsEvent("changed", style, name, shown->shippedHash);
    else
        restGraphicsEvent("deleted", style, name, 0);

    fileAddress = restGraphicsAddress(style, name, text, sizeof(text));
    Dc_memcpy(text + fileAddress.length, suffix, sizeof(suffix));
    call->answer->status = 200;
    JsonWrite_ArrayBegin(&call->answer->json);
    JsonWrite_ObjectBegin(&call->answer->json);
    JsonWrite_Key(&call->answer->json, DC_STR("success"));
    JsonWrite_String(&call->answer->json, DcStr_Make(text, fileAddress.length + sizeof(suffix) - 1));
    JsonWrite_ObjectEnd(&call->answer->json);
    JsonWrite_ArrayEnd(&call->answer->json);
}

RestCallResult RestGraphicsApi_Call(const RestCall *call)
{
    const RestRoute *route = call->route;
    char buffer[GRAPHICS_NAME_MAX + 1];
    DcStr name;
    DcStr style;
    int isStyleNamed = 0;

    if (route->path.partCount == 0)
    {
        if (!Http_IsGet(call->method))
            return REST_CALL_NO_METHOD;

        restGraphicsList(call->answer);
        return REST_CALL_ANSWERED;
    }

    if (!restGraphicsIsFile(route))
        return REST_CALL_NO_PATH;

    name = restGraphicsName(route, buffer);
    style = restGraphicsStyle(call, &isStyleNamed);

    if (Http_IsGet(call->method))
    {
        restGraphicsGet(call->answer, route, style, name);
        return REST_CALL_ANSWERED;
    }

    if (call->method != HTTP_METHOD_PUT && call->method != HTTP_METHOD_DELETE)
        return REST_CALL_NO_METHOD;

    if (isStyleNamed && !GraphicsFiles_IsStyle(style))
        restGraphicsRefuse(call->answer, route, GRAPHICS_FILES_STYLE, GRAPHICS_CHECK_GOING);
    else if (call->method == HTTP_METHOD_PUT)
        restGraphicsPut(call, style, name);
    else
        restGraphicsDelete(call, style, name);

    return REST_CALL_ANSWERED;
}
