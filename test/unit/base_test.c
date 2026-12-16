/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/base: the arena's bounds, alignment and lifetimes, the byte primitives, text views
   and fields, atoms, SHA-1, and the additions to u_bstream, u_sstream and u_base64. */

#include <stdint.h>
#include "harness.h"
#include "arena.h"
#include "dc_mem.h"
#include "dc_str.h"
#include "dc_atom.h"
#include "u_bstream_ex.h"
#include "u_sstream_ex.h"
#include "u_base64_ex.h"
#include "dc_digest.h"

ARENA_STORAGE(s_memory, 256);

static void testArenaInit(void)
{
    Arena arena;
    uint8_t *misaligned = (uint8_t *)s_memory + 1;

    CHECK(Arena_Init(&arena, s_memory, sizeof(s_memory)) == DC_OK, "aligned storage is accepted");
    CHECK(Arena_Init(&arena, misaligned, 64) == DC_ERR_INVALID, "storage not aligned to ARENA_ALIGN_MAX is refused");
    CHECK(Arena_Init(&arena, 0, 64) == DC_ERR_INVALID, "no storage is refused");
}

static void testArenaAlignment(void)
{
    Arena arena;
    uint8_t *a;
    uint8_t *b;
    uint8_t *c;

    Arena_Init(&arena, s_memory, sizeof(s_memory));
    a = (uint8_t *)Arena_Alloc(&arena, 1, 1);
    b = (uint8_t *)Arena_Alloc(&arena, 4, 4);
    c = (uint8_t *)Arena_Alloc(&arena, 8, 8);

    CHECK(a == (uint8_t *)s_memory, "the first allocation starts at the base");
    CHECK(b - (uint8_t *)s_memory == 4, "a 4-aligned allocation after one byte starts at offset 4");
    CHECK(c - (uint8_t *)s_memory == 8, "an 8-aligned allocation after eight bytes starts at offset 8");
    CHECK(arena.used == 16, "used is the end of the last allocation");
    CHECK(Arena_Alloc(&arena, 4, 3) == 0, "an alignment that is not a power of two is refused");
    CHECK(Arena_Alloc(&arena, 4, 16) == 0, "an alignment above ARENA_ALIGN_MAX is refused");
    CHECK(Arena_Alloc(&arena, 0, 1) == 0, "size 0 is refused");
    CHECK(arena.refused == 3, "every refusal is counted");
}

static void testArenaFull(void)
{
    Arena arena;

    Arena_Init(&arena, s_memory, sizeof(s_memory));

    CHECK(Arena_Alloc(&arena, sizeof(s_memory), 1) != 0, "an allocation of exactly the size fits");
    CHECK(Arena_Alloc(&arena, 1, 1) == 0, "a full arena refuses");
    Arena_Reset(&arena);
    CHECK(Arena_Alloc(&arena, sizeof(s_memory) + 1, 1) == 0, "more than the size never fits");
    CHECK(Arena_Alloc(&arena, 0xFFFFFFFF, 1) == 0, "a size that would wrap the offset is refused");
    CHECK(arena.refused == 3, "every refusal is counted");
    CHECK(arena.used == 0, "a refusal allocates nothing");
}

static void testArenaLifetimes(void)
{
    Arena arena;
    ArenaMark mark;
    uint8_t *first;
    uint8_t *again;

    Arena_Init(&arena, s_memory, sizeof(s_memory));
    Arena_Alloc(&arena, 10, 1);
    mark = Arena_Mark(&arena);
    first = (uint8_t *)Arena_Alloc(&arena, 100, 1);
    Arena_Rewind(&arena, mark);
    again = (uint8_t *)Arena_Alloc(&arena, 20, 1);

    CHECK(first == again, "rewinding to a mark releases what came after it");
    CHECK(arena.peak == 110, "the peak keeps the high-water mark across a rewind");
    Arena_Rewind(&arena, 200);
    CHECK(arena.used == 30, "rewinding to a mark beyond the used part changes nothing");
    Arena_Reset(&arena);
    CHECK(arena.used == 0 && arena.peak == 110, "a reset releases everything and keeps the peak");
}

static void testMem(void)
{
    uint8_t a[4] = { 1, 2, 3, 4 };
    uint8_t b[4] = { 0, 0, 0, 0 };

    Dc_memcpy(b, a, sizeof(a));
    CHECK(Dc_memcmp(a, b, sizeof(a)) == 0, "a copy compares equal");
    b[2] = 9;
    CHECK(Dc_memcmp(a, b, sizeof(a)) == -1, "a smaller first difference compares below");
    CHECK(Dc_memcmp(b, a, sizeof(a)) == 1, "a larger first difference compares above");
    CHECK(!Dc_memeq_constant_time(a, b, sizeof(a)) && Dc_memeq_constant_time(a, b, 2) &&
              Dc_memeq_constant_time(a, b, 0),
          "constant-time equality: unequal over the differing octet, equal before it and over none");
    Dc_memset(b, 7, 3);
    CHECK(b[0] == 7 && b[2] == 7 && b[3] == 4, "memset fills exactly n bytes");
    {
        uint8_t m[6] = { 1, 2, 3, 4, 5, 6 };

        Dc_memmove(m + 2, m, 4);
        CHECK(m[2] == 1 && m[5] == 4 && m[1] == 2, "memmove up over itself keeps the octets");
        Dc_memmove(m, m + 2, 4);
        CHECK(m[0] == 1 && m[3] == 4 && m[4] == 3, "and down over itself");
    }
    CHECK(Dc_strnlen("abc", 10) == 3, "strnlen counts up to the terminator");
    CHECK(Dc_strnlen("abcdef", 4) == 4, "strnlen stops at max");
    CHECK(Dc_streq("abc", "abc") && !Dc_streq("abc", "abd") && !Dc_streq("ab", "abc"), "streq");
}

static void testBstreamRead(void)
{
    static const uint8_t frame[] = {0x01, 0x34, 0x12};
    U_BStream bs;

    U_bstream_init_read(&bs, frame, sizeof(frame));
    CHECK(U_bstream_get_u8(&bs) == 0x01 && U_bstream_get_u16_le(&bs) == 0x1234 && bs.status == U_BSTREAM_OK,
          "a stream over const octets reads them");
    CHECK(U_bstream_get_u8(&bs) == 0 && bs.status == U_BSTREAM_READ_PAST_END, "and stops at their end");
}

static void testSstreamPut(void)
{
    char text[13];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_hex_u64(&ss, 0x0b57, 4, 0);
    U_sstream_put_char(&ss, ':');
    U_sstream_put_hex_u64(&ss, 0x4e20, 0, 1);
    U_sstream_put_strn(&ss, "-01xyz", 3);
    CHECK(ss.status == U_SSTREAM_OK && Dc_streq(text, "0b57:4E20-01"), "hex of a width and a case, a char, a slice");

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_hex_u64(&ss, 0, 0, 1);
    CHECK(Dc_streq(text, "0"), "0 is one digit");
    U_sstream_put_strn(&ss, "123456789012", 12);
    CHECK(ss.status == U_SSTREAM_ERR_NO_SPACE && Dc_streq(text, "0"), "a slice that does not fit is not written");
    U_sstream_put_char(&ss, 'x');
    CHECK(Dc_streq(text, "0"), "and the status stays");
}

static void testSstreamDeconzV2(void)
{
    char text[U_SSTREAM_MAC_ADDRESS_LEN + 1];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_mac_address(&ss, 0x000B57FFFE2A1B3Cull);
    CHECK(ss.status == U_SSTREAM_OK && Dc_streq(text, "00:0b:57:ff:fe:2a:1b:3c"), "a mac as deCONZ v2 writes it");
    U_sstream_init(&ss, text, sizeof(text) - 1);
    U_sstream_put_mac_address(&ss, 1);
    CHECK(ss.status == U_SSTREAM_ERR_NO_SPACE && U_sstream_pos(&ss) == 0, "and none where it does not fit");

    U_sstream_init_read(&ss, "3Cx", 3);
    CHECK(U_sstream_get_hex_byte(&ss) == 0x3c && U_sstream_pos(&ss) == 2, "two hex digits as an octet");
    CHECK(U_sstream_get_hex_byte(&ss) == 0 && U_sstream_pos(&ss) == 2 && ss.status == U_SSTREAM_OK,
          "none read where there is no digit, the status untouched, as deCONZ v2's");
}

static void testSstreamGet(void)
{
    const char *end;
    U_SStream ss;
    int err;

    U_sstream_init_read(&ss, "4E20,x", 6);
    CHECK(U_sstream_get_u64(&ss, 16) == 0x4e20 && U_sstream_pos(&ss) == 4 && ss.status == U_SSTREAM_OK,
          "hex digits read up to the first that is none");
    CHECK(U_sstream_get_u64(&ss, 16) == 0 && ss.status == U_SSTREAM_ERR_INVALID, "none at all is invalid");

    U_sstream_init_read(&ss, "18446744073709551615", 20);
    CHECK(U_sstream_get_u64(&ss, 10) == 0xffffffffffffffffULL && ss.status == U_SSTREAM_OK, "2^64 - 1 is read");
    U_sstream_init_read(&ss, "18446744073709551616", 20);
    CHECK(U_sstream_get_u64(&ss, 10) == 0 && ss.status == U_SSTREAM_ERR_RANGE && U_sstream_pos(&ss) == 20,
          "2^64 is out of range, its digits passed");

    U_sstream_init_read(&ss, "", 0);
    CHECK(ss.status == U_SSTREAM_OK && U_sstream_at_end(&ss), "empty text is a stream at its end");
    CHECK(U_sstream_get_u64(&ss, 10) == 0 && ss.status == U_SSTREAM_ERR_INVALID, "with no number in it");

    CHECK(U_strtou64("777", 2, 8, &end, &err) == 077 && err == 0 && *end == '7', "len bounds the digits");
    CHECK(U_strtou64("1", 1, 37, &end, &err) == 0 && err == 0x01, "a base past 36 reads nothing");
    CHECK(U_strtou64("zZ", 2, 36, &end, &err) == 35 * 36 + 35 && err == 0, "base 36 reads its letters, either case");
    CHECK(U_digit_value('f', 16) == 15 && U_digit_value('F', 16) == 15 && U_digit_value('8', 8) == -1 &&
          U_digit_value('g', 16) == -1 && U_digit_value('g', 17) == 16, "a digit's value in its base, either case");
}

static void testSplit(void)
{
    DcStr rest = DC_STR("20000,,auto");
    DcStr field;

    CHECK(DcStr_Split(&rest, ',', &field) && DcStr_Equal(field, DC_STR("20000")), "a field up to the separator");
    CHECK(DcStr_Split(&rest, ',', &field) && field.length == 0, "an empty one between two");
    CHECK(DcStr_Split(&rest, ',', &field) && DcStr_Equal(field, DC_STR("auto")) && !DcStr_Split(&rest, ',', &field),
          "the last, and then none");
    rest = DC_STR("");
    CHECK(DcStr_Split(&rest, ',', &field) && field.length == 0 && !DcStr_Split(&rest, ',', &field),
          "an empty text is one empty field");
    rest = DC_STR("a,");
    CHECK(DcStr_Split(&rest, ',', &field) && DcStr_Split(&rest, ',', &field) && field.length == 0 &&
          !DcStr_Split(&rest, ',', &field), "a separator at the end leaves an empty last field");
}

static void testUtf8(void)
{
    DcStr text = DC_STR("A\xc3\x85\xe2\x82\xac\xf0\x9f\x92\xa1\xc5" "D\xe0\x80");
    char out[8];
    U_SStream ss;
    int isWhole;

    CHECK(DcStr_Utf8Sequence(text, 0, &isWhole) == 1 && isWhole && DcStr_Utf8Sequence(text, 1, &isWhole) == 2 &&
          isWhole && DcStr_Utf8Sequence(text, 3, &isWhole) == 3 && isWhole && DcStr_Utf8Sequence(text, 6, &isWhole) == 4 &&
          isWhole, "well formed sequences of one to four octets");
    CHECK(DcStr_Utf8Sequence(text, 10, &isWhole) == 1 && !isWhole, "a lead without its continuation is one octet");
    CHECK(DcStr_Utf8Sequence(text, 12, &isWhole) == 1 && !isWhole && DcStr_Utf8Sequence(text, 13, &isWhole) == 1 &&
          !isWhole, "an overlong form is no sequence: E0 80, its maximal subpart E0 alone");
    CHECK(DcStr_Utf16Length(text) == 9 && DcStr_Utf16Length(DC_STR("")) == 0,
          "UTF-16 units: one a sequence, two of four octets, one an octet of none");

    U_sstream_init(&ss, out, sizeof(out));
    U_sstream_put_utf8(&ss, 0xc5);
    U_sstream_put_utf8(&ss, 0x20ac);
    CHECK(ss.status == U_SSTREAM_OK && Dc_streq(out, "\xc3\x85\xe2\x82\xac"), "code points written as UTF-8");
    U_sstream_init(&ss, out, sizeof(out));
    U_sstream_put_utf8(&ss, 0xd83d);
    U_sstream_put_utf8(&ss, 0x110000);
    CHECK(Dc_streq(out, "\xed\xa0\xbd\xef\xbf\xbd"), "a surrogate as three octets, as Duktape keeps one; past U+10FFFF U+FFFD");
}

static void testStr(void)
{
    DcStr mixed = DC_STR("dresden Elektronik");

    CHECK(mixed.length == 18 && DcStr_Equal(mixed, DcStr_Bounded("dresden Elektronik", 64)),
          "a literal's view and a terminated string's are the same text");
    CHECK(!DcStr_Equal(mixed, DC_STR("dresden elektronik")) &&
          DcStr_EqualCaseless(mixed, DC_STR("DRESDEN elektronik")) &&
          !DcStr_EqualCaseless(mixed, DC_STR("dresden elektroni")), "equal, and equal but for ASCII case");
    CHECK(DcStr_EqualText(mixed, "dresden Elektronik") && !DcStr_EqualText(mixed, "dresden") &&
              !DcStr_EqualText(mixed, "dresden Elektronik GmbH") && DcStr_EqualText(DC_STR(""), ""),
          "equal to a terminated string, neither shorter nor longer");
    {
        uint8_t octets[4];
        uint32_t count = 0;

        CHECK(DcStr_HexOctets(DC_STR("0a 0B-c"), octets, sizeof(octets), &count) == DC_OK && count == 3 &&
                  octets[0] == 0x00 && octets[1] == 0xa0 && octets[2] == 0xbc,
              "hex as QByteArray::fromHex reads it: other characters skipped, digits paired from the last");
        CHECK(DcStr_HexOctets(DC_STR("0102030405"), octets, sizeof(octets), &count) == DC_ERR_NO_SPACE &&
                  DcStr_HexOctets(DC_STR("undefined"), octets, sizeof(octets), &count) == DC_OK && count == 3 &&
                  octets[0] == 0x0d && octets[1] == 0xef && octets[2] == 0xed,
              "no more than room for; a script's undefined read as its digits d, e, f, e, d, as deCONZ v2's");
    }
    CHECK(DcStr_StartsWith(DC_STR("00:0b:57:ff:fe:2a:1b:3c-1"), DC_STR("00:0b:57:ff:fe:2a:1b:3c")) &&
          !DcStr_StartsWith(DC_STR("00:0b"), DC_STR("00:0b:57")) && DcStr_StartsWith(mixed, DC_STR("")),
          "starts with a prefix, never one longer than itself");
    CHECK(DcStr_Contains(DC_STR("Item.val = Attr.val"), DC_STR("Attr")) && !DcStr_Contains(DC_STR("Att"), DC_STR("Attr")) &&
          DcStr_Contains(DC_STR(""), DC_STR("")) && !DcStr_Contains(DC_STR("attr"), DC_STR("Attr")), "a word in a text, exactly");
    CHECK(DcStr_IndexOf(DC_STR("$N=16$r=1$p=1"), 0, DC_STR("$")) == 0 &&
              DcStr_IndexOf(DC_STR("$N=16$r=1$p=1"), 1, DC_STR("$")) == 5 &&
              DcStr_IndexOf(DC_STR("$N=16$r=1$p=1"), 0, DC_STR("$x")) == 13 &&
              DcStr_IndexOf(DC_STR("$N"), 5, DC_STR("$")) == 2 && DcStr_IndexOf(DC_STR("$N"), 2, DC_STR("$")) == 2,
          "a word's first index at or after from; the text's length for none, and from at or past its end");
    CHECK(DcStr_IndexOf(DC_STR("ab$"), 0, DC_STR("$")) == 2 && DcStr_IndexOf(DC_STR("ab"), 0, DC_STR("abc")) == 2 &&
              DcStr_IndexOf(DC_STR("ab"), 1, DC_STR("")) == 1,
          "a match at the last index; a word longer than the text not found; an empty word at from");
    CHECK(DcStr_Compare(DC_STR("a.json"), DC_STR("b.json")) < 0 && DcStr_Compare(DC_STR("ab"), DC_STR("a")) > 0 &&
          DcStr_Compare(DC_STR("a"), DC_STR("ab")) < 0 && DcStr_Compare(DC_STR("ab"), DC_STR("ab")) == 0 &&
          DcStr_Compare(DC_STR("\xc3"), DC_STR("z")) > 0, "texts ordered as strcmp orders them, octets unsigned");
    CHECK(DcStr_EndsWith(DC_STR("plug.json"), DC_STR(".json")) && !DcStr_EndsWith(DC_STR("json"), DC_STR(".json")) &&
          !DcStr_EndsWith(DC_STR("plug.ddb"), DC_STR(".json")), "ends with a suffix, never one longer than itself");
    CHECK(DcStr_Bounded("abc", 2).length == 2, "a terminated string is measured to max at most");
    testSplit();
    testUtf8();
}

static void testText(void)
{
    uint8_t name[DC_TEXT_SIZE(8)];
    uint8_t path[DC_TEXT_SIZE(200)];
    char big[200];
    DcStr got;

    CHECK(sizeof(name) == 10 && sizeof(path) == 203, "a field is its text, a prefix of one or two octets and a terminator");
    Dc_memset(name, 0, sizeof(name));
    CHECK(DC_TEXT_GET(name).length == 0 && DC_TEXT_GET(name).text[0] == '\0', "a zeroed field is the empty text");

    CHECK(DC_TEXT_SET(name, DC_STR("Kitchen")) == DC_OK, "a text that fits is set");
    got = DC_TEXT_GET(name);
    CHECK(got.length == 7 && Dc_streq(got.text, "Kitchen") && name[0] == 7, "and read back terminated, its length first");
    CHECK(DC_TEXT_SET(name, DC_STR("Livingroom")) == DC_ERR_NO_SPACE && Dc_streq(DC_TEXT_GET(name).text, "Kitchen"),
          "one too long is refused, the field as it was");
    CHECK(DC_TEXT_SET(name, DC_STR("8 octets")) == DC_OK && DC_TEXT_GET(name).length == 8, "the longest fits exactly");

    Dc_memset(big, 'a', sizeof(big));
    CHECK(DC_TEXT_SET(path, DcStr_Make(big, 200)) == DC_OK && path[0] == 0xc8 && path[1] == 1 &&
          DC_TEXT_GET(path).length == 200, "a length from 128 takes two octets of LEB128");

    name[0] = 9;
    CHECK(DC_TEXT_GET(name).length == 0, "a length past the field reads as empty");
    name[0] = 3;
    CHECK(DC_TEXT_GET(name).length == 0, "so does text without its terminator");
    name[0] = 0x80;
    CHECK(DC_TEXT_GET(name).length == 0, "and a prefix that does not end");
}

#define TEST_ATOM_SLOTS 8

static uint8_t s_atomPool[32];             /* the empty text, then 30 octets */
static uint32_t s_atomOffsets[TEST_ATOM_SLOTS / 2];
static uint16_t s_atomSlots[TEST_ATOM_SLOTS];

static void testAtoms(void)
{
    char longText[DC_ATOM_LENGTH_MAX + 1];
    DcAtomStats stats;
    DcAtoms atoms;
    DcAtom group = 0;
    DcAtom modelId = 0;
    DcAtom again = 0;
    DcAtom other = 0;

    CHECK(DcAtoms_Init(&atoms, s_atomPool, sizeof(s_atomPool), s_atomOffsets, s_atomSlots, 6, 0) == DC_ERR_INVALID &&
          DcAtoms_Init(&atoms, s_atomPool, 1, s_atomOffsets, s_atomSlots, TEST_ATOM_SLOTS, 0) == DC_ERR_INVALID,
          "slots that are no power of two, or a pool without room for the empty text, are refused");
    CHECK(DcAtoms_Init(&atoms, s_atomPool, sizeof(s_atomPool), s_atomOffsets, s_atomSlots, TEST_ATOM_SLOTS, 0) ==
          DC_OK, "a table of 8 slots: 3 atoms");

    CHECK(DcAtoms_Add(&atoms, DC_STR("config/group"), &group) == DC_OK && group == 1 &&
          DcAtoms_Add(&atoms, DC_STR("modelid"), &modelId) == DC_OK && modelId == 2, "new text takes the next id");
    CHECK(DcAtoms_Add(&atoms, DcStr_Bounded("config/group", 64), &again) == DC_OK && again == group,
          "text there already gives its id");
    CHECK(Dc_streq(DcAtoms_Text(&atoms, modelId).text, "modelid") && DcAtoms_Text(&atoms, modelId).length == 7,
          "an id reads back as its text, terminated");
    CHECK(DcAtoms_Find(&atoms, DC_STR("modelid"), &again) == DC_OK && again == modelId &&
          DcAtoms_Find(&atoms, DC_STR("modelId"), &again) == DC_ERR_NOT_FOUND, "found exactly, not but for case");

    CHECK(DcAtoms_Add(&atoms, DC_STR(""), &again) == DC_OK && again == 0 && DcAtoms_Text(&atoms, 0).length == 0 &&
          DcAtoms_Text(&atoms, 0).text[0] == '\0', "the empty text is atom 0");
    CHECK(DcAtoms_Text(&atoms, 3).length == 0 && DcAtoms_Text(&atoms, 4000).length == 0,
          "an id never given reads as the empty text");

    Dc_memset(longText, 'a', sizeof(longText));
    CHECK(DcAtoms_Add(&atoms, DcStr_Make(longText, sizeof(longText)), &again) == DC_ERR_INVALID,
          "text longer than an atom may be is refused");
    CHECK(DcAtoms_Add(&atoms, DC_STR("12345678901"), &again) == DC_ERR_NO_SPACE,
          "text the pool has no room for is refused");
    CHECK(DcAtoms_Add(&atoms, DC_STR("ep"), &other) == DC_OK && other == 3 &&
          DcAtoms_Add(&atoms, DC_STR("x"), &again) == DC_ERR_NO_SPACE, "and an atom past the table's ids");
    CHECK(DcAtoms_Add(&atoms, DC_STR("modelid"), &again) == DC_OK && again == modelId,
          "a full table still gives the ids it has");

    DcAtoms_Stats(&atoms, &stats);
    CHECK(stats.count == 3 && stats.refusedFull == 2 && stats.refusedLong == 1 && stats.poolUsed == 2 + 14 + 9 + 4,
          "the refusals are counted");
}

/* RFC 4648 §10's vectors, each way, and what a decode refuses and leaves. */
static void testBase64(void)
{
    static const char *const plain[] = {"", "f", "fo", "foo", "foob", "fooba", "foobar"};
    static const char *const coded[] = {"", "Zg==", "Zm8=", "Zm9v", "Zm9vYg==", "Zm9vYmE=", "Zm9vYmFy"};
    unsigned char text[U_BASE64_ENCODED_SIZE(6)];
    unsigned char octets[8];
    uint32_t agreed = 0;
    uint32_t length;
    uint32_t i;

    for (i = 0; i < 7; i++)
    {
        length = i;

        if (U_base64_encode(plain[i], length, text, sizeof(text), 0) == 1 && Dc_streq(coded[i], (const char *)text) &&
            U_base64_decode(coded[i], (unsigned)((length + 2) / 3 * 4), octets, sizeof(octets)) == (int)length &&
            Dc_memcmp(octets, plain[i], length) == 0)
            agreed++;
    }

    CHECK(agreed == 7, "RFC 4648's vectors encode and decode");
    CHECK(U_base64url_encode_no_padding("\xfb\xff", 2, (char *)text, U_BASE64_ENCODED_SIZE(2)) == 3 &&
              Dc_streq("-_8", (const char *)text),
          "base64url without padding: 2 octets, 3 characters of the URL alphabet");
    CHECK(U_base64url_encode_no_padding("foo", 3, (char *)text, U_BASE64_ENCODED_SIZE(3)) == 4 &&
              U_base64url_encode_no_padding("foo", 3, (char *)text, U_BASE64_ENCODED_SIZE(3) - 1) == 0,
          "3 octets, 4 characters; with less room than U_BASE64_ENCODED_SIZE, 0");
    CHECK(U_base64_encode("foob", 4, text, U_BASE64_ENCODED_SIZE(4), U_B64_FLAG_NO_EQUALS) == 1 &&
              Dc_streq("Zm9vYg", (const char *)text),
          "without padding");
    CHECK(U_base64_encode("\xfb\xff", 2, text, U_BASE64_ENCODED_SIZE(2), U_B64_FLAG_URL_ENC) == 1 &&
              Dc_streq("-_8=", (const char *)text),
          "in the URL alphabet");
    CHECK(U_base64_encode("foo", 3, text, U_BASE64_ENCODED_SIZE(3) - 1, 0) == 0, "no room for the terminator is refused");
    CHECK(U_base64_decode("Zm9v", 4, octets, 3) == 0, "nor for the decoded octets and theirs");
    CHECK(U_base64_decode("Zm9\xff", 4, octets, sizeof(octets)) == 0 &&
              U_base64_decode("Zm9\x80", 4, octets, sizeof(octets)) == 0,
          "an octet past 0x7f is refused, 0xff within the library's table");
    octets[0] = 0x55;
    CHECK(U_base64_decode("Zm9v", 4, octets, 0) == 0 && octets[0] == 0x55, "an outlen of 0 writes nothing");
    CHECK(U_base64_decode("Zm9", 3, octets, sizeof(octets)) == 2 && U_base64_decode("Z", 1, octets, sizeof(octets)) == 0,
          "padding is optional, a lone sixth is refused");
    CHECK(U_base64_decode("Zm*v", 4, octets, sizeof(octets)) == 0, "an octet outside the alphabet is refused");
    Dc_memset(octets, 0x55, sizeof(octets));
    CHECK(U_base64_decode("Zm9vYm*y", 8, octets, sizeof(octets)) == 0 && octets[0] == 0 && octets[1] != 'o' &&
              octets[2] != 'o',
          "a refused decode leaves none of the octets it decoded");
}

static int testSha1Is(const void *data, uint32_t length, const char *hex)
{
    uint8_t digest[DC_SHA1_SIZE];
    char text[DC_SHA1_SIZE * 2 + 1];
    U_SStream ss;
    DcSha1 sha;

    DcSha1_Init(&sha);
    DcSha1_Update(&sha, data, length);
    DcSha1_Final(&sha, digest);
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_hex(&ss, digest, DC_SHA1_SIZE);
    return ss.status == U_SSTREAM_OK && Dc_streq(hex, text);
}

/* draft-eastlake-fnv's offset bases and values of "a" and "foobar" */
static void testFnv1a(void)
{
    char hex[DC_FNV1A_HEX_LENGTH + 1];

    CHECK(DcFnv1a_32(DC_FNV1A_32_OFFSET, "", 0) == 0x811c9dc5u && DcFnv1a_32(DC_FNV1A_32_OFFSET, "a", 1) == 0xe40c292cu &&
              DcFnv1a_32(DC_FNV1A_32_OFFSET, "foobar", 6) == 0xbf9cf968u,
          "FNV-1a of 32 bits");
    CHECK(DcFnv1a_64(DC_FNV1A_64_OFFSET, "a", 1) == 0xaf63dc4c8601ec8cull &&
              DcFnv1a_64(DC_FNV1A_64_OFFSET, "foobar", 6) == 0x85944171f73967e8ull &&
              DcFnv1a_64(DcFnv1a_64(DC_FNV1A_64_OFFSET, "foo", 3), "bar", 3) == 0x85944171f73967e8ull,
          "FNV-1a of 64 bits, in parts as at once");
    DcFnv1a_Hex("a", 1, hex);
    CHECK(Dc_streq(hex, "af63dc4c8601ec8c789e3e398d3ff5ff"),
          "the two of the offset basis and its halves swapped, in hex");
}

/* FIPS 180's examples, a block boundary, and RFC 6455 §1.3's handshake. */
static void testSha1(void)
{
    static const char twoBlocks[] = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    static const char key[] = "dGhlIHNhbXBsZSBub25jZQ==258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    uint8_t thousand[1000];
    uint8_t digest[DC_SHA1_SIZE];
    unsigned char accept[U_BASE64_ENCODED_SIZE(DC_SHA1_SIZE)];
    uint32_t total = 0;
    uint32_t part;
    DcSha1 sha;
    uint32_t i;

    CHECK(testSha1Is("", 0, "DA39A3EE5E6B4B0D3255BFEF95601890AFD80709"), "of nothing");
    CHECK(testSha1Is("abc", 3, "A9993E364706816ABA3E25717850C26C9CD0D89D"), "of abc");
    CHECK(testSha1Is(twoBlocks, sizeof(twoBlocks) - 1, "84983E441C3BD26EBAAE4AA1F95129E5E54670F1"),
          "of 56 octets, whose padding takes a second block");
    Dc_memset(thousand, 'a', sizeof(thousand));
    DcSha1_Init(&sha);

    for (i = 0; total < 1000000u; i++)
    {
        part = 1 + (i * 37u) % sizeof(thousand);

        if (part > 1000000u - total)
            part = 1000000u - total;

        DcSha1_Update(&sha, thousand, part);
        total += part;
    }

    DcSha1_Final(&sha, digest);
    U_base64_encode(digest, DC_SHA1_SIZE, accept, sizeof(accept), 0);
    CHECK(Dc_streq("NKqXPNTE2qT2Husr260nMWU0AW8=", (const char *)accept), "of a million a, in parts of every length");
    DcSha1_Init(&sha);
    DcSha1_Update(&sha, key, sizeof(key) - 1);
    DcSha1_Final(&sha, digest);
    CHECK(U_base64_encode(digest, DC_SHA1_SIZE, accept, sizeof(accept), 0) == 1 &&
              Dc_streq("s3pPLMBiTxaQ9kYGzzhZRbK+xOo=", (const char *)accept),
          "RFC 6455's Sec-WebSocket-Accept");
}

int main(void)
{
    testArenaInit();
    testArenaAlignment();
    testArenaFull();
    testArenaLifetimes();
    testMem();
    testBstreamRead();
    testSstreamPut();
    testSstreamGet();
    testSstreamDeconzV2();
    testStr();
    testText();
    testAtoms();
    testBase64();
    testSha1();
    testFnv1a();
    return Harness_Finish("base");
}
