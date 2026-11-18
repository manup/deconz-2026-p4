/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef U_BASE64_EX_H
#define U_BASE64_EX_H

/* Additions to u_base64 (vendor/u_base64) this tree needs, in the library's own
   conventions: U_ names, unsigned sizes, int results; the library itself is not edited. */

#include "u_base64.h"

/* The octets U_base64_encode writes for inlen octets, its terminator included. */
#define U_BASE64_ENCODED_SIZE(inlen) ((((inlen) + 2u) / 3u) * 4u + 1u)

#endif /* U_BASE64_EX_H */
