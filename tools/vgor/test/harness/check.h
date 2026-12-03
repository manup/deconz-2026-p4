/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CHECK_H
#define CHECK_H

/* vgor's suites: a check that fails says where and what, a suite ends with its count and
   its exit status. Written through the platform layer. */

#include <stdint.h>
#include "dc_str.h"

#define CHECK(isTrue, what) Check_That((isTrue) != 0, (what), __FILE__, __LINE__)

void Check_That(int isTrue, const char *what, const char *file, int line);
/* 0 when every check held, 1 when one failed. */
int Check_Finish(const char *suite);

/* The file at path, under the tree's root the build names, into out. */
int Check_ReadFile(const char *path, uint8_t *out, uint32_t cap, uint32_t *length);

/* A case of the format's conformance files: its name and its file's octets. */
typedef struct CheckCase
{
    DcStr name;
    const uint8_t *octets;
    uint32_t length;
} CheckCase;

#define CHECK_CASES_MAX 128
#define CHECK_CASES_SIZE (64u * 1024u)

typedef struct CheckCases
{
    char text[CHECK_CASES_SIZE];
    uint8_t octets[CHECK_CASES_SIZE];
    CheckCase cases[CHECK_CASES_MAX];
    uint32_t count;
} CheckCases;

/* The cases of a conformance file of docs/formats/graphics/conformance/, by its name. */
int Check_Cases(const char *name, CheckCases *cases);

#endif /* CHECK_H */
