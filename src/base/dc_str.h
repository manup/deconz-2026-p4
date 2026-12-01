/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_STR_H
#define DC_STR_H

/* Text as this tree passes and keeps it. Text is UTF-8.

   A DcStr is a view: a pointer and a length, the text needing no terminator. Text is
   passed as one, not as a pointer to be measured.

   A DcText field keeps text that changes, a group's name or an item's value, in a
   uint8_t array of the caller's: its length in LEB128, the text, a terminator. Its
   octets are no C string, and their type keeps them from being taken for one. A zeroed
   field is the empty text. It is written only by DcText_Set, which refuses text that
   does not fit rather than cut it, and read by DcText_Get, which reads a field it did
   not write, or a broken one, as empty rather than past its end. Text that never
   changes once made is an atom instead (dc_atom.h). */

#include <stdint.h>
#include "dc_status.h"

typedef struct DcStr
{
    const char *text;
    uint32_t length;
} DcStr;

#define DC_INT_TEXT_MAX 24      /* a 64-bit integer's decimal text, its sign among it */

/* A view of a string literal. */
#define DC_STR(literal) DcStr_Make((literal), (uint32_t)(sizeof(literal) - 1))

/* The size of a DcText field for text of up to maxLength octets: its prefix of one to
   three octets (to 2^21 - 1), the text, the terminator. */
#define DC_TEXT_SIZE(maxLength) \
    ((maxLength) + 2 + ((maxLength) >= 0x80) + ((maxLength) >= 0x4000))

/* Write and read a DcText array field by its declared size. */
#define DC_TEXT_SET(field, value) DcText_Set((field), (uint32_t)sizeof(field), (value))
#define DC_TEXT_GET(field) DcText_Get((field), (uint32_t)sizeof(field))

DcStr DcStr_Make(const char *text, uint32_t length);
/* A view of a terminated string, of at most max octets. */
DcStr DcStr_Bounded(const char *text, uint32_t max);

int DcStr_Equal(DcStr a, DcStr b);
/* Equal to a terminated string, read no further than its terminator or text's length. */
int DcStr_EqualText(DcStr text, const char *other);
/* Hex text as octets, as Qt's QByteArray::fromHex reads it, which DDF scripts' payloads
   are written for: every character that is no hex digit skipped, the digits paired from
   the last, a lone first digit an octet of its own. DC_ERR_NO_SPACE when more than cap. */
DcStatus DcStr_HexOctets(DcStr text, uint8_t *out, uint32_t cap, uint32_t *written);
/* Equal but for the case of ASCII letters. Legacy's manufacturer match folds only a
   name that is all ASCII (DDF_AtomLowerCaseStringHash); that rule is the index's. */
int DcStr_EqualCaseless(DcStr a, DcStr b);
int DcStr_StartsWith(DcStr text, DcStr prefix);
/* text without the white space at both ends, as QString::trimmed takes it: space and \t to \r. */
DcStr DcStr_Trimmed(DcStr text);
int DcStr_EndsWith(DcStr text, DcStr suffix);
/* 1 when word is in text, as QString::contains finds it; the empty word is everywhere. */
int DcStr_Contains(DcStr text, DcStr word);
/* Their order octet by octet, a prefix first, as strcmp orders terminated strings: <0, 0, >0. */
int DcStr_Compare(DcStr a, DcStr b);
/* The next field of rest up to separator, rest then past it: 1, or 0 when rest was
   used up. A text of n separators has n + 1 fields, empty ones among them; a view of
   no text (a null pointer) has none. */
int DcStr_Split(DcStr *rest, char separator, DcStr *field);
/* The UTF-8 sequence at text's offset at, at < text.length, by the Unicode Standard's
   Table 3-7: all its octets and *isWhole 1 when it is well formed; else its maximal
   subpart (3.9), at least one octet, and *isWhole 0, which a decoder replaces with
   U+FFFD as one. */
uint32_t DcStr_Utf8Sequence(DcStr text, uint32_t at, int *isWhole);

/* text's length in UTF-16 code units, as a QString counts it: a sequence of four octets two,
   any other sequence or octet of no sequence one. */
uint32_t DcStr_Utf16Length(DcStr text);

/* value into the field of size octets; DC_ERR_NO_SPACE, the field as it was, when it
   does not fit. */
DcStatus DcText_Set(uint8_t *field, uint32_t size, DcStr value);
/* The field's text, terminated; the empty text when the field holds none whole. */
DcStr DcText_Get(const uint8_t *field, uint32_t size);

#endif /* DC_STR_H */
