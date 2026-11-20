/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_KEYS_H
#define REST_KEYS_H

/* The REST API's keys, legacy deCONZ's `auth` table (authorisation.cpp,
   rest_configuration.cpp's createUser): read whole at the start, a new one inserted, the
   table made with legacy's columns when zll.db has none. A key is a credential: it is
   compared here and written to the table, never logged nor read back out. Legacy writes
   lastusedate on every request; p4 writes it with the key only (a deviation,
   http-parity.md). The table and its reads are pure but for RestKeys_Read and _Write,
   which run on the store's thread. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "sql.h"

#define REST_KEYS_MAX 256
#define REST_KEY_TEXT_MAX 64            /* a key's text, terminated: legacy makes 10, a client may name one of 10 or more */
#define REST_KEY_TYPE_MAX 64            /* its devicetype */
#define REST_KEY_MADE_LENGTH 10         /* five random octets in upper-case hex, as legacy makes one */
#define REST_KEY_DATE_MAX 24

typedef struct RestKey
{
    char apikey[REST_KEY_TEXT_MAX];
    char devicetype[REST_KEY_TYPE_MAX];
    char createdate[REST_KEY_DATE_MAX];
} RestKey;

typedef struct RestKeys
{
    uint32_t count;
    RestKey keys[REST_KEYS_MAX];
    uint32_t refused;               /* rows read that did not fit */
} RestKeys;

/* 1 when key is one of keys, whole and exactly. */
int RestKeys_Has(const RestKeys *keys, DcStr key);

/* A key made of five random octets, as legacy's createUser makes one: out holds
   REST_KEY_MADE_LENGTH + 1. */
void RestKeys_Make(const uint8_t random[5], char *out);

/* key added with its devicetype and date: DC_ERR_NO_SPACE when the table is full or a
   text too long, DC_ERR_INVALID for an empty key. */
DcStatus RestKeys_Add(RestKeys *keys, DcStr key, DcStr devicetype, DcStr createdate);

/* Every key of the auth table into keys, which it empties first; none when there is no
   table. On the store's thread. */
DcStatus RestKeys_Read(SqlDb *db, RestKeys *keys);
/* key inserted into the auth table, made with legacy's columns when there is none; one
   there already is left. On the store's thread. */
DcStatus RestKeys_Write(SqlDb *db, const RestKey *key);

#endif /* REST_KEYS_H */
