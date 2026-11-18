/*
* Copyright (c) 2026 Manuel Pietschmann.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_base64.h"

static const char *b64_encode = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                "abcdefghijklmnopqrstuvwxyz"
                                "0123456789"
                                "+/";

static const char *b64_encode_url = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                "abcdefghijklmnopqrstuvwxyz"
                                "0123456789"
                                "-_";

#if 0
#include <stdio.h>
void generate_b64_decode(void)
{
    for (unsigned i = 0; i < 256; i++)
    {
        if (i && i % 16 == 0)
            printf("\n");

        if      (i >= 'A' && i <= 'Z') printf("%3u", i - 'A');
        else if (i >= 'a' && i <= 'z') printf("%3u", i - 'a' + 26u);
        else if (i >= '0' && i <= '9') printf("%3u", i - '0' + 26u + 26u);
        else if (i == '+' || i == '-') printf(" 62");
        else if (i == '/' || i == '_') printf(" 63");
        else printf("%3u", 64u);

        if (i != 255)
            printf(",");

    }
}
#endif

#define b64_data(x) (b64_decode[(x & 0xff)])

static const unsigned char b64_decode[256] = {
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 62, 64, 62, 64, 63,
52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 64, 64, 64, 64, 64, 64,
64,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14,
15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 64, 64, 64, 64, 63,
64, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40,
41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64,
64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64, 64
};

/* Returns number of bytes written in out on success,
   or 0 on error, leaving no decoded byte in out.

   'in' can optionally be '=' padded.
*/
int U_base64_decode(const char *in, unsigned inlen, void *out_, unsigned outlen)
{
    unsigned o; /* shift register */
    unsigned err;
    unsigned tmp;
    unsigned needed;
    int result;
    unsigned char *out;

    if (in == 0 || out_ == 0)
        return 0;

    out = out_;
    o = 0;
    if (outlen)
        *out = '\0';
    err = 0;
    result = 0;

    while (inlen && in[inlen - 1] == '=')
        inlen--;

    needed = (inlen / 4) * 3;
    if (inlen % 4 == 2) needed += 1;
    else if (inlen % 4 == 3) needed += 2;

    if (outlen <= needed) /* also ensured '\0' terminator */
        return 0;

    for (;4 <= inlen; inlen -= 4)
    {
        tmp = b64_data(*in++);
        o = tmp & 0x3F;
        o <<= 6;
        err += tmp >> 6;

        tmp = b64_data(*in++);
        o += tmp & 0x3F;
        o <<= 6;
        err += tmp >> 6;

        tmp = b64_data(*in++);
        o += tmp & 0x3F;
        o <<= 6;
        err += tmp >> 6;

        tmp = b64_data(*in++);
        o += tmp & 0x3F;
        err += tmp >> 6;

        *out++ = (o >> 16) & 0xFF;
        *out++ = (o >> 8) & 0xFF;
        *out++ = o & 0xFF;

        result += 3;
    }

    if (inlen == 3)
    {
        tmp = b64_data(*in++);
        o = tmp & 0x3F;
        o <<= 6;
        err += tmp >> 6;

        tmp = b64_data(*in++);
        o += tmp & 0x3F;
        o <<= 6;
        err += tmp >> 6;

        tmp = b64_data(*in++);
        o += tmp & 0x3F;
        o >>= 2;
        err += tmp >> 6;

        *out++ = (o >> 8) & 0xFF;
        *out++ = o & 0xFF;

        result += 2;
    }
    else if (inlen == 2)
    {
        tmp = b64_data(*in++);
        o = tmp & 0x3F;
        o <<= 6;
        err += tmp >> 6;

        tmp = b64_data(*in++);
        o += tmp & 0x3F;
        o >>= 4;
        err += tmp >> 6;

        *out++ = o & 0xFF;
        result += 1;
    }
    else if (inlen == 1)
    {
        err++; /* invalid input */
    }

    *out = '\0';

    if (err) /* clear what was written, no partial output */
    {
        for (out = out_; result >= 0; result--)
            *out++ = '\0';
        return 0;
    }

    return result;
}

int U_base64_encode(const void *in_, unsigned inlen, unsigned char *out, unsigned outlen, int flags)
{
    unsigned count;
    unsigned bbb; /* shift register */
    const unsigned char *in = in_;
    const char *enc;

    if (in == 0 || out == 0)
        return 0;

    /* (UINT_MAX - 5) / 4 * 3 - prevents overflow in count calculation */
    if (inlen > ((4294967295 - 5) / 4 * 3))
        return 0;

    enc = (flags & U_B64_FLAG_URL_ENC) ? b64_encode_url : b64_encode;

    count = (inlen / 3) * 4;
    count += 1; /* '\0' terminator  */
    if (inlen % 3)
        count += 4;

    if (outlen < count)
        return 0;

    for (; inlen >= 3; inlen -= 3)
    {
        bbb = *in++;
        bbb <<= 8;
        bbb += *in++;
        bbb <<= 8;
        bbb += *in++;

        *out++ = enc[(bbb >> 18) & 0x3F];
        *out++ = enc[(bbb >> 12) & 0x3F];
        *out++ = enc[(bbb >> 6) & 0x3F];
        *out++ = enc[(bbb) & 0x3F];
    }

    if (inlen == 2)
    {
        bbb = *in++;
        bbb <<= 8;
        bbb += *in;
        bbb <<= 2;

        *out++ = enc[(bbb >> 12) & 0x3F];
        *out++ = enc[(bbb >> 6) & 0x3F];
        *out++ = enc[(bbb) & 0x3F];
        if ((flags & U_B64_FLAG_NO_EQUALS) == 0)
            *out++ = '=';
    }
    else if (inlen == 1)
    {
        bbb = *in;
        bbb <<= 4;

        *out++ = enc[(bbb >> 6) & 0x3F];
        *out++ = enc[(bbb) & 0x3F];
        if ((flags & U_B64_FLAG_NO_EQUALS) == 0)
        {
            *out++ = '=';
            *out++ = '=';
        }
    }

    *out = '\0';

    return 1;
}
