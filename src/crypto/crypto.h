/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CRYPTO_H
#define CRYPTO_H

/* scrypt (RFC 7914) on the OpenSSL that Openssl_Init opened (openssl.h), and a password's hash
   as deCONZ v2's CRYPTO_ScryptPassword writes it, so that a hash made by either checks in the
   other: "$scrypt$N=<n>$r=<r>$p=<p>$<salt>$<key>", the key CRYPTO_SCRYPT_KEY_OCTETS octets in
   base64url without padding. Neither a password nor a key is logged here. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

#define CRYPTO_SCRYPT_KEY_OCTETS 64u
#define CRYPTO_SCRYPT_SALT_OCTETS_MAX 32u   /* a salt drawn by Crypto_ScryptHashRandomSalt */
#define CRYPTO_SCRYPT_TEXT_MAX 256u         /* Crypto_ScryptVerify refuses a hash this long or longer */

/* scrypt of cost n, block size r and parallelism p into out: DC_ERR_UNSUPPORTED before
   Openssl_Init opened an OpenSSL, or of one without EVP_PBE_scrypt, DC_ERR_INVALID when it refused
   the parameters. It takes 128 * r * n octets of OpenSSL's heap while it runs. */
DcStatus Crypto_Scrypt(DcStr password, DcStr salt, uint32_t n, uint32_t r, uint32_t p, uint8_t *out, uint32_t length);

/* The hash text of password with salt's text and the parameters, into out: its length, 0 when it
   does not fit, password or salt is empty, or no key was made. */
uint32_t Crypto_ScryptHash(DcStr password, DcStr salt, uint32_t n, uint32_t r, uint32_t p, char *out, uint32_t cap);

/* Crypto_ScryptHash with a salt of saltOctets random octets (Pl_Entropy), written in base64url; 0
   also when saltOctets is 0 or over CRYPTO_SCRYPT_SALT_OCTETS_MAX, or no random octets were given. */
uint32_t Crypto_ScryptHashRandomSalt(DcStr password, uint32_t saltOctets, uint32_t n, uint32_t r, uint32_t p, char *out,
                              uint32_t cap);

/* 1 when password, hashed with the parameters and salt hash carries, gives hash, as deCONZ v2's
   CRYPTO_ScryptVerify reads them (CRYPTO_ParsePhcScryptParameters); 0 for a hash it cannot read. */
int Crypto_ScryptVerify(DcStr hash, DcStr password);

#endif /* CRYPTO_H */
