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

int U_base64_decode_text(const char *in, unsigned inlen, void *out, unsigned outlen)
{
    unsigned i;

    if (!in || !out || outlen == 0)
        return 0;

    for (i = 0; i < inlen; i++)
    {
        if ((unsigned char)in[i] > 0x7f)
            return 0;
    }

    return U_base64_decode(in, inlen, out, outlen);
}
