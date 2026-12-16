/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/crypto/crypto_scrypt: scrypt against RFC 7914's vector; a password hashed as deCONZ v2
   hashes an alarm code, the expected texts made by Python's hashlib.scrypt of the same salt text,
   and checked by its parameters as deCONZ v2 reads them. The passwords and salts are made up.
   Without an OpenSSL, nothing is hashed or checked. */

#include "harness.h"
#include "dc_mem.h"
#include "openssl_load.h"
#include "crypto_scrypt.h"

static const char s_deconz[] = "$scrypt$N=1024$r=8$p=16$c2FsdHNhbHRzYWx0c2FsdA$cSlitaXfTbp76lo_7Pebsr0p7xH5eeVVEiWUn"
                               "LTki5P13FJmIVrR0VS3vza8CWrlGxlBUxvxeAlHsW00Vk7FbA";
static const char s_cheap[] = "$scrypt$N=16$r=1$p=1$NaCl$9MfOmKXs3aTixhYFwjdnP_Slea7O9gosa3EQrDKNVdEn3YdQLl0zo44bymW"
                              "nPh2pYgazPH1GDDYK8PD5qVYARw";

/* RFC 7914's vector of the parameters deCONZ v2 hashes an alarm code with */
static void testScrypt(void)
{
    static const uint8_t expected[64] = {
        0xfd, 0xba, 0xbe, 0x1c, 0x9d, 0x34, 0x72, 0x00, 0x78, 0x56, 0xe7, 0x19, 0x0d, 0x01, 0xe9, 0xfe,
        0x7c, 0x6a, 0xd7, 0xcb, 0xc8, 0x23, 0x78, 0x30, 0xe7, 0x73, 0x76, 0x63, 0x4b, 0x37, 0x31, 0x62,
        0x2e, 0xaf, 0x30, 0xd9, 0x2e, 0x22, 0xa3, 0x88, 0x6f, 0xf1, 0x09, 0x27, 0x9d, 0x98, 0x30, 0xda,
        0xc7, 0x27, 0xaf, 0xb9, 0x4a, 0x83, 0xee, 0x6d, 0x83, 0x60, 0xcb, 0xdf, 0xa2, 0xcc, 0x06, 0x40,
    };
    uint8_t out[64];

    CHECK(Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), 1024, 8, 16, out, sizeof(out)) == DC_OK &&
              Dc_memcmp(out, expected, sizeof(out)) == 0,
          "scrypt of N 1024, r 8, p 16: RFC 7914's vector");
    CHECK(Crypto_Scrypt(DC_STR("password"), DC_STR("NaCl"), 1000, 8, 16, out, sizeof(out)) == DC_ERR_INVALID,
          "an N no power of two: DC_ERR_INVALID");
}

static void testHashed(void)
{
    char out[256];
    uint32_t length;

    length = Crypto_ScryptHash(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), 1024, 8, 16, out, sizeof(out));
    CHECK(length == sizeof(s_deconz) - 1 && Dc_memcmp(out, s_deconz, length) == 0,
          "a password of deCONZ v2's parameters: the whole text as deCONZ v2 writes it");
    CHECK(Crypto_ScryptHash(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), 1024, 8, 16, out, 100) == 0,
          "no room for it: 0");
    CHECK(Crypto_ScryptVerify(DC_STR(s_deconz), DC_STR("1234")) &&
              !Crypto_ScryptVerify(DC_STR(s_deconz), DC_STR("1235")),
          "its password checks, another not");
    CHECK(Crypto_ScryptVerify(DC_STR(s_cheap), DC_STR("1234")), "other parameters read from the text");
    CHECK(!Crypto_ScryptVerify(DC_STR("$scrypt$N=16$r=1$NaCl$x"), DC_STR("1234")) &&
              !Crypto_ScryptVerify(DC_STR("$scrypt$N=16$r=1$p=1$$x"), DC_STR("1234")) &&
              !Crypto_ScryptVerify(DC_STR("N=16$r=1$p=1$NaCl$x"), DC_STR("1234")) &&
              !Crypto_ScryptVerify(DC_STR(s_cheap), DC_STR("")),
          "no p, an empty salt, no $scrypt, an empty password: 0");

    length = Crypto_ScryptHashNew(DC_STR("0000"), 16, 1024, 8, 16, out, sizeof(out));
    CHECK(length == sizeof(s_deconz) - 1 && Dc_memcmp(out, "$scrypt$N=1024$r=8$p=16$", 24) == 0 && out[46] == '$' &&
              Crypto_ScryptVerify(DcStr_Make(out, length), DC_STR("0000")),
          "a password of a drawn 16-octet salt: 22 characters of it, and it checks");
    CHECK(Crypto_ScryptHashNew(DC_STR("0000"), CRYPTO_SCRYPT_SALT_OCTETS_MAX + 1, 1024, 8, 16, out, sizeof(out)) == 0,
          "a salt longer than CRYPTO_SCRYPT_SALT_OCTETS_MAX: 0");
}

int main(void)
{
    char out[256];

    if (Openssl_Init() == DC_OK)
    {
        testScrypt();
        testHashed();
    }
    else
    {
        CHECK(Crypto_ScryptHashNew(DC_STR("0000"), 16, 1024, 8, 16, out, sizeof(out)) == 0 &&
                  !Crypto_ScryptVerify(DC_STR(s_deconz), DC_STR("1234")),
              "no OpenSSL: no hash made, no password checked");
    }

    return Harness_Finish("unit.crypto_scrypt");
}
