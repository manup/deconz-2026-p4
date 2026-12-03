/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* grph's tables: each chunk's fields bound to its record's members in their order, its
   sizes their sum, its runs' fields named as runs; every reference the check follows a
   field that names an object; and every table of the format's page, which grph.js writes,
   found in grph's and no more. */

#include "check.h"
#include "dc_mem.h"
#include "grph.h"
#include "grph_inner.h"
#include "u_sstream_ex.h"

#define TEST_PAGE_MAX (256u * 1024u)
#define TEST_WORD_MAX 128

static char s_page[TEST_PAGE_MAX];
static DcStr s_pageText;

static const char *const s_typeNames[] = { "u8", "u16", "i16", "u32", "i32", "u32, a text" };

/* A run's field: a u32 named as the first run's or the second's. */
static int testIsRunField(GrphField field, uint32_t run, const char *first, const char *second)
{
    const char *name = first;

    if (run == 1)
        name = second;

    return field.type == GRPH_TYPE_U32 && field.name && Dc_streq(field.name, name);
}

static void testReferences(void)
{
    const GrphReference *references;
    uint32_t count;
    uint32_t field;
    uint32_t i;
    int isField = 1;

    references = GrphCheck_References(&count);

    for (i = 0; i < count; i++)
    {
        field = GrphSpec_FieldIndex(references[i].chunk, references[i].field);
        isField = isField && field != GRPH_FIELD_NONE &&
                  Grph_ChunkSpec(references[i].chunk)->fields[field].type == GRPH_TYPE_U32;
    }

    CHECK(count > 0 && isField, "every reference the check follows a u32 field of its chunk");
}

static void testBindings(void)
{
    const GrphChunkSpec *spec;
    GrphMember members[GRPH_FIELDS_MAX + 1];
    uint8_t record[GRPH_STRUCT_MAX];
    uint8_t *last;
    uint32_t sum;
    uint32_t chunk;
    uint32_t f;
    uint32_t r;
    int isBound;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        spec = Grph_ChunkSpec((GrphChunk)chunk);
        isBound = spec->fieldCount <= GRPH_FIELDS_MAX && spec->structSize <= GRPH_STRUCT_MAX;
        Dc_memset(members, 0xA5, sizeof(members));
        GrphSpec_Bind((GrphChunk)chunk, record, members);
        sum = 0;
        last = 0;

        for (f = 0; f < spec->fieldCount; f++)
        {
            sum += Grph_TypeSize(spec->fields[f].type);

            if (spec->fields[f].name)
                isBound = isBound && members[f].size == Grph_TypeSize(spec->fields[f].type) &&
                          (uint8_t *)members[f].at > last && (uint8_t *)members[f].at < record + spec->structSize;
            else
                isBound = isBound && members[f].size == 0 && members[f].at == 0;

            if (spec->fields[f].name)
                last = members[f].at;
        }

        isBound = isBound && members[spec->fieldCount].size == 0xA5A5A5A5u;

        for (r = 0; r < spec->runCount; r++)
            isBound = isBound && spec->runs[r].chunk > chunk &&
                      testIsRunField(spec->fields[spec->runs[r].firstField], r, "first", "firstTransition") &&
                      testIsRunField(spec->fields[spec->runs[r].countField], r, "count", "transitionCount");

        CHECK(isBound, Grph_ChunkSpec((GrphChunk)chunk)->tag);
        CHECK(sum == spec->recordSize, "a record's size is the sum of its fields'");
    }
}

/* The page's part between <!-- grph:name --> and its end. */
static DcStr testPart(const char *name)
{
    char marker[TEST_WORD_MAX];
    U_SStream ss;
    DcStr rest = s_pageText;
    DcStr line;
    DcStr part;
    int isIn = 0;

    U_sstream_init(&ss, marker, sizeof(marker));
    U_sstream_put_str(&ss, "<!-- grph:");
    U_sstream_put_str(&ss, name);
    U_sstream_put_str(&ss, " -->");
    part = DcStr_Make(0, 0);

    while (DcStr_Split(&rest, '\n', &line))
    {
        if (!isIn && DcStr_Equal(line, DcStr_Make(marker, U_sstream_pos(&ss))))
        {
            isIn = 1;
            part.text = rest.text;
            continue;
        }

        if (isIn && DcStr_StartsWith(line, DC_STR("<!-- /grph:")))
        {
            part.length = (uint32_t)(line.text - part.text);
            return part;
        }
    }

    return DcStr_Make(0, 0);
}

/* A table row's cells, the bars and the spaces around each cell dropped. */
static uint32_t testCells(DcStr line, DcStr *cells, uint32_t max)
{
    DcStr rest;
    DcStr cell;
    uint32_t count = 0;

    if (!DcStr_StartsWith(line, DC_STR("| ")))
        return 0;

    rest = DcStr_Make(line.text + 1, line.length - 1);

    while (count < max && DcStr_Split(&rest, '|', &cell))
    {
        cell = DcStr_Trimmed(cell);

        if (rest.text == 0 && cell.length == 0)
            break;

        cells[count] = cell;
        count++;
    }

    return count;
}

static int testIsNumber(DcStr cell)
{
    return cell.length > 0 && cell.text[0] >= '0' && cell.text[0] <= '9';
}

static uint32_t testNumber(DcStr cell)
{
    uint32_t value = 0;
    uint32_t i;

    for (i = 0; i < cell.length && cell.text[i] >= '0' && cell.text[i] <= '9'; i++)
        value = value * 10 + (uint32_t)(cell.text[i] - '0');

    return value;
}

/* A cell `name`, as the name between its backquotes. */
static DcStr testCode(DcStr cell)
{
    if (cell.length < 2 || cell.text[0] != '`' || cell.text[cell.length - 1] != '`')
        return DcStr_Make(0, 0);

    return DcStr_Make(cell.text + 1, cell.length - 2);
}

static void testChunkTables(void)
{
    const GrphChunkSpec *spec;
    DcStr part;
    DcStr rest;
    DcStr line;
    DcStr cells[4];
    uint32_t chunk;
    uint32_t row;
    uint32_t offset;
    int isSame;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        spec = Grph_ChunkSpec((GrphChunk)chunk);
        part = testPart(spec->tag);
        rest = part;
        row = 0;
        offset = 0;
        isSame = part.length > 0;

        while (isSame && DcStr_Split(&rest, '\n', &line))
        {
            if (testCells(line, cells, 4) != 3 || !testIsNumber(cells[0]))
                continue;

            isSame = row < spec->fieldCount && testNumber(cells[0]) == offset &&
                     DcStr_EqualText(cells[2], s_typeNames[spec->fields[row].type]);

            if (isSame && spec->fields[row].name)
                isSame = DcStr_EqualText(testCode(cells[1]), spec->fields[row].name);
            else if (isSame)
                isSame = DcStr_StartsWith(cells[1], DC_STR("*reserved"));

            offset += Grph_TypeSize(spec->fields[row].type);
            row++;
        }

        CHECK(isSame && row == spec->fieldCount, spec->tag);
    }
}

static const GrphEnum *testEnumOf(GrphChunk chunk, DcStr field)
{
    const GrphEnum *enums;
    uint32_t count;
    uint32_t i;

    enums = Grph_Enums(&count);

    for (i = 0; i < count; i++)
    {
        if (enums[i].chunk == chunk && DcStr_EqualText(field, enums[i].field))
            return &enums[i];
    }

    return 0;
}

/* "`TAG` `field`": the chunk and the field. */
static GrphChunk testChunkField(DcStr cell, DcStr *field)
{
    DcStr rest = cell;
    DcStr tag;
    uint32_t chunk;

    if (!DcStr_Split(&rest, ' ', &tag) || rest.text == 0)
        return GRPH_CHUNK_COUNT;

    *field = testCode(rest);

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        if (DcStr_EqualText(testCode(tag), Grph_ChunkSpec((GrphChunk)chunk)->tag))
            return (GrphChunk)chunk;
    }

    return GRPH_CHUNK_COUNT;
}

/* A cell's first two words: "`SEGS` `flags`" of "`SEGS` `flags` of an arc". */
static DcStr testFirstTwo(DcStr cell)
{
    DcStr rest = cell;
    DcStr word;

    if (!DcStr_Split(&rest, ' ', &word) || !DcStr_Split(&rest, ' ', &word))
        return cell;

    return DcStr_Make(cell.text, (uint32_t)(word.text + word.length - cell.text));
}

/* "0 `none`, 1 `solid`, …" held to an enumeration's names. */
static int testValues(DcStr cell, const GrphEnum *grphEnum)
{
    DcStr rest = cell;
    DcStr item;
    DcStr number;
    uint32_t value;
    uint32_t named = 0;
    uint32_t i;

    while (DcStr_Split(&rest, ',', &item))
    {
        item = DcStr_Trimmed(item);

        if (!DcStr_Split(&item, ' ', &number) || item.text == 0)
            return 0;

        value = testNumber(number);

        if (value >= grphEnum->count || !grphEnum->names[value] ||
            !DcStr_EqualText(testCode(item), grphEnum->names[value]))
            return 0;

        named++;
    }

    for (i = 0; i < grphEnum->count; i++)
    {
        if (grphEnum->names[i])
            named--;
    }

    return named == 0;
}

static void testEnumTable(void)
{
    DcStr rest = testPart("enums");
    DcStr line;
    DcStr cells[3];
    DcStr field;
    const GrphEnum *grphEnum;
    GrphChunk chunk;
    uint32_t rows = 0;
    uint32_t count;
    int isSame = rest.length > 0;

    while (isSame && DcStr_Split(&rest, '\n', &line))
    {
        if (testCells(line, cells, 3) != 2 || cells[0].length == 0 || cells[0].text[0] != '`')
            continue;

        chunk = testChunkField(cells[0], &field);
        grphEnum = 0;

        if (chunk != GRPH_CHUNK_COUNT)
            grphEnum = testEnumOf(chunk, field);

        isSame = grphEnum && testValues(cells[1], grphEnum);
        rows++;
    }

    (void)Grph_Enums(&count);
    CHECK(isSame && rows == count, "every enumeration of the page, each value named alike, and no more");
}

static void testFlagTable(void)
{
    DcStr rest = testPart("flags");
    DcStr line;
    DcStr cells[4];
    DcStr field;
    const GrphFlag *flags;
    GrphChunk chunk;
    uint32_t count;
    uint32_t rows = 0;
    int isSame = rest.length > 0;

    flags = Grph_Flags(&count);

    while (isSame && DcStr_Split(&rest, '\n', &line))
    {
        if (testCells(line, cells, 4) != 3 || !testIsNumber(cells[1]))
            continue;

        chunk = testChunkField(testFirstTwo(cells[0]), &field);
        isSame = rows < count && testNumber(cells[1]) == flags[rows].bit && chunk == flags[rows].chunk &&
                 DcStr_EqualText(field, flags[rows].field);
        rows++;
    }

    CHECK(isSame && rows == count, "every flag of the page, its chunk, field and bit, and no more");
}

/* The page's words for the kinds a property may be of: "a path, a group or an instance". */
static void testPutKinds(U_SStream *ss, uint32_t kinds)
{
    static const char *const words[GRPH_KIND_COUNT] = {
        "a point", "a style", "a text style", "a path", "a group", "a label", "a symbol", "an input",
        "an instance", "an event", "a timeline", "a machine", "a state"
    };
    uint32_t left = 0;
    uint32_t kind;

    for (kind = 0; kind < GRPH_KIND_COUNT; kind++)
    {
        if (kinds & GRPH_KIND_BIT(kind))
            left++;
    }

    for (kind = 0; kind < GRPH_KIND_COUNT; kind++)
    {
        if ((kinds & GRPH_KIND_BIT(kind)) == 0)
            continue;

        U_sstream_put_str(ss, words[kind]);
        left--;

        if (left > 1)
            U_sstream_put_str(ss, ", ");
        else if (left == 1)
            U_sstream_put_str(ss, " or ");
    }
}

static void testPropertyTable(void)
{
    DcStr rest = testPart("properties");
    DcStr line;
    DcStr cells[5];
    char words[TEST_WORD_MAX];
    U_SStream ss;
    const GrphProperty *properties;
    uint32_t count;
    uint32_t rows = 0;
    int isSame = rest.length > 0;

    properties = Grph_Properties(&count);

    while (isSame && DcStr_Split(&rest, '\n', &line))
    {
        if (testCells(line, cells, 5) != 4 || !testIsNumber(cells[0]))
            continue;

        isSame = rows < count;

        if (isSame)
        {
            U_sstream_init(&ss, words, sizeof(words));
            testPutKinds(&ss, properties[rows].kinds);
            isSame = testNumber(cells[0]) == properties[rows].code &&
                     DcStr_EqualText(testCode(cells[1]), properties[rows].name) &&
                     DcStr_Equal(cells[2], DcStr_Make(words, U_sstream_pos(&ss)));
        }

        rows++;
    }

    CHECK(isSame && rows == count, "every property of the page, its code, name and kinds, and no more");
}

int main(void)
{
    uint32_t length = 0;

    testBindings();
    testReferences();
    CHECK(Check_ReadFile("docs/formats/graphics.md", (uint8_t *)s_page, TEST_PAGE_MAX, &length),
          "the format's page read");
    s_pageText = DcStr_Make(s_page, length);
    testChunkTables();
    testEnumTable();
    testFlagTable();
    testPropertyTable();
    return Check_Finish("vgor.grph_spec");
}
