/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* pthread_setname_np is the platforms' own: glibc declares it with _GNU_SOURCE */
#ifdef __linux__
#define _GNU_SOURCE
#endif

#include <pthread.h>
#include "u_threads_ex.h"

int U_thread_set_name_self(const char *name)
{
#if defined(__APPLE__)
    return pthread_setname_np(name) == 0;
#elif defined(__linux__)
    return pthread_setname_np(pthread_self(), name) == 0;
#else
    (void)name;
    return 0;
#endif
}
