/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HARNESS_ATOMS_H
#define HARNESS_ATOMS_H

/* A suite's atom table, of the program's size and without a lock: made at the first
   call and kept for the suite's run, as the program keeps its own; atoms are never
   removed, so the suite's modules may share it in any order. */

#include "dc_atom.h"

DcAtoms *Harness_Atoms(void);

#endif /* HARNESS_ATOMS_H */
