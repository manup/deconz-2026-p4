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
#include "library.h"
#include "paint.h"
#include "pl.h"
#include "png.h"
#include "pose.h"
#include "u_sstream_ex.h"
#include "vgor.h"
#include "vgor_inner.h"

#define VGOR_GIVEN_MAX 64u
#define VGOR_ROOTS_MAX 8u
#define VGOR_SIZE_DEFAULT 480u
#define VGOR_SIZE_MAX 2048u         /* a picture's width or height, the most the run's memory holds */
#define VGOR_MARGIN 16.0            /* pixels round what is drawn */
#define VGOR_ROOT_DEFAULT "graphics"

/* What render is asked: the file, the picture, the symbol, the inputs, the time, the size,
   the theme and where the files an instance names are found. */
typedef struct VgorRendering
{
    const char *file;
    const char *out;
    DcStr symbol;
    PoseGiven given[VGOR_GIVEN_MAX];
    const char *givenText[VGOR_GIVEN_MAX];
    uint8_t used[VGOR_GIVEN_MAX];
    uint32_t givenCount;
    const char *roots[VGOR_ROOTS_MAX];
    uint32_t rootCount;
    double time;
    uint32_t width;
    uint32_t height;
    int dark;
    Library library;
    PlFile picture;
} VgorRendering;

static void vgorSayAbout(const char *what, const char *about)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, what);
    U_sstream_put_str(&line.ss, about);
    VgorSay_End(&line);
}

static int vgorSize(const char *text, uint32_t *width, uint32_t *height)
{
    DcStr all = DcStr_Make(text, Dc_strnlen(text, VGOR_LINE_MAX));
    double w;
    double h;
    uint32_t used;
    uint32_t x = 0;

    while (x < all.length && text[x] != 'x')
        x++;

    if (x == 0 || x + 1u >= all.length || Pl_ParseDecimal(text, x, &w, &used) != DC_OK || used != x ||
        Pl_ParseDecimal(text + x + 1u, all.length - x - 1u, &h, &used) != DC_OK || used != all.length - x - 1u)
        return 0;

    if (!(w >= 1.0 && w <= VGOR_SIZE_MAX && h >= 1.0 && h <= VGOR_SIZE_MAX) || Pl_Floor(w) != w || Pl_Floor(h) != h)
        return 0;

    *width = (uint32_t)w;
    *height = (uint32_t)h;
    return 1;
}

/* The options: DC_OK, or a line said why not. */
static DcStatus vgorOptions(VgorRendering *r, int argc, const char *const *argv)
{
    uint32_t used;
    int a;

    r->width = VGOR_SIZE_DEFAULT;
    r->height = VGOR_SIZE_DEFAULT;

    for (a = 0; a < argc; a++)
    {
        if (Dc_streq(argv[a], "--dark"))
        {
            r->dark = 1;
            continue;
        }

        if (argv[a][0] != '-' || argv[a][1] != '-')
        {
            if (!r->file)
                r->file = argv[a];
            else if (!r->out)
                r->out = argv[a];
            else
                return DC_ERR_INVALID;

            continue;
        }

        if (a + 1 >= argc)
        {
            vgorSayAbout("vgor: no value given to ", argv[a]);
            return DC_ERR_INVALID;
        }

        if (Dc_streq(argv[a], "--symbol"))
        {
            r->symbol = DcStr_Make(argv[a + 1], Dc_strnlen(argv[a + 1], VGOR_LINE_MAX));
        }
        else if (Dc_streq(argv[a], "--input"))
        {
            if (r->givenCount == VGOR_GIVEN_MAX ||
                Pose_ParseGiven(DcStr_Make(argv[a + 1], Dc_strnlen(argv[a + 1], VGOR_LINE_MAX)),
                                &r->given[r->givenCount]) != DC_OK)
            {
                vgorSayAbout("vgor: no input of [<chain>:]<name>=<value>, a value a number, true, false, xy:, ct: or hs: ",
                             argv[a + 1]);
                return DC_ERR_INVALID;
            }

            r->givenText[r->givenCount] = argv[a + 1];
            r->givenCount++;
        }
        else if (Dc_streq(argv[a], "--time"))
        {
            if (Pl_ParseDecimal(argv[a + 1], Dc_strnlen(argv[a + 1], VGOR_LINE_MAX), &r->time, &used) != DC_OK ||
                used != Dc_strnlen(argv[a + 1], VGOR_LINE_MAX) || !(r->time >= 0.0))
            {
                vgorSayAbout("vgor: no time in milliseconds: ", argv[a + 1]);
                return DC_ERR_INVALID;
            }
        }
        else if (Dc_streq(argv[a], "--size"))
        {
            if (!vgorSize(argv[a + 1], &r->width, &r->height))
            {
                vgorSayAbout("vgor: no size of <width>x<height>, each 1 to 2048: ", argv[a + 1]);
                return DC_ERR_INVALID;
            }
        }
        else if (Dc_streq(argv[a], "--root"))
        {
            if (r->rootCount == VGOR_ROOTS_MAX)
            {
                VgorSay_Text("vgor: more roots than 8");
                return DC_ERR_INVALID;
            }

            r->roots[r->rootCount] = argv[a + 1];
            r->rootCount++;
        }
        else
        {
            vgorSayAbout("vgor: no option ", argv[a]);
            return DC_ERR_INVALID;
        }

        a++;
    }

    if (!r->file || !r->out)
        return DC_ERR_INVALID;

    if (r->rootCount == 0)
    {
        r->roots[0] = VGOR_ROOT_DEFAULT;
        r->rootCount = 1;
    }

    return DC_OK;
}

/* A file's octets kept in the arena, where its document's texts stay, and read. */
static DcStatus vgorDoc(const uint8_t *octets, uint32_t length, const GrphDoc **doc, GrphFaultAt *fault)
{
    Arena *arena = VgorRun_Arena();
    GrphDoc *read = Arena_Alloc(arena, sizeof(GrphDoc), sizeof(void *));
    uint8_t *kept = Arena_Alloc(arena, length + 1u, 1);
    DcStatus status;

    fault->fault = GRPH_FAULT_NONE;
    fault->at = 0;

    if (!read || !kept)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(kept, octets, length);
    status = Grph_Read(kept, length, arena, read, fault);
    *doc = read;
    return status;
}

/* The file of a library name from the first root that holds it, *doc 0 when none does or
   it is refused, said so. DC_ERR_NO_SPACE when the run's memory cannot hold it. */
static DcStatus vgorFind(const VgorRendering *r, DcStr name, const GrphDoc **doc)
{
    char path[PL_PATH_MAX];
    GrphFaultAt fault;
    VgorLine line;
    uint32_t length;
    uint32_t i;
    U_SStream ss;
    DcStatus status;

    *doc = 0;

    for (i = 0; i < r->rootCount; i++)
    {
        U_sstream_init(&ss, path, sizeof(path));
        U_sstream_put_str(&ss, r->roots[i]);
        U_sstream_put_str(&ss, "/");
        U_sstream_put_strn(&ss, name.text, name.length);
        U_sstream_put_str(&ss, ".grph");

        if (ss.status != U_SSTREAM_OK || Pl_ReadFile(path, VgorRun_Out(), GRPH_FILE_MAX, &length) != DC_OK)
            continue;

        status = vgorDoc(VgorRun_Out(), length, doc, &fault);

        if (status == DC_ERR_INVALID)
        {
            VgorCheck_SayFault(path, &fault);
            *doc = 0;
            return DC_OK;
        }

        if (status != DC_OK)
            *doc = 0;

        return status;
    }

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, "vgor: ");
    U_sstream_put_strn(&line.ss, name.text, name.length);
    U_sstream_put_str(&line.ss, " is in no root, its instances not drawn");
    VgorSay_End(&line);
    return DC_OK;
}

/* Each file an instance of doc names that is no library name, said once: it is not drawn. */
static void vgorSayNoNames(const GrphDoc *doc)
{
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    VgorLine line;
    DcStr file;
    uint32_t i;
    uint32_t j;
    int said;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        file = doc->texts[instances[i].file];
        said = 0;

        for (j = 0; j < i && !said; j++)
            said = DcStr_Equal(doc->texts[instances[j].file], file);

        if (file.length == 0 || Library_IsName(file) || said)
            continue;

        VgorSay_Begin(&line);
        U_sstream_put_str(&line.ss, "vgor: ");
        U_sstream_put_strn(&line.ss, file.text, file.length);
        U_sstream_put_str(&line.ss, " is no library name, of two parts of a-z, 0-9 and -; its instances not drawn");
        VgorSay_End(&line);
    }
}

/* Every file the drawing's instances name, and theirs, held by name; past the library's
   most, the rest left undrawn, said so. DC_ERR_NO_SPACE when the run's memory cannot hold
   them. */
static DcStatus vgorLibrary(VgorRendering *r, const GrphDoc *doc)
{
    const GrphDoc *found;
    DcStr name;
    uint32_t next = 0;
    DcStatus status = DC_OK;
    int isFull = 0;

    Library_Init(&r->library);

    while (doc && status == DC_OK)
    {
        vgorSayNoNames(doc);

        while (status == DC_OK && !isFull && Library_Missing(&r->library, doc, &name))
        {
            if (r->library.count == LIBRARY_DOCS_MAX)
            {
                VgorSay_Text("vgor: a drawing names more than 32 files; the rest are not drawn");
                isFull = 1;
                break;
            }

            status = vgorFind(r, name, &found);

            if (status == DC_OK)
                status = Library_Add(&r->library, name, found);
        }

        doc = 0;

        while (!doc && next < r->library.count)
        {
            doc = r->library.entries[next].doc;
            next++;
        }
    }

    return status;
}

static DcStatus vgorPictureSink(void *context, const uint8_t *octets, uint32_t length)
{
    VgorRendering *r = context;

    return Pl_FileWrite(&r->picture, octets, length);
}

/* The canvas as an RGB PNG at the picture's path, written beside it and moved there. */
static DcStatus vgorWrite(VgorRendering *r, const RasterCanvas *canvas)
{
    char temporary[PL_PATH_MAX];
    PngWriter writer;
    uint8_t *row;
    uint32_t y;
    uint32_t x;
    U_SStream ss;
    DcStatus status;

    U_sstream_init(&ss, temporary, sizeof(temporary));
    U_sstream_put_str(&ss, r->out);
    U_sstream_put_str(&ss, ".part");
    row = Arena_Alloc(VgorRun_Arena(), canvas->width * 3u, 1);

    if (ss.status != U_SSTREAM_OK || !row)
        return DC_ERR_NO_SPACE;

    (void)Pl_FileRemove(temporary);
    status = Pl_FileCreate(&r->picture, temporary);

    if (status != DC_OK)
        return status;

    status = Png_Begin(&writer, canvas->width, canvas->height, 0, VgorRun_Arena(), vgorPictureSink, r);

    for (y = 0; y < canvas->height && status == DC_OK; y++)
    {
        for (x = 0; x < canvas->width; x++)
            Dc_memcpy(&row[x * 3u], &canvas->pixels[(y * canvas->width + x) * 4u], 3);

        status = Png_Row(&writer, row);
    }

    if (status == DC_OK)
        status = Png_End(&writer);

    if (status == DC_OK)
        status = Pl_FileSync(&r->picture);

    Pl_FileClose(&r->picture);

    if (status == DC_OK)
        status = Pl_FileRename(temporary, r->out);

    if (status != DC_OK)
        (void)Pl_FileRemove(temporary);

    return status;
}

/* Each input given that set no input of a symbol drawn, and an instance's symbol its file
   has none of: neither changes the picture, which a reader would not see. */
static void vgorSayLeftOut(const VgorRendering *r, const PoseOps *ops)
{
    VgorLine line;
    uint32_t i;

    for (i = 0; i < r->givenCount; i++)
    {
        if (!r->used[i])
            vgorSayAbout("vgor: an input given set no input of a symbol drawn: ", r->givenText[i]);
    }

    if (ops->missingSymbol.length == 0)
        return;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, "vgor: ");
    U_sstream_put_strn(&line.ss, ops->missingFile.text, ops->missingFile.length);
    U_sstream_put_str(&line.ss, " has no symbol named ");
    U_sstream_put_strn(&line.ss, ops->missingSymbol.text, ops->missingSymbol.length);
    U_sstream_put_str(&line.ss, "; its instances not drawn");
    VgorSay_End(&line);
}

static int vgorPaint(VgorRendering *r, const GrphDoc *doc, const GrphSymbol *symbol)
{
    const PaintTheme *theme = Paint_Theme(r->dark);
    PoseRequest request;
    PoseOps ops;
    RasterCanvas canvas;
    double ground[4];
    double box[4];
    double view[6];
    DcStatus status;

    Dc_memset(&request, 0, sizeof(request));
    request.doc = doc;
    request.symbol = symbol;
    request.library = &r->library;
    request.given = r->given;
    request.givenCount = r->givenCount;
    request.used = r->used;
    request.time = r->time;

    if (Raster_CanvasInit(&canvas, r->width, r->height, VgorRun_Arena()) != DC_OK ||
        Pose_Make(&request, VgorRun_Arena(), &ops) != DC_OK)
    {
        VgorSay_Text("vgor: the drawing is past the run's memory");
        return VGOR_EXIT_REFUSED;
    }

    if (ops.tooDeep)
        VgorSay_Text("vgor: groups and instances nested deeper than 64 are not drawn");

    if (ops.tooMany)
        VgorSay_Text("vgor: the drawing walked a million members; the rest are not drawn");

    vgorSayLeftOut(r, &ops);

    Paint_Ground(theme, ground);
    Raster_Clear(&canvas, ground);

    if (Paint_Bounds(&ops, box))
    {
        Paint_Fit(box, r->width, r->height, VGOR_MARGIN, view);

        if (Paint_Ops(&canvas, &ops, view, theme, VgorRun_Arena()) != DC_OK)
        {
            VgorSay_Text("vgor: the picture is past the run's memory");
            return VGOR_EXIT_REFUSED;
        }
    }

    status = vgorWrite(r, &canvas);

    if (status == DC_ERR_NO_SPACE)
    {
        VgorSay_Text("vgor: the picture is past the run's memory");
        return VGOR_EXIT_REFUSED;
    }

    if (status != DC_OK)
    {
        vgorSayAbout("vgor: the picture is not written: ", r->out);
        return VGOR_EXIT_WRONG;
    }

    return VGOR_EXIT_DONE;
}

static void vgorSayNoSymbol(const VgorRendering *r)
{
    VgorLine line;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, "vgor: ");
    U_sstream_put_str(&line.ss, r->file);
    U_sstream_put_str(&line.ss, " has no symbol named ");
    U_sstream_put_strn(&line.ss, r->symbol.text, r->symbol.length);
    VgorSay_End(&line);
}

int VgorRender_Run(int argc, const char *const *argv)
{
    VgorRendering *r = Arena_Alloc(VgorRun_Arena(), sizeof(VgorRendering), sizeof(double));
    const GrphSymbol *symbol;
    const uint8_t *octets;
    const GrphDoc *doc;
    GrphFaultAt fault;
    uint32_t length;
    DcStatus status;

    if (!r)
        return VGOR_EXIT_WRONG;

    Dc_memset(r, 0, sizeof(*r));

    if (vgorOptions(r, argc, argv) != DC_OK)
    {
        VgorSay_Text("usage: vgor render <file> <picture.png> [--symbol <name>] [--input [<chain>:]<name>=<value>]... "
                     "[--time <ms>] [--size <w>x<h>] [--dark] [--root <dir>]...");
        return VGOR_EXIT_WRONG;
    }

    status = VgorFile_Read(r->file, &octets, &length);

    if (status == DC_ERR_NO_SPACE)
        return VGOR_EXIT_REFUSED;

    if (status != DC_OK)
        return VGOR_EXIT_WRONG;

    status = vgorDoc(octets, length, &doc, &fault);

    if (status == DC_ERR_INVALID)
        VgorCheck_SayFault(r->file, &fault);
    else if (status != DC_OK)
        VgorSay_Text("vgor: the file is past the run's memory");

    if (status != DC_OK)
        return VGOR_EXIT_REFUSED;

    if (Pose_Root(doc, r->symbol, &symbol) != DC_OK)
    {
        vgorSayNoSymbol(r);
        return VGOR_EXIT_WRONG;
    }

    if (vgorLibrary(r, doc) != DC_OK)
    {
        VgorSay_Text("vgor: the files the drawing names are past the run's memory");
        return VGOR_EXIT_REFUSED;
    }

    return vgorPaint(r, doc, symbol);
}
