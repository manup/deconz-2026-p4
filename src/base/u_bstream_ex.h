/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef U_BSTREAM_EX_H
#define U_BSTREAM_EX_H

/* Additions to u_bstream (vendor/u_bstream) this tree needs, in the library's own
   conventions: U_ names, unsigned long sizes; the library itself is not edited. */

#include "u_bstream.h"

/* A stream over octets the caller may not write, as a received frame: U_bstream_init
   takes no const pointer. Only the get functions are used on it. */
void U_bstream_init_read(U_BStream *bs, const void *data, unsigned long size);

#endif /* U_BSTREAM_EX_H */
