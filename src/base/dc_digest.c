/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_sstream_ex.h"
#include "dc_digest.h"
#include "dc_mem.h"

#define DC_FNV1A_32_PRIME 16777619u
#define DC_FNV1A_64_PRIME 0x100000001b3u

static uint32_t digestRotate(uint32_t value, uint32_t bits)
{
    return (value << bits) | (value >> (32u - bits));
}

/* FIPS 180-4 §6.1.2: one block of 64 octets into the state. */
static void sha1Block(DcSha1 *sha, const uint8_t *block)
{
    uint32_t w[80];
    uint32_t a = sha->state[0];
    uint32_t b = sha->state[1];
    uint32_t c = sha->state[2];
    uint32_t d = sha->state[3];
    uint32_t e = sha->state[4];
    uint32_t f;
    uint32_t k;
    uint32_t t;
    uint32_t i;

    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) | ((uint32_t)block[i * 4 + 2] << 8) |
               block[i * 4 + 3];

    for (i = 16; i < 80; i++)
        w[i] = digestRotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

    for (i = 0; i < 80; i++)
    {
        if (i < 20)
        {
            f = (b & c) | (~b & d);
            k = 0x5a827999u;
        }
        else if (i < 40)
        {
            f = b ^ c ^ d;
            k = 0x6ed9eba1u;
        }
        else if (i < 60)
        {
            f = (b & c) | (b & d) | (c & d);
            k = 0x8f1bbcdcu;
        }
        else
        {
            f = b ^ c ^ d;
            k = 0xca62c1d6u;
        }

        t = digestRotate(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = digestRotate(b, 30);
        b = a;
        a = t;
    }

    sha->state[0] += a;
    sha->state[1] += b;
    sha->state[2] += c;
    sha->state[3] += d;
    sha->state[4] += e;
}

void DcSha1_Init(DcSha1 *sha)
{
    sha->state[0] = 0x67452301u;
    sha->state[1] = 0xefcdab89u;
    sha->state[2] = 0x98badcfeu;
    sha->state[3] = 0x10325476u;
    sha->state[4] = 0xc3d2e1f0u;
    sha->length = 0;
}

void DcSha1_Update(DcSha1 *sha, const void *data, uint32_t length)
{
    const uint8_t *in = data;
    uint32_t held = (uint32_t)(sha->length % DC_SHA1_BLOCK);
    uint32_t take;

    sha->length += length;

    while (length > 0)
    {
        take = DC_SHA1_BLOCK - held;

        if (take > length)
            take = length;

        Dc_memcpy(sha->block + held, in, take);
        held += take;
        in += take;
        length -= take;

        if (held == DC_SHA1_BLOCK)
        {
            sha1Block(sha, sha->block);
            held = 0;
        }
    }
}

/* §5.1.1's padding: 0x80, zeros to 56 octets of the block, the length in bits. */
void DcSha1_Final(DcSha1 *sha, uint8_t digest[DC_SHA1_SIZE])
{
    static const uint8_t pad[DC_SHA1_BLOCK] = {0x80};
    uint64_t bits = sha->length * 8u;
    uint32_t held = (uint32_t)(sha->length % DC_SHA1_BLOCK);
    uint8_t tail[8];
    uint32_t i;

    if (held < 56)
        DcSha1_Update(sha, pad, 56 - held);
    else
        DcSha1_Update(sha, pad, DC_SHA1_BLOCK + 56 - held);

    for (i = 0; i < 8; i++)
        tail[i] = (uint8_t)(bits >> (56 - i * 8));

    DcSha1_Update(sha, tail, 8);

    for (i = 0; i < DC_SHA1_SIZE; i++)
        digest[i] = (uint8_t)(sha->state[i / 4] >> (24 - (i % 4) * 8));
}

uint32_t DcFnv1a_32(uint32_t hash, const void *data, uint32_t length)
{
    const uint8_t *octets = (const uint8_t *)data;
    uint32_t i;

    for (i = 0; i < length; i++)
    {
        hash ^= octets[i];
        hash *= DC_FNV1A_32_PRIME;
    }

    return hash;
}

uint64_t DcFnv1a_64(uint64_t hash, const void *data, uint32_t length)
{
    const uint8_t *octets = (const uint8_t *)data;
    uint32_t i;

    for (i = 0; i < length; i++)
    {
        hash ^= octets[i];
        hash *= DC_FNV1A_64_PRIME;
    }

    return hash;
}

/* FNV-1a's offset basis with its halves swapped, the second seed */
#define DC_FNV1A_64_SWAPPED 0x84222325cbf29ce4u

void DcFnv1a_Hex(const void *data, uint32_t length, char out[DC_FNV1A_HEX_LENGTH + 1])
{
    U_SStream ss;

    U_sstream_init(&ss, out, DC_FNV1A_HEX_LENGTH + 1);
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(DC_FNV1A_64_OFFSET, data, length), 16, 0);
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(DC_FNV1A_64_SWAPPED, data, length), 16, 0);
}
