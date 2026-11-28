/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_sstream_ex.h"
#include "rest_id.h"

uint16_t RestId_Parse(DcStr text)
{
    uint32_t id = 0;
    uint32_t i;

    if (text.length == 0 || text.length > 5 || text.text[0] == '0')
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9')
            return 0;

        id = id * 10 + (uint32_t)(text.text[i] - '0');
    }

    if (id > 0xffff)
        return 0;

    return (uint16_t)id;
}

DcStr RestId_Text(uint16_t id, char out[REST_ID_TEXT_MAX])
{
    U_SStream ss;

    U_sstream_init(&ss, out, REST_ID_TEXT_MAX);
    U_sstream_put_ulonglong(&ss, id);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

/* 1 when a's text comes before b's */
static int restIdBefore(uint16_t a, uint16_t b)
{
    char ta[REST_ID_TEXT_MAX];
    char tb[REST_ID_TEXT_MAX];

    return DcStr_Compare(RestId_Text(a, ta), RestId_Text(b, tb)) < 0;
}

void RestId_Sort(uint16_t *ids, uint32_t count)
{
    uint16_t swap;
    uint32_t i;
    uint32_t j;

    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && restIdBefore(ids[j], ids[j - 1]); j--)
        {
            swap = ids[j];
            ids[j] = ids[j - 1];
            ids[j - 1] = swap;
        }
    }
}
