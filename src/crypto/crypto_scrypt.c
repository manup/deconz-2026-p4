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

#define CRYPTO_SCRYPT_MAX_MEMORY_OPENSSL_DEFAULT 0u
#define CRYPTO_BASE64_ENCODE_CAP(octets) (((octets) + 2u) / 3u * 4u + 1u)

DcStatus Crypto_Scrypt(DcStr password, DcStr salt, const CryptoScryptParameters *parameters, uint8_t *key,
                       uint32_t keyLength)
{
    const OpensslApi *api = Openssl_Api();

    if (!api || !api->EVP_PBE_scrypt)
        return DC_ERR_UNSUPPORTED;

    if (api->EVP_PBE_scrypt(password.text, password.length, (const unsigned char *)salt.text, salt.length,
                            parameters->n, parameters->r, parameters->p, CRYPTO_SCRYPT_MAX_MEMORY_OPENSSL_DEFAULT, key,
                            keyLength) != 1)
    {
        api->ERR_clear_error();
        return DC_ERR_INVALID;
    }

    return DC_OK;
}

static uint32_t cryptoBase64UrlUnpaddedLength(uint32_t octets)
{
    uint32_t length = octets / 3u * 4u;

    if (octets % 3u != 0)
        length += octets % 3u + 1u;

    return length;
}

static DcStatus cryptoBase64UrlUnpadded(const uint8_t *octets, uint32_t length, char *out, uint32_t cap,
                                        uint32_t *written)
{
    int isEncoded = U_base64_encode(octets, length, (unsigned char *)out, cap,
                                    U_B64_FLAG_URL_ENC | U_B64_FLAG_NO_EQUALS);

    if (isEncoded != 1)
        return DC_ERR_NO_SPACE;

    *written = cryptoBase64UrlUnpaddedLength(length);
    return DC_OK;
}

DcStatus Crypto_ScryptPassword(DcStr password, DcStr saltText, const CryptoScryptParameters *parameters, char *out,
                               uint32_t cap, uint32_t *length)
{
    uint8_t key[CRYPTO_SCRYPT_KEY_OCTETS];
    char keyText[CRYPTO_BASE64_ENCODE_CAP(CRYPTO_SCRYPT_KEY_OCTETS)];
    uint32_t keyTextLength = 0;
    DcStatus status;
    U_SStream ss;

    if (password.length == 0 || saltText.length == 0 || DcStr_Contains(saltText, DC_STR("$")))
        return DC_ERR_INVALID;

    status = Crypto_Scrypt(password, saltText, parameters, key, sizeof(key));

    if (status == DC_OK)
        status = cryptoBase64UrlUnpadded(key, sizeof(key), keyText, sizeof(keyText), &keyTextLength);

    Dc_memset(key, 0, sizeof(key));

    if (status != DC_OK)
        return status;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "$scrypt$N=");
    U_sstream_put_ulonglong(&ss, parameters->n);
    U_sstream_put_str(&ss, "$r=");
    U_sstream_put_ulonglong(&ss, parameters->r);
    U_sstream_put_str(&ss, "$p=");
    U_sstream_put_ulonglong(&ss, parameters->p);
    U_sstream_put_str(&ss, "$");
    U_sstream_put_strn(&ss, saltText.text, saltText.length);
    U_sstream_put_str(&ss, "$");
    U_sstream_put_strn(&ss, keyText, keyTextLength);

    if (ss.status != U_SSTREAM_OK || U_sstream_pos(&ss) >= CRYPTO_SCRYPT_PASSWORD_TEXT_MAX)
        return DC_ERR_NO_SPACE;

    *length = U_sstream_pos(&ss);
    return DC_OK;
}

DcStatus Crypto_ScryptPasswordWithRandomSalt(DcStr password, uint32_t saltOctets,
                                             const CryptoScryptParameters *parameters, char *out, uint32_t cap,
                                             uint32_t *length)
{
    uint8_t random[CRYPTO_SCRYPT_SALT_OCTETS_MAX];
    char saltText[CRYPTO_BASE64_ENCODE_CAP(CRYPTO_SCRYPT_SALT_OCTETS_MAX)];
    uint32_t saltTextLength = 0;
    DcStatus status;

    if (saltOctets == 0 || saltOctets > sizeof(random))
        return DC_ERR_INVALID;

    status = Pl_Entropy(random, saltOctets);

    if (status == DC_OK)
        status = cryptoBase64UrlUnpadded(random, saltOctets, saltText, sizeof(saltText), &saltTextLength);

    if (status != DC_OK)
        return status;

    return Crypto_ScryptPassword(password, DcStr_Make(saltText, saltTextLength), parameters, out, cap, length);
}

static int cryptoScryptNumberField(DcStr *rest, DcStr name, uint32_t *value)
{
    const char *digitsEnd;
    unsigned long long number;
    DcStr field;
    int err;

    if (!DcStr_Split(rest, '$', &field) || !DcStr_StartsWith(field, name) || field.length == name.length)
        return 0;

    number = U_strtou64(field.text + name.length, field.length - name.length, 10, &digitsEnd, &err);

    if (err != 0 || digitsEnd != field.text + field.length || number == 0 || number > UINT32_MAX)
        return 0;

    *value = (uint32_t)number;
    return 1;
}

static int cryptoScryptParse(DcStr stored, CryptoScryptParameters *parameters, DcStr *saltText)
{
    DcStr rest = stored;
    DcStr field;
    DcStr keyText;

    if (!DcStr_Split(&rest, '$', &field) || field.length != 0 || !DcStr_Split(&rest, '$', &field) ||
        !DcStr_EqualText(field, "scrypt") || !cryptoScryptNumberField(&rest, DC_STR("N="), &parameters->n) ||
        !cryptoScryptNumberField(&rest, DC_STR("r="), &parameters->r) ||
        !cryptoScryptNumberField(&rest, DC_STR("p="), &parameters->p) || !DcStr_Split(&rest, '$', saltText) ||
        !DcStr_Split(&rest, '$', &keyText))
        return 0;

    return saltText->length > 0 && keyText.length > 0;
}

int Crypto_ScryptVerify(DcStr stored, DcStr password)
{
    char again[CRYPTO_SCRYPT_PASSWORD_TEXT_MAX];
    CryptoScryptParameters parameters;
    uint32_t length = 0;
    DcStr saltText;

    if (password.length == 0 || stored.length >= sizeof(again) || !cryptoScryptParse(stored, &parameters, &saltText))
        return 0;

    return Crypto_ScryptPassword(password, saltText, &parameters, again, sizeof(again), &length) == DC_OK &&
           DcStr_Equal(DcStr_Make(again, length), stored);
}
