/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_alarm: an alarm code hashed as deCONZ v2 hashes it, the expected texts made by
   Python's hashlib.scrypt of the same salt text, and checked by its parameters as deCONZ v2 reads
   them. The codes and salts are made up. Without an OpenSSL, nothing is hashed or checked. */

#include "dc_mem.h"
#include "harness.h"
#include "tls.h"
#include "openssl_load.h"
#include "core_alarm.h"

static const char s_deconz[] = "$scrypt$N=1024$r=8$p=16$c2FsdHNhbHRzYWx0c2FsdA$cSlitaXfTbp76lo_7Pebsr0p7xH5eeVVEiWUn"
                               "LTki5P13FJmIVrR0VS3vza8CWrlGxlBUxvxeAlHsW00Vk7FbA";
static const char s_cheap[] = "$scrypt$N=16$r=1$p=1$NaCl$9MfOmKXs3aTixhYFwjdnP_Slea7O9gosa3EQrDKNVdEn3YdQLl0zo44bymW"
                              "nPh2pYgazPH1GDDYK8PD5qVYARw";

static void testHashed(void)
{
    char out[256];
    uint32_t length;

    length = CoreAlarm_HashWith(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), 1024, 8, 16, out, sizeof(out));
    CHECK(length == sizeof(s_deconz) - 1 && Dc_memcmp(out, s_deconz, length) == 0,
          "a code of deCONZ v2's parameters: the whole text as deCONZ v2 writes it");
    CHECK(CoreAlarm_HashWith(DC_STR("1234"), DC_STR("c2FsdHNhbHRzYWx0c2FsdA"), 1024, 8, 16, out, 100) == 0,
          "no room: none");
    CHECK(CoreAlarm_Verify(0, DC_STR(s_deconz), DC_STR("1234")) && !CoreAlarm_Verify(0, DC_STR(s_deconz), DC_STR("1235")),
          "its code checks, another not");
    CHECK(CoreAlarm_Verify(0, DC_STR(s_cheap), DC_STR("1234")), "other parameters read from the text");
    CHECK(!CoreAlarm_Verify(0, DC_STR("$scrypt$N=16$r=1$NaCl$x"), DC_STR("1234")) &&
              !CoreAlarm_Verify(0, DC_STR("$scrypt$N=16$r=1$p=1$$x"), DC_STR("1234")) &&
              !CoreAlarm_Verify(0, DC_STR("N=16$r=1$p=1$NaCl$x"), DC_STR("1234")) &&
              !CoreAlarm_Verify(0, DC_STR(s_cheap), DC_STR("")),
          "no p, an empty salt, no $scrypt, an empty code: no");

    length = CoreAlarm_Hash(0, DC_STR("0000"), out, sizeof(out));
    CHECK(length == sizeof(s_deconz) - 1 && Dc_memcmp(out, "$scrypt$N=1024$r=8$p=16$", 24) == 0 && out[46] == '$' &&
              CoreAlarm_Verify(0, DcStr_Make(out, length), DC_STR("0000")),
          "a code of a drawn salt: 22 characters of it, and it checks");
}

int main(void)
{
    char out[256];

    if (Openssl_Init() == DC_OK)
        testHashed();
    else
        CHECK(CoreAlarm_Hash(0, DC_STR("0000"), out, sizeof(out)) == 0 &&
                  !CoreAlarm_Verify(0, DC_STR(s_deconz), DC_STR("1234")),
              "no OpenSSL: no hash made, no code checked");

    return Harness_Finish("unit.core_alarm");
}
