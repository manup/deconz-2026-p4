/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Tests src/crypto. The expected password texts were made with Python's hashlib.scrypt from the same
   salt text; the passwords and salts are made up. Given a libssl and its libcrypto as arguments,
   the suite opens those, otherwise the first OpenSSL it finds. */

#include "harness.h"
#include "dc_mem.h"
#include "openssl.h"
#include "crypto.h"

static const char s_deconz[] = "$scrypt$N=1024$r=8$p=16$c2FsdHNhbHRzYWx0c2FsdA$cSlitaXfTbp76lo_7Pebsr0p7xH5eeVVEiWUn"
                               "LTki5P13FJmIVrR0VS3vza8CWrlGxlBUxvxeAlHsW00Vk7FbA";
static const char s_cheap[] = "$scrypt$N=16$r=1$p=1$NaCl$9MfOmKXs3aTixhYFwjdnP_Slea7O9gosa3EQrDKNVdEn3YdQLl0zo44bymW"
                              "nPh2pYgazPH1GDDYK8PD5qVYARw";

static const CryptoScryptParameters s_deconzAlarm = { 1024, 8, 16 };
static const CryptoScryptParameters s_noPowerOfTwo = { 1000, 8, 16 };
static const CryptoScryptParameters s_small = { 16, 1, 1 };

static void testScryptRfc7914(void)
{
    static const uint8_t expected[64] = {
        0xfd, 0xba, 0xbe, 0x1c, 0x9d, 0x34, 0x72, 0x00, 0x78, 0x56, 0xe7, 0x19, 0x0d, 0x01, 0xe9, 0xfe,
        0x7c, 0x6a, 0xd7, 0xcb, 0xc8, 0x23, 0x78, 0x30, 0xe7, 0x73, 0x76, 0x63, 0x4b, 0x37, 0x31, 0x62,
        0x2e, 0xaf, 0x30, 0xd9, 0x2e, 0x22, 0xa3, 0x88, 0x6f, 0xf1, 0x09, 0x27, 0x9d, 0x98, 0x30, 0xda,
        0xc7, 0x27, 0xaf, 0xb9, 0x4a, 0x83, 0xee, 0x6d, 0x83, 0x60, 0xcb, 0xdf, 0xa2, 0xcc, 0x06, 0x40,
    };
    uint8_t key[64];

    CHECK(Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), &s_deconzAlarm, key, sizeof(key)) == DC_OK &&
              Dc_memcmp(key, expected, sizeof(key)) == 0,
          "scrypt of N 1024, r 8, p 16 gives RFC 7914's key");
    CHECK(Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), &s_noPowerOfTwo, key, sizeof(key)) == DC_ERR_INVALID,
          "an N that is no power of two: DC_ERR_INVALID");
}

static int testMatches(const char *phcString, const char *password)
{
    return Crypto_ScryptVerify(DcStr_Bounded(phcString, CRYPTO_SCRYPT_PASSWORD_TEXT_MAX),
                                         DcStr_Bounded(password, 16));
}

static void testPhcString(void)
{
    char out[CRYPTO_SCRYPT_PASSWORD_TEXT_MAX];
    uint32_t length = 0;

    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), &s_deconzAlarm, out, sizeof(out),
                                 &length) == DC_OK &&
              length == sizeof(s_deconz) - 1 && Dc_memcmp(out, s_deconz, length) == 0,
          "deCONZ v2's password text of password 1234, byte for byte");
    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), &s_deconzAlarm, out, 100,
                                 &length) == DC_ERR_NO_SPACE,
          "100 octets of room, short of the 133 the string and its terminator take: DC_ERR_NO_SPACE");
    CHECK(Crypto_ScryptPassword(DC_STR(""), DC_STR("NaCl"), &s_small, out, sizeof(out), &length) == DC_ERR_INVALID &&
              Crypto_ScryptPassword(DC_STR("1234"), DC_STR(""), &s_small, out, sizeof(out), &length) ==
                  DC_ERR_INVALID,
          "an empty password or salt: DC_ERR_INVALID");
    CHECK(Crypto_ScryptPassword(DC_STR("1234"), DC_STR("Na$Cl"), &s_small, out, sizeof(out), &length) == DC_ERR_INVALID,
          "a salt text with a $, which Crypto_ScryptVerify could never read back: DC_ERR_INVALID");

    CHECK(testMatches(s_deconz, "1234") && !testMatches(s_deconz, "1235"), "its password matches, another does not");
    CHECK(testMatches(s_cheap, "1234"), "N 16, r 1, p 1 read from the string and used");
    CHECK(!testMatches("$scrypt$r=1$p=1$NaCl$x", "1234") && !testMatches("$scrypt$N=16$p=1$NaCl$x", "1234") &&
              !testMatches("$scrypt$N=16$r=1$NaCl$x", "1234") && !testMatches("$scrypt$N=$r=1$p=1$NaCl$x", "1234") &&
              !testMatches("$scrypt$N=0$r=1$p=1$NaCl$x", "1234") && !testMatches("$scrypt$r=1$N=16$p=1$NaCl$x", "1234"),
          "no N, no r, no p, an N without digits, an N of 0, r before N: no match");
    CHECK(!testMatches("$scrypt$N=16$r=1$p=1$$x", "1234") && !testMatches("$scrypt$N=16$r=1$p=1$NaCl", "1234") &&
              !testMatches("N=16$r=1$p=1$NaCl$x", "1234") && !testMatches(s_cheap, ""),
          "an empty salt, a salt without its closing $, no $scrypt, an empty password: no match");
    CHECK(!testMatches("$scrypt$N=16$r=1$p=1$NaCl$", "1234"), "an empty key: no match");
    CHECK(!testMatches("$scrypt$N=999999999999999999999$r=1$p=1$NaCl$x", "1234") &&
              !testMatches("$scrypt$N=4294967296$r=1$p=1$NaCl$x", "1234"),
          "an N beyond U_strtou64's range, and one beyond 32 bits: no match");
    Dc_memset(out, '$', sizeof(out));
    CHECK(!Crypto_ScryptVerify(DcStr_Make(out, CRYPTO_SCRYPT_PASSWORD_TEXT_MAX), DC_STR("1234")),
          "a string of CRYPTO_SCRYPT_PASSWORD_TEXT_MAX characters: no match");

    CHECK(Crypto_ScryptPasswordWithRandomSalt(DC_STR("0000"), 16, &s_deconzAlarm, out, sizeof(out), &length) ==
                  DC_OK &&
              length == sizeof(s_deconz) - 1 && Dc_memcmp(out, "$scrypt$N=1024$r=8$p=16$", 24) == 0 && out[46] == '$' &&
              Crypto_ScryptVerify(DcStr_Make(out, length), DC_STR("0000")),
          "a random 16-octet salt is 22 characters of base64url, and the string matches its password");
    CHECK(Crypto_ScryptPasswordWithRandomSalt(DC_STR("0000"), CRYPTO_SCRYPT_SALT_OCTETS_MAX + 1, &s_deconzAlarm, out,
                                               sizeof(out), &length) == DC_ERR_INVALID &&
              Crypto_ScryptPasswordWithRandomSalt(DC_STR("0000"), 0, &s_deconzAlarm, out, sizeof(out), &length) ==
                  DC_ERR_INVALID,
          "a salt of 0 octets or of more than CRYPTO_SCRYPT_SALT_OCTETS_MAX: DC_ERR_INVALID");
}

int main(int argc, char **argv)
{
    char out[CRYPTO_SCRYPT_PASSWORD_TEXT_MAX];
    uint8_t key[CRYPTO_SCRYPT_KEY_OCTETS];
    uint32_t length = 0;
    DcStatus status;

    CHECK(!Openssl_Api() && Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), &s_small, key, sizeof(key)) ==
                                DC_ERR_UNSUPPORTED,
          "before an OpenSSL is opened: no table, and Crypto_Scrypt answers DC_ERR_UNSUPPORTED");

    if (argc == 3)
        status = Openssl_InitFrom(argv[1], argv[2]);
    else
        status = Openssl_Init();

    if (status == DC_OK)
    {
        testScryptRfc7914();
        testPhcString();
    }
    else
    {
        CHECK(Crypto_ScryptPasswordWithRandomSalt(DC_STR("0000"), 16, &s_deconzAlarm, out, sizeof(out), &length) ==
                      DC_ERR_UNSUPPORTED &&
                  !testMatches(s_deconz, "1234"),
              "no OpenSSL: no password text made, none matches");
    }

    return Harness_Finish("unit.crypto");
}
