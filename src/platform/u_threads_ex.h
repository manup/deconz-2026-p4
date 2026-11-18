/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef U_THREADS_EX_H
#define U_THREADS_EX_H

/* Additions to u_threads (vendor/u_threads) this tree needs, in the library's own
   conventions: U_ names, 1 for success; the library itself is not edited. */

#include "u_threads.h"

/* Names the calling thread, as debuggers and process lists show it; on macOS a
   thread can name only itself, so every platform does it this way. 0 when the
   platform cannot. */
int U_thread_set_name_self(const char *name);

#endif /* U_THREADS_EX_H */
