/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "pl.h"
#include "tls.h"
#include "u_base64.h"
#include "u_sstream_ex.h"
#include "core_alarm.h"

#define CORE_ALARM_SALT_TEXT_MAX 64u        /* a salt's text as a kept hash may carry it */
#define CORE_ALARM_KEY_TEXT 96u             /* 64 octets in base64url, 86, and the room the encoder asks */
#define CORE_ALARM_HASH_TEXT_MAX 256u       /* a kept hash made again, its salt's text as long as it is */

/* octets in base64url without padding, as Qt's Base64UrlEncoding | OmitTrailingEquals writes them */
static uint32_t coreAlarmBase64(const uint8_t *octets, uint32_t length, char *out, uint32_t cap)
{
    uint32_t written = length / 3u * 4u;

    if (length % 3u != 0)
        written += length % 3u + 1u;

    /* the encoder answers 1 when it wrote them, its terminator after them */
    if (U_base64_encode(octets, length, (unsigned char *)out, cap, U_B64_FLAG_URL_ENC | U_B64_FLAG_NO_EQUALS) != 1)
        return 0;

    return written;
}

uint32_t CoreAlarm_HashWith(DcStr code, DcStr salt, uint32_t n, uint32_t r, uint32_t p, char *out, uint32_t cap)
{
    uint8_t key[CORE_ALARM_KEY_OCTETS];
    char text[CORE_ALARM_KEY_TEXT];
    uint32_t length;
    U_SStream ss;

    if (code.length == 0 || salt.length == 0 ||
        Tls_Scrypt(code, salt, n, r, p, key, sizeof(key)) != DC_OK)
        return 0;

    length = coreAlarmBase64(key, sizeof(key), text, sizeof(text));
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

uint32_t CoreAlarm_Hash(void *context, DcStr code, char *out, uint32_t cap)
{
    uint8_t random[CORE_ALARM_SALT_OCTETS];
    char salt[CORE_ALARM_SALT_TEXT_MAX];
    uint32_t length;

    (void)context;

    if (Pl_Entropy(random, sizeof(random)) != DC_OK)
        return 0;

    length = coreAlarmBase64(random, sizeof(random), salt, sizeof(salt));

    if (length == 0)
        return 0;

    return CoreAlarm_HashWith(code, DcStr_Make(salt, length), CORE_ALARM_SCRYPT_N, CORE_ALARM_SCRYPT_R,
                              CORE_ALARM_SCRYPT_P, out, cap);
}

/* where word first is in text from at on; text.length for none */
static uint32_t coreAlarmFind(DcStr text, uint32_t at, DcStr word)
{
    uint32_t i;

    for (i = at; i + word.length <= text.length; i++)
    {
        if (Dc_memcmp(text.text + i, word.text, word.length) == 0)
            return i;
    }

    return text.length;
}

/* the digits at text's at, as atoi reads them: none 0 */
static uint32_t coreAlarmDigits(DcStr text, uint32_t at)
{
    uint32_t value = 0;

    while (at < text.length && text.text[at] >= '0' && text.text[at] <= '9' && value < 100000000u)
    {
        value = value * 10u + (uint32_t)(text.text[at] - '0');
        at++;
    }

    return value;
}

int CoreAlarm_Verify(void *context, DcStr hash, DcStr code)
{
    char again[CORE_ALARM_HASH_TEXT_MAX];
    uint32_t n;
    uint32_t r;
    uint32_t p;
    uint32_t at;
    uint32_t salt;
    uint32_t saltEnd;
    uint32_t length;

    (void)context;

    /* deCONZ v2's CRYPTO_ParsePhcScryptParameters: N, r and p after their marks, the salt between
       the two dollars after p's */
    if (code.length == 0 || coreAlarmFind(hash, 0, DC_STR("$scrypt")) == hash.length)
        return 0;

    at = coreAlarmFind(hash, 0, DC_STR("$N="));
    n = coreAlarmDigits(hash, at + 3);
    at = coreAlarmFind(hash, 0, DC_STR("$r="));
    r = coreAlarmDigits(hash, at + 3);
    at = coreAlarmFind(hash, 0, DC_STR("$p="));
    p = coreAlarmDigits(hash, at + 3);
    salt = coreAlarmFind(hash, at + 1, DC_STR("$"));
    saltEnd = coreAlarmFind(hash, salt + 1, DC_STR("$"));

    if (n == 0 || r == 0 || p == 0 || salt >= hash.length || saltEnd >= hash.length || saltEnd == salt + 1)
        return 0;

    length = CoreAlarm_HashWith(code, DcStr_Make(hash.text + salt + 1, saltEnd - salt - 1), n, r, p, again,
                                sizeof(again));
    return length > 0 && DcStr_Equal(DcStr_Make(again, length), hash);
}
