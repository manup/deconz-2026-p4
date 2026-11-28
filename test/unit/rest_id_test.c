/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_id: legacy's REST ids read from a path's text, written, and ordered by their
   text as a QMap orders legacy's keys. */

#include "harness.h"
#include "rest_id.h"

int main(void)
{
    uint16_t ids[] = { 2, 10, 65535, 1, 100, 3 };
    char text[REST_ID_TEXT_MAX];

    CHECK(RestId_Parse(DC_STR("7")) == 7 && RestId_Parse(DC_STR("65535")) == 65535, "an id's text read");
    CHECK(RestId_Parse(DC_STR("")) == 0 && RestId_Parse(DC_STR("07")) == 0 && RestId_Parse(DC_STR("0")) == 0 &&
              RestId_Parse(DC_STR("65536")) == 0 && RestId_Parse(DC_STR("123456")) == 0 &&
              RestId_Parse(DC_STR("1a")) == 0,
          "none, a leading zero, 0, beyond 65535 or a letter: 0");
    CHECK(DcStr_EqualText(RestId_Text(65535, text), "65535") && DcStr_EqualText(RestId_Text(3, text), "3"),
          "an id's text written");
    RestId_Sort(ids, 6);
    CHECK(ids[0] == 1 && ids[1] == 10 && ids[2] == 100 && ids[3] == 2 && ids[4] == 3 && ids[5] == 65535,
          "ordered by their text: 1, 10, 100, 2, 3, 65535");
    return Harness_Finish("unit.rest_id");
}
