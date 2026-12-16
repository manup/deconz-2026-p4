/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The expected hash texts were made with Python's hashlib.scrypt from the same salt text; the
   passwords and salts are made up. */

#include "harness.h"
#include "dc_mem.h"
#include "openssl.h"
#include "crypto.h"

#define TEST_PASSWORD_MAX 16u
#define TEST_RANDOM_SALT_OCTETS 16u
#define TEST_RANDOM_SALT_TEXT_LENGTH 22u

static const char s_hashTextOf1234[] = "$scrypt$N=1024$r=8$p=16$c2FsdHNhbHRzYWx0c2FsdA$cSlitaXfTbp76lo_7Pebsr0p7xH5e"
                                       "eVVEiWUnLTki5P13FJmIVrR0VS3vza8CWrlGxlBUxvxeAlHsW00Vk7FbA";
static const char s_hashTextOf1234N16[] = "$scrypt$N=16$r=1$p=1$NaCl$9MfOmKXs3aTixhYFwjdnP_Slea7O9gosa3EQrDKNVdEn3YdQ"
                                          "Ll0zo44bymWnPh2pYgazPH1GDDYK8PD5qVYARw";
static const char s_alarmCodePrefix[] = "$scrypt$N=1024$r=8$p=16$";

static const CryptoScryptParameters s_alarmCode = { 1024, 8, 16 };
static const CryptoScryptParameters s_nNotPowerOfTwo = { 1000, 8, 16 };
static const CryptoScryptParameters s_n16 = { 16, 1, 1 };

static int testVerify(const char *hashText, const char *password)
{
    return Crypto_ScryptVerify(DcStr_Bounded(hashText, CRYPTO_SCRYPT_HASH_TEXT_MAX),
                               DcStr_Bounded(password, TEST_PASSWORD_MAX));
}

static void testScryptRfc7914(void)
{
    static const uint8_t expected[CRYPTO_SCRYPT_KEY_OCTETS] = {
        0xfd, 0xba, 0xbe, 0x1c, 0x9d, 0x34, 0x72, 0x00, 0x78, 0x56, 0xe7, 0x19, 0x0d, 0x01, 0xe9, 0xfe,
        0x7c, 0x6a, 0xd7, 0xcb, 0xc8, 0x23, 0x78, 0x30, 0xe7, 0x73, 0x76, 0x63, 0x4b, 0x37, 0x31, 0x62,
        0x2e, 0xaf, 0x30, 0xd9, 0x2e, 0x22, 0xa3, 0x88, 0x6f, 0xf1, 0x09, 0x27, 0x9d, 0x98, 0x30, 0xda,
        0xc7, 0x27, 0xaf, 0xb9, 0x4a, 0x83, 0xee, 0x6d, 0x83, 0x60, 0xcb, 0xdf, 0xa2, 0xcc, 0x06, 0x40,
    };
    uint8_t key[CRYPTO_SCRYPT_KEY_OCTETS];

    CHECK(Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), &s_alarmCode, key, sizeof(key)) == DC_OK,
          "scrypt of N 1024, r 8, p 16 is derived");
    CHECK(Dc_memcmp(key, expected, sizeof(key)) == 0, "and its key is RFC 7914's");
    CHECK(Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), &s_nNotPowerOfTwo, key, sizeof(key)) == DC_ERR_INVALID,
          "an N that is no power of two: DC_ERR_INVALID");
}

static void testHashTextMade(void)
{
    char hashText[CRYPTO_SCRYPT_HASH_TEXT_MAX * 2];
    char longSalt[CRYPTO_SCRYPT_HASH_TEXT_MAX];
    uint32_t length = 0;

    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), &s_alarmCode, hashText,
                                sizeof(hashText), &length) == DC_OK,
          "the hash text of password 1234 is made");
    CHECK(length == sizeof(s_hashTextOf1234) - 1 && Dc_memcmp(hashText, s_hashTextOf1234, length) == 0,
          "and is deCONZ v2's, octet for octet");
    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), &s_alarmCode, hashText, 100,
                                &length) == DC_ERR_NO_SPACE,
          "100 octets of room, short of the text and its terminator: DC_ERR_NO_SPACE");
    Dc_memset(longSalt, 'A', sizeof(longSalt));
    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DcStr_Make(longSalt, 200), &s_n16, hashText, sizeof(hashText),
                                &length) == DC_ERR_NO_SPACE,
          "a text that fits its room but reaches CRYPTO_SCRYPT_HASH_TEXT_MAX: DC_ERR_NO_SPACE");
    CHECK(Crypto_ScryptPassword(DC_STR(""), DC_STR("NaCl"), &s_n16, hashText, sizeof(hashText), &length) ==
              DC_ERR_INVALID,
          "an empty password: DC_ERR_INVALID");
    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DC_STR(""), &s_n16, hashText, sizeof(hashText), &length) ==
              DC_ERR_INVALID,
          "an empty salt text: DC_ERR_INVALID");
    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DC_STR("Na$Cl"), &s_n16, hashText, sizeof(hashText), &length) ==
              DC_ERR_INVALID,
          "a salt text with a $, which Crypto_ScryptVerify could not read back: DC_ERR_INVALID");
}

static void testHashTextVerified(void)
{
    static const struct
    {
        const char *hashText;
        const char *reason;
    } refused[] = {
        { "$scrypt$r=1$p=1$NaCl$x", "no N" },
        { "$scrypt$N=16$p=1$NaCl$x", "no r" },
        { "$scrypt$N=16$r=1$NaCl$x", "no p" },
        { "$scrypt$r=1$N=16$p=1$NaCl$x", "r before N" },
        { "$scrypt$N=$r=1$p=1$NaCl$x", "an N without digits" },
        { "$scrypt$N=0$r=1$p=1$NaCl$x", "an N of 0" },
        { "$scrypt$N=4294967296$r=1$p=1$NaCl$x", "an N beyond 32 bits" },
        { "$scrypt$N=999999999999999999999$r=1$p=1$NaCl$x", "an N beyond U_strtou64's range" },
        { "$scrypt$N=16$r=1$p=1$$x", "an empty salt" },
        { "$scrypt$N=16$r=1$p=1$NaCl", "a salt without its closing $" },
        { "$scrypt$N=16$r=1$p=1$NaCl$", "an empty key" },
        { "N=16$r=1$p=1$NaCl$x", "no $scrypt" },
    };
    char tooLong[CRYPTO_SCRYPT_HASH_TEXT_MAX];
    uint32_t i;

    CHECK(testVerify(s_hashTextOf1234, "1234"), "deCONZ v2's hash text verifies its password");
    CHECK(!testVerify(s_hashTextOf1234, "1235"), "and not another");
    CHECK(testVerify(s_hashTextOf1234N16, "1234"), "N 16, r 1, p 1 are read from the text and used");
    CHECK(!testVerify(s_hashTextOf1234N16, ""), "an empty password does not verify");

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
        CHECK(!testVerify(refused[i].hashText, "1234"), refused[i].reason);

    Dc_memset(tooLong, '$', sizeof(tooLong));
    CHECK(!Crypto_ScryptVerify(DcStr_Make(tooLong, sizeof(tooLong)), DC_STR("1234")),
          "a text of CRYPTO_SCRYPT_HASH_TEXT_MAX characters does not verify");
}

static void testRandomSalt(void)
{
    char hashText[CRYPTO_SCRYPT_HASH_TEXT_MAX];
    uint32_t prefixLength = sizeof(s_alarmCodePrefix) - 1;
    uint32_t length = 0;

    CHECK(Crypto_ScryptPasswordWithRandomSalt(DC_STR("0000"), TEST_RANDOM_SALT_OCTETS, &s_alarmCode, hashText,
                                              sizeof(hashText), &length) == DC_OK,
          "a hash text of a random salt is made");
    CHECK(length == sizeof(s_hashTextOf1234) - 1 && Dc_memcmp(hashText, s_alarmCodePrefix, prefixLength) == 0 &&
              hashText[prefixLength + TEST_RANDOM_SALT_TEXT_LENGTH] == '$',
          "its 16 salt octets are 22 characters of base64url");
    CHECK(Crypto_ScryptVerify(DcStr_Make(hashText, length), DC_STR("0000")), "and it verifies its password");
    CHECK(Crypto_ScryptPasswordWithRandomSalt(DC_STR("0000"), 0, &s_alarmCode, hashText, sizeof(hashText),
                                              &length) == DC_ERR_INVALID,
          "a salt of 0 octets: DC_ERR_INVALID");
    CHECK(Crypto_ScryptPasswordWithRandomSalt(DC_STR("0000"), CRYPTO_SCRYPT_SALT_OCTETS_MAX + 1, &s_alarmCode,
                                              hashText, sizeof(hashText), &length) == DC_ERR_INVALID,
          "a salt of more than CRYPTO_SCRYPT_SALT_OCTETS_MAX octets: DC_ERR_INVALID");
}

int main(int argc, char **argv)
{
    uint8_t key[CRYPTO_SCRYPT_KEY_OCTETS];
    DcStatus status;

    CHECK(!Openssl_Api(), "no OpenSSL table before one is opened");
    CHECK(Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), &s_n16, key, sizeof(key)) == DC_ERR_UNSUPPORTED,
          "and Crypto_Scrypt answers DC_ERR_UNSUPPORTED");

    if (argc == 3)
        status = Openssl_InitFrom(argv[1], argv[2]);
    else
        status = Openssl_Init();

    CHECK(status == DC_OK, "an OpenSSL 4 or 3 is opened");

    if (status == DC_OK)
    {
        testScryptRfc7914();
        testHashTextMade();
        testHashTextVerified();
        testRandomSalt();
    }

    return Harness_Finish("unit.crypto");
}
