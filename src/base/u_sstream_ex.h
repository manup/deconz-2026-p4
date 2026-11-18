/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef U_SSTREAM_EX_H
#define U_SSTREAM_EX_H

/* Additions to u_sstream (vendor/u_sstream) this tree needs, in the library's own
   conventions: U_ names, unsigned sizes, a sticky status that a put which does not
   fit sets, writing nothing of it; the library itself is not edited. Every put keeps the text
   terminated. These are the primitives; a reading as Qt's or Duktape's is built on
   them where it is needed, not here. */

#include "u_sstream.h"

#define U_SSTREAM_HEX_DIGITS_MAX 16     /* of a 64-bit value */

/* A stream that parses text the caller may not write: U_sstream_init takes no const
   pointer. len is the text's, its terminator not counted; empty text is a stream at
   its end, where U_sstream_init refuses a size of 0. Only gets are used on it. */
void U_sstream_init_read(U_SStream *ss, const char *str, unsigned len);

void U_sstream_put_char(U_SStream *ss, char c);
/* len octets of str, which needs no terminator. */
void U_sstream_put_strn(U_SStream *ss, const char *str, unsigned len);
/* value in hex, at least digits of them (padded with 0, at most U_SSTREAM_HEX_DIGITS_MAX),
   in upper or lower case; no prefix. */
void U_sstream_put_hex_u64(U_SStream *ss, unsigned long long value, unsigned digits, int isUpper);

/* A code point to U+10FFFF in UTF-8's form, one to four octets; a surrogate too, as
   three, as CESU-8 and Duktape keep one; U+FFFD past U+10FFFF. */
void U_sstream_put_utf8(U_SStream *ss, unsigned long codepoint);

/* As legacy deCONZ's own u_sstream_ex.h has them, under its names and contracts. */
#define U_SSTREAM_MAC_ADDRESS_LEN 23    /* 00:11:22:33:44:55:66:77 */

/* An IEEE address as legacy writes a mac: eight octets, the first the highest, in
   lower case hex, colons between. */
void U_sstream_put_mac_address(U_SStream *ss, unsigned long long mac);
/* Up to two hex digits at the position, as an octet; the position moves past those
   read, none when there is none, the status untouched either way. */
unsigned char U_sstream_get_hex_byte(U_SStream *ss);

/* The value of c as a digit of base, 2 to 36 (a letter past 9, either case); -1 when
   it is none. */
int U_digit_value(char c, unsigned base);

/* An unsigned number in base (2 to 36) at the start of s, at most len octets: digits
   only, no sign, prefix or whitespace, as many as there are. *endp is set past them.
   *err is 0, or 0x01 when there is no digit or the base is none, 0x02 when the
   digits exceed 2^64 - 1; 0 is returned on an error. */
unsigned long long U_strtou64(const char *s, unsigned len, unsigned base, const char **endp, int *err);

/* U_strtou64 at the stream's position, which moves past the digits; an error sets
   the status to U_SSTREAM_ERR_INVALID or U_SSTREAM_ERR_RANGE and returns 0. */
unsigned long long U_sstream_get_u64(U_SStream *ss, unsigned base);

#endif /* U_SSTREAM_EX_H */
