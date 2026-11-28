/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_ID_H
#define REST_ID_H

/* Legacy's REST ids, /lights/<id>, /groups/<id> and their like, as text: read from a path,
   written, and ordered as a QMap orders legacy's keys, by their text. Pure. */

#include <stdint.h>
#include "dc_str.h"

#define REST_ID_TEXT_MAX 6              /* an id's decimal text, 65535 at most */

/* The decimal text of an id, 1 to 65535, with no leading zero, as legacy's ids are compared
   as text; 0 for any other. */
uint16_t RestId_Parse(DcStr text);

/* id's decimal text, in out. */
DcStr RestId_Text(uint16_t id, char out[REST_ID_TEXT_MAX]);

/* ids in the order of their texts, 10 before 2. */
void RestId_Sort(uint16_t *ids, uint32_t count);

#endif /* REST_ID_H */
