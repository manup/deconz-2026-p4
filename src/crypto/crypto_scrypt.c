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
#include "u_base64_ex.h"
#include "u_sstream_ex.h"

#define CRYPTO_SCRYPT_MAX_MEMORY_OPENSSL_DEFAULT 0u
#define CRYPTO_ALARM_CODE_SALT_OCTETS 16u

static const CryptoScryptParameters s_alarmCode = { 1024u, 8u, 16u };

DcStatus Crypto_Scrypt(DcStr password, DcStr salt, const CryptoScryptParameters *parameters, uint8_t *key,
                       uint32_t keyLength)
{
    const OpensslApi *api = Openssl_Api();
    int isDerived;

    if (!api || !api->EVP_PBE_scrypt)
        return DC_ERR_UNSUPPORTED;

    isDerived = api->EVP_PBE_scrypt(password.text, password.length, (const unsigned char *)salt.text, salt.length,
                                    parameters->n, parameters->r, parameters->p,
                                    CRYPTO_SCRYPT_MAX_MEMORY_OPENSSL_DEFAULT, key, keyLength);

    if (isDerived != 1)
    {
        api->ERR_clear_error();
        return DC_ERR_INVALID;
    }

    return DC_OK;
}

DcStatus Crypto_ScryptPassword(DcStr password, DcStr saltText, const CryptoScryptParameters *parameters,
                               char *hashText, uint32_t cap, uint32_t *length)
{
    uint8_t key[CRYPTO_SCRYPT_KEY_OCTETS];
    char keyText[U_BASE64_ENCODED_SIZE(CRYPTO_SCRYPT_KEY_OCTETS)];
    uint32_t keyTextLength;
    DcStatus status;
    U_SStream ss;

    if (password.length == 0 || saltText.length == 0)
        return DC_ERR_INVALID;

    if (DcStr_Contains(saltText, DC_STR("$")))
        return DC_ERR_INVALID;

    status = Crypto_Scrypt(password, saltText, parameters, key, sizeof(key));

    if (status != DC_OK)
        return status;

    keyTextLength = U_base64url_encode_no_padding(key, sizeof(key), keyText, sizeof(keyText));
    U_sstream_init(&ss, hashText, cap);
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

    if (ss.status != U_SSTREAM_OK)
        return DC_ERR_NO_SPACE;

    if (U_sstream_pos(&ss) >= CRYPTO_SCRYPT_HASH_TEXT_MAX)
        return DC_ERR_NO_SPACE;

    *length = U_sstream_pos(&ss);
    return DC_OK;
}

DcStatus Crypto_ScryptPasswordWithRandomSalt(DcStr password, uint32_t saltOctets,
                                             const CryptoScryptParameters *parameters, char *hashText, uint32_t cap,
                                             uint32_t *length)
{
    uint8_t salt[CRYPTO_SCRYPT_SALT_OCTETS_MAX];
    char saltText[U_BASE64_ENCODED_SIZE(CRYPTO_SCRYPT_SALT_OCTETS_MAX)];
    uint32_t saltTextLength;
    DcStatus status;

    if (saltOctets == 0 || saltOctets > sizeof(salt))
        return DC_ERR_INVALID;

    status = Pl_Entropy(salt, saltOctets);

    if (status != DC_OK)
        return status;

    saltTextLength = U_base64url_encode_no_padding(salt, saltOctets, saltText, sizeof(saltText));
    return Crypto_ScryptPassword(password, DcStr_Make(saltText, saltTextLength), parameters, hashText, cap, length);
}

static int cryptoScryptTextField(DcStr *rest, const char *expected)
{
    DcStr field;

    if (!DcStr_Split(rest, '$', &field))
        return 0;

    return DcStr_EqualText(field, expected);
}

static int cryptoScryptNumberField(DcStr *rest, DcStr name, uint32_t *value)
{
    const char *digitsEnd;
    unsigned long long number;
    DcStr field;
    int err;

    if (!DcStr_Split(rest, '$', &field))
        return 0;

    if (!DcStr_StartsWith(field, name))
        return 0;

    number = U_strtou64(field.text + name.length, field.length - name.length, 10, &digitsEnd, &err);

    if (err != 0 || digitsEnd != field.text + field.length)
        return 0;

    if (number == 0 || number > UINT32_MAX)
        return 0;

    *value = (uint32_t)number;
    return 1;
}

static int cryptoScryptParse(DcStr hashText, CryptoScryptParameters *parameters, DcStr *saltText)
{
    DcStr rest = hashText;
    DcStr keyText;

    if (!cryptoScryptTextField(&rest, ""))
        return 0;

    if (!cryptoScryptTextField(&rest, "scrypt"))
        return 0;

    if (!cryptoScryptNumberField(&rest, DC_STR("N="), &parameters->n))
        return 0;

    if (!cryptoScryptNumberField(&rest, DC_STR("r="), &parameters->r))
        return 0;

    if (!cryptoScryptNumberField(&rest, DC_STR("p="), &parameters->p))
        return 0;

    if (!DcStr_Split(&rest, '$', saltText) || saltText->length == 0)
        return 0;

    return DcStr_Split(&rest, '$', &keyText) && keyText.length > 0;
}

int Crypto_ScryptVerify(DcStr hashText, DcStr password)
{
    char recomputed[CRYPTO_SCRYPT_HASH_TEXT_MAX];
    CryptoScryptParameters parameters;
    uint32_t length = 0;
    DcStr saltText;

    if (password.length == 0 || hashText.length >= sizeof(recomputed))
        return 0;

    if (!cryptoScryptParse(hashText, &parameters, &saltText))
        return 0;

    if (Crypto_ScryptPassword(password, saltText, &parameters, recomputed, sizeof(recomputed), &length) != DC_OK)
        return 0;

    return length == hashText.length && Dc_memeq_constant_time(recomputed, hashText.text, length);
}

DcStatus Crypto_AlarmCodeHashText(DcStr code, char *hashText, uint32_t cap, uint32_t *length)
{
    return Crypto_ScryptPasswordWithRandomSalt(code, CRYPTO_ALARM_CODE_SALT_OCTETS, &s_alarmCode, hashText, cap,
                                               length);
}
