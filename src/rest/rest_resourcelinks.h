/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_RESOURCELINKS_H
#define REST_RESOURCELINKS_H

/* /resourcelinks' objects as deCONZ v2's rest_resourcelinks.cpp writes them, from the model's
   links (model_resourcelink.h). Pure. */

#include "json_write.h"
#include "model_resourcelink.h"

/* GET /resourcelinks/<id>: the link's JSON as it is kept. */
void RestResourceLinks_Write(const ModelResourceLinks *links, const ModelResourceLink *link, JsonWrite *out);

/* GET /resourcelinks: each link by its id, a QMap's order of the ids' text; {} for none. */
void RestResourceLinks_List(const ModelResourceLinks *links, JsonWrite *out);

#endif /* REST_RESOURCELINKS_H */
