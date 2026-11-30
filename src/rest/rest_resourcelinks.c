/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_id.h"
#include "rest_resourcelinks.h"

void RestResourceLinks_Write(const ModelResourceLinks *links, const ModelResourceLink *link, JsonWrite *out)
{
    JsonWrite_Raw(out, ModelResourceLinks_Text(links, link));
}

void RestResourceLinks_List(const ModelResourceLinks *links, JsonWrite *out)
{
    static uint16_t ids[MODEL_RESOURCELINKS_MAX];
    char text[REST_ID_TEXT_MAX];
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < MODEL_RESOURCELINKS_MAX; i++)
    {
        if (ModelResourceLinks_Find(links, links->entries[i].id))
        {
            ids[count] = links->entries[i].id;
            count++;
        }
    }

    RestId_Sort(ids, count);
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, RestId_Text(ids[i], text));
        RestResourceLinks_Write(links, ModelResourceLinks_Find(links, ids[i]), out);
    }

    JsonWrite_ObjectEnd(out);
}
