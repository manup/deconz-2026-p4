/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HARNESS_H
#define HARNESS_H

/* The checks every suite uses (docs/internals/testing.md §2). A failed check is
   printed with its place and the suite goes on, so one run shows every failure. */

#define CHECK(cond, what) Harness_Check((cond) != 0, (what), __FILE__, __LINE__)

void Harness_Check(int isTrue, const char *what, const char *file, int line);
/* Prints the suite's summary; returns the process exit code, 0 when every check held. */
int Harness_Finish(const char *suite);

#endif /* HARNESS_H */
