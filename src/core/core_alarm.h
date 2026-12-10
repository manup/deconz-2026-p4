/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_ALARM_H
#define CORE_ALARM_H

/* The alarm module's sink: the alarm system's code hashed as deCONZ v2 hashes it, so that a
   code set by either checks in the other, kept as "$scrypt$N=<n>$r=<r>$p=<p>$<salt>$<hash>".
   Neither a code nor a hash is logged here. */

#include <stdint.h>
#include "dc_str.h"

#define CORE_ALARM_SCRYPT_N 1024u
#define CORE_ALARM_SCRYPT_R 8u
#define CORE_ALARM_SCRYPT_P 16u
#define CORE_ALARM_SALT_OCTETS 16u
#define CORE_ALARM_KEY_OCTETS 64u

/* code's text with salt's and the parameters, into out: its length, 0 when it does not fit or
   OpenSSL made no key. */
uint32_t CoreAlarm_HashWith(DcStr code, DcStr salt, uint32_t n, uint32_t r, uint32_t p, char *out, uint32_t cap);

/* code's text of a salt drawn for it; 0 as CoreAlarm_HashWith, or when no salt could be drawn. */
uint32_t CoreAlarm_Hash(void *context, DcStr code, char *out, uint32_t cap);

/* 1 when code hashed with hash's parameters and salt gives hash, as deCONZ v2's
   CRYPTO_ScryptVerify; 0 for a hash it cannot read. */
int CoreAlarm_Verify(void *context, DcStr hash, DcStr code);

#endif /* CORE_ALARM_H */
