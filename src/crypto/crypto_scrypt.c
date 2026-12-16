/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "crypto.h"
#include "dc_mem.h"
#include "openssl.h"
#include "pl.h"
#include "u_base64.h"
#include "u_sstream_ex.h"

/* the base64url text of CRYPTO_SCRYPT_SALT_OCTETS_MAX and of CRYPTO_SCRYPT_KEY_OCTETS octets, 43 and
   86 characters, and the room the encoder asks beyond them */
#define CRYPTO_SCRYPT_SALT_TEXT_MAX 64u
#define CRYPTO_SCRYPT_KEY_TEXT_MAX 96u
#define CRYPTO_SCRYPT_PARAMETER_MAX 100000000u  /* a parameter read above it: the hash refused */

DcStatus Crypto_Scrypt(DcStr password, DcStr salt, uint32_t n, uint32_t r, uint32_t p, uint8_t *out, uint32_t length)
{
    const OpensslApi *api = Openssl_Api();

    if (!api || !api->EVP_PBE_scrypt)
        return DC_ERR_UNSUPPORTED;

    /* maxMemory 0: OpenSSL's own bound, past what deCONZ v2's parameters take */
    if (api->EVP_PBE_scrypt(password.text, password.length, (const unsigned char *)salt.text, salt.length, n, r, p, 0,
                            out, length) != 1)
    {
        api->ERR_clear_error();
        return DC_ERR_INVALID;
    }

    return DC_OK;
}

/* octets in base64url without padding, as Qt's Base64UrlEncoding | OmitTrailingEquals writes them */
static uint32_t cryptoBase64Url(const uint8_t *octets, uint32_t length, char *out, uint32_t cap)
{
    uint32_t written = length / 3u * 4u;

    if (length % 3u != 0)
        written += length % 3u + 1u;

    /* the encoder answers 1 when it wrote them, its terminator after them */
    if (U_base64_encode(octets, length, (unsigned char *)out, cap, U_B64_FLAG_URL_ENC | U_B64_FLAG_NO_EQUALS) != 1)
        return 0;

    return written;
}

uint32_t Crypto_ScryptHash(DcStr password, DcStr salt, uint32_t n, uint32_t r, uint32_t p, char *out, uint32_t cap)
{
    uint8_t key[CRYPTO_SCRYPT_KEY_OCTETS];
    char text[CRYPTO_SCRYPT_KEY_TEXT_MAX];
    uint32_t length;
    U_SStream ss;

    if (password.length == 0 || salt.length == 0 || Crypto_Scrypt(password, salt, n, r, p, key, sizeof(key)) != DC_OK)
        return 0;

    length = cryptoBase64Url(key, sizeof(key), text, sizeof(text));
    Dc_memset(key, 0, sizeof(key));

    if (length == 0)
        return 0;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "$scrypt$N=");
    U_sstream_put_ulonglong(&ss, n);
    U_sstream_put_str(&ss, "$r=");
    U_sstream_put_ulonglong(&ss, r);
    U_sstream_put_str(&ss, "$p=");
    U_sstream_put_ulonglong(&ss, p);
    U_sstream_put_str(&ss, "$");
    U_sstream_put_strn(&ss, salt.text, salt.length);
    U_sstream_put_str(&ss, "$");
    U_sstream_put_strn(&ss, text, length);

    if (ss.status != U_SSTREAM_OK)
        return 0;

    return U_sstream_pos(&ss);
}

uint32_t Crypto_ScryptHashRandomSalt(DcStr password, uint32_t saltOctets, uint32_t n, uint32_t r, uint32_t p, char *out,
                              uint32_t cap)
{
    uint8_t random[CRYPTO_SCRYPT_SALT_OCTETS_MAX];
    char salt[CRYPTO_SCRYPT_SALT_TEXT_MAX];
    uint32_t length;

    if (saltOctets == 0 || saltOctets > sizeof(random) || Pl_Entropy(random, saltOctets) != DC_OK)
        return 0;

    length = cryptoBase64Url(random, saltOctets, salt, sizeof(salt));

    if (length == 0)
        return 0;

    return Crypto_ScryptHash(password, DcStr_Make(salt, length), n, r, p, out, cap);
}

/* the decimal digits right after the first mark in hash, *after their first index; 0 for no mark,
   no digit, or a value over CRYPTO_SCRYPT_PARAMETER_MAX */
static uint32_t cryptoParameter(DcStr hash, DcStr mark, uint32_t *after)
{
    uint32_t at = DcStr_IndexOf(hash, 0, mark) + mark.length;
    unsigned long long value;
    const char *end;
    int err;

    *after = at;

    if (at >= hash.length)
        return 0;

    value = U_strtou64(hash.text + at, hash.length - at, 10, &end, &err);

    if (end == hash.text + at || value > CRYPTO_SCRYPT_PARAMETER_MAX)
        return 0;

    return (uint32_t)value;
}

int Crypto_ScryptVerify(DcStr hash, DcStr password)
{
    char again[CRYPTO_SCRYPT_TEXT_MAX];
    uint32_t after;
    uint32_t salt;
    uint32_t saltEnd;
    uint32_t length;
    uint32_t n;
    uint32_t r;
    uint32_t p;

    if (password.length == 0 || hash.length >= sizeof(again) || !DcStr_Contains(hash, DC_STR("$scrypt")))
        return 0;

    n = cryptoParameter(hash, DC_STR("$N="), &after);
    r = cryptoParameter(hash, DC_STR("$r="), &after);
    p = cryptoParameter(hash, DC_STR("$p="), &after);

    /* the salt between the two dollars after p's digits */
    salt = DcStr_IndexOf(hash, after, DC_STR("$"));
    saltEnd = DcStr_IndexOf(hash, salt + 1, DC_STR("$"));

    if (n == 0 || r == 0 || p == 0 || salt >= hash.length || saltEnd >= hash.length || saltEnd == salt + 1)
        return 0;

    length = Crypto_ScryptHash(password, DcStr_Make(hash.text + salt + 1, saltEnd - salt - 1), n, r, p, again,
                               sizeof(again));
    return length > 0 && DcStr_Equal(DcStr_Make(again, length), hash);
}
