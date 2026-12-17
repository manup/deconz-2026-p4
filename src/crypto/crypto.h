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

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

#define CRYPTO_SCRYPT_KEY_OCTETS 64u
#define CRYPTO_SCRYPT_SALT_OCTETS_MAX 32u
#define CRYPTO_SCRYPT_HASH_TEXT_MAX 256u

/* RFC 7914's names */
typedef struct CryptoScryptParameters
{
    uint32_t n;
    uint32_t r;
    uint32_t p;
} CryptoScryptParameters;

DcStatus Crypto_Scrypt(DcStr password, DcStr salt, const CryptoScryptParameters *parameters, uint8_t *key,
                       uint32_t keyLength);

/* deCONZ v2's CRYPTO_ScryptPassword and CRYPTO_ScryptVerify */
DcStatus Crypto_ScryptPassword(DcStr password, DcStr saltText, const CryptoScryptParameters *parameters,
                               char *hashText, uint32_t cap, uint32_t *length);
DcStatus Crypto_ScryptPasswordWithRandomSalt(DcStr password, uint32_t saltOctets,
                                             const CryptoScryptParameters *parameters, char *hashText, uint32_t cap,
                                             uint32_t *length);
int Crypto_ScryptVerify(DcStr hashText, DcStr password);

/* deCONZ v2's hash text of an alarm system's code */
DcStatus Crypto_AlarmCodeHashText(DcStr code, char *hashText, uint32_t cap, uint32_t *length);

#endif /* CRYPTO_H */
