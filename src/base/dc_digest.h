/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_DIGEST_H
#define DC_DIGEST_H

/* Message digests, pure and without TLS: SHA-1 (FIPS 180-4 §6.1) for the WebSocket
   handshake (RFC 6455 §4.2.2), which HTTP needs when no OpenSSL is found. The digests
   legacy's authorisation uses join it here as the REST API needs them. A digest is
   the caller's struct: Init, then Update with the octets in as many parts as they
   come, then Final, which writes the digest and leaves the struct to be made anew.
   FNV-1a (draft-eastlake-fnv) is a hash for tables and tags, never for security: it
   takes the hash so far, its offset basis to begin, and gives it back. */

#include <stdint.h>

#define DC_SHA1_SIZE 20
#define DC_SHA1_BLOCK 64

typedef struct DcSha1
{
    uint32_t state[5];
    uint64_t length;                /* octets taken so far */
    uint8_t block[DC_SHA1_BLOCK];   /* of them, those not yet in a whole block */
} DcSha1;

void DcSha1_Init(DcSha1 *sha);
void DcSha1_Update(DcSha1 *sha, const void *data, uint32_t length);
void DcSha1_Final(DcSha1 *sha, uint8_t digest[DC_SHA1_SIZE]);

#define DC_FNV1A_32_OFFSET 0x811c9dc5u
#define DC_FNV1A_64_OFFSET 0xcbf29ce484222325u

uint32_t DcFnv1a_32(uint32_t hash, const void *data, uint32_t length);
uint64_t DcFnv1a_64(uint64_t hash, const void *data, uint32_t length);

#define DC_FNV1A_HEX_LENGTH 32

/* Two FNV-1a 64 of data, from the offset basis and from it with its halves swapped, as 32 hex
   digits, terminated: an etag that changes whenever data does. */
void DcFnv1a_Hex(const void *data, uint32_t length, char out[DC_FNV1A_HEX_LENGTH + 1]);

#endif /* DC_DIGEST_H */
