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
   conventions: U_ names, unsigned sizes, int results; the library itself is not edited.
   Text from outside is decoded only through U_base64_decode_text. */

#include "u_base64.h"

/* The octets U_base64_encode writes for inlen octets, its terminator included. */
#define U_BASE64_ENCODED_SIZE(inlen) ((((inlen) + 2u) / 3u) * 4u + 1u)

/* As U_base64_decode, for text that may hold any octet: 0 for an octet past 0x7f, which
   no Base64 text holds and the library's table of 255 entries does not reach for 0xff,
   and for an outlen of 0, where the library writes its terminator before it checks. */
int U_base64_decode_text(const char *in, unsigned inlen, void *out, unsigned outlen);

#endif /* U_BASE64_EX_H */
