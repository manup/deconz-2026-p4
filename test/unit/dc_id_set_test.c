/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/base/dc_id_set: ids of 16 bits added, one at a time or all of another set, the first and
   the last among them; the lowest from 1 a set lacks. */

#include "harness.h"
#include "dc_id_set.h"

static DcIdSet s_set;
static DcIdSet s_other;

int main(void)
{
    uint32_t id;

    CHECK(!DcIdSet_Has(&s_set, 0) && !DcIdSet_Has(&s_set, 0xffff), "zeroed: empty");

    DcIdSet_Add(&s_set, 0);
    DcIdSet_Add(&s_set, 9);
    DcIdSet_Add(&s_set, 0xffff);
    CHECK(DcIdSet_Has(&s_set, 0) && DcIdSet_Has(&s_set, 9) && DcIdSet_Has(&s_set, 0xffff) &&
              !DcIdSet_Has(&s_set, 8) && !DcIdSet_Has(&s_set, 10) && !DcIdSet_Has(&s_set, 0xfffe),
          "the ids added, the first and the last too, their neighbours not");

    DcIdSet_Add(&s_other, 10);
    DcIdSet_AddAll(&s_set, &s_other);
    CHECK(DcIdSet_Has(&s_set, 9) && DcIdSet_Has(&s_set, 10) && !DcIdSet_Has(&s_other, 9),
          "another set's added: both held, the other left as it was");

    CHECK(DcIdSet_FirstFree(&s_other) == 1 && DcIdSet_FirstFree(&s_set) == 1, "the lowest lacking: 1, 0 not counted");
    DcIdSet_Add(&s_set, 1);
    DcIdSet_Add(&s_set, 2);
    CHECK(DcIdSet_FirstFree(&s_set) == 3, "past those held");

    for (id = 1; id <= 0xffff; id++)
        DcIdSet_Add(&s_set, (uint16_t)id);

    CHECK(DcIdSet_FirstFree(&s_set) == 0, "every one held: none");

    return Harness_Finish("unit.dc_id_set");
}
