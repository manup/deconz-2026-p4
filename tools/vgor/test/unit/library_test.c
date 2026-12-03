/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The library: a name of two parts of a-z, 0-9 and -, each held once; a name looked for and
   not found held as such; and the files a drawing names that are not held yet, in turn. */

#include "check.h"
#include "dc_mem.h"
#include "library.h"

static void testNames(void)
{
    CHECK(Library_IsName(DC_STR("light/bulb-e27")), "two parts");
    CHECK(Library_IsName(DC_STR("a/b")), "of one octet each");
    CHECK(!Library_IsName(DC_STR("light")), "not one part");
    CHECK(!Library_IsName(DC_STR("a/b/c")), "nor three");
    CHECK(!Library_IsName(DC_STR("/b")) && !Library_IsName(DC_STR("a/")), "nor an empty part");
    CHECK(!Library_IsName(DC_STR("Light/bulb")), "nor a capital");
    CHECK(!Library_IsName(DC_STR("light/bulb.grph")), "nor a dot");
    CHECK(!Library_IsName(DC_STR("../plan")), "nor a way up");
    CHECK(!Library_IsName(DC_STR("")), "nor nothing");
    CHECK(Library_IsName(DC_STR("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")), "64 octets");
    CHECK(!Library_IsName(DC_STR("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb")), "not 65");
}

static void testHeld(void)
{
    static Library library;
    GrphDoc a;
    GrphDoc b;
    char name[8];
    uint32_t i;

    Dc_memset(&a, 0, sizeof(a));
    Dc_memset(&b, 0, sizeof(b));
    Library_Init(&library);
    CHECK(Library_Add(&library, DC_STR("light/a"), &a) == DC_OK, "a held");
    CHECK(Library_Add(&library, DC_STR("light/gone"), 0) == DC_OK, "a file not found held");
    CHECK(Library_Add(&library, DC_STR("light/a"), &b) == DC_ERR_INVALID, "a name held once");
    CHECK(Library_Add(&library, DC_STR("light"), &b) == DC_ERR_INVALID, "no library name");
    CHECK(Library_Find(&library, DC_STR("light/a")) == &a, "found by name");
    CHECK(Library_Find(&library, DC_STR("light/gone")) == 0, "not found, as held");
    CHECK(Library_Find(&library, DC_STR("light/b")) == 0, "nor what is not held");

    Dc_memcpy(name, "mark/aa", 7);

    for (i = library.count; i < LIBRARY_DOCS_MAX; i++)
    {
        name[5] = (char)('a' + i / 26);
        name[6] = (char)('a' + i % 26);
        CHECK(Library_Add(&library, DcStr_Make(name, 7), &b) == DC_OK, "held up to the most");
    }

    CHECK(Library_Add(&library, DC_STR("mark/z0"), &b) == DC_ERR_NO_SPACE, "and no more");
}

static void testMissing(void)
{
    static Library library;
    DcStr texts[4];
    GrphInstance instances[3];
    GrphDoc doc;
    GrphDoc held;
    DcStr name;

    Dc_memset(&doc, 0, sizeof(doc));
    Dc_memset(&held, 0, sizeof(held));
    Dc_memset(instances, 0, sizeof(instances));
    texts[0] = DC_STR("");
    texts[1] = DC_STR("plan/ground");
    texts[2] = DC_STR("not a name");
    texts[3] = DC_STR("light/bulb");
    instances[0].file = 2;
    instances[1].file = 1;
    instances[2].file = 3;
    doc.texts = texts;
    doc.textCount = 4;
    doc.chunks[GRPH_INST].records = instances;
    doc.chunks[GRPH_INST].count = 3;

    Library_Init(&library);
    CHECK(Library_Missing(&library, &doc, &name) && DcStr_EqualText(name, "plan/ground"),
          "the first name, no name passed by");
    CHECK(Library_Add(&library, name, &held) == DC_OK, "held");
    CHECK(Library_Missing(&library, &doc, &name) && DcStr_EqualText(name, "light/bulb"), "then the next");
    CHECK(Library_Add(&library, name, 0) == DC_OK, "not found");
    CHECK(!Library_Missing(&library, &doc, &name), "and none is left");
}

int main(void)
{
    testNames();
    testHeld();
    testMissing();
    return Check_Finish("vgor.library");
}
