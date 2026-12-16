/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_base64_ex.h"

unsigned U_base64url_encode_no_padding(const void *in, unsigned inlen, char *out, unsigned outlen)
{
    unsigned written = inlen / 3u * 4u;

    if (U_base64_encode(in, inlen, (unsigned char *)out, outlen, U_B64_FLAG_URL_ENC | U_B64_FLAG_NO_EQUALS) != 1)
        return 0;

    if (inlen % 3u != 0)
        written += inlen % 3u + 1u;

    return written;
}
