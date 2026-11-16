/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_bstream_ex.h"

void U_bstream_init_read(U_BStream *bs, const void *data, unsigned long size)
{
    U_bstream_init(bs, (void *)data, size);
}
