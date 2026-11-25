/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* ru_maxrss is no POSIX name: each system shows it only beside its own */
#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#define _DEFAULT_SOURCE

#include <stdio.h>
#include <sys/resource.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#endif

#include "pl.h"

DcStatus Pl_ProcessMemory(uint64_t *resident, uint64_t *residentPeak)
{
    struct rusage usage;
#if defined(__APPLE__)
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
#else
    unsigned long pages;
    unsigned long residentPages;
    FILE *f;
    int found;
#endif

    *resident = 0;
    *residentPeak = 0;

    if (getrusage(RUSAGE_SELF, &usage) != 0)
        return DC_ERR_IO;

#if defined(__APPLE__)
    /* macOS counts ru_maxrss in bytes */
    *residentPeak = (uint64_t)usage.ru_maxrss;

    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) != KERN_SUCCESS)
        return DC_ERR_IO;

    *resident = info.resident_size;
#else
    /* Linux counts ru_maxrss in KiB, and the pages now in /proc/self/statm */
    *residentPeak = (uint64_t)usage.ru_maxrss * 1024u;
    f = fopen("/proc/self/statm", "r");

    if (!f)
        return DC_ERR_IO;

    found = fscanf(f, "%lu %lu", &pages, &residentPages);
    fclose(f);

    if (found != 2)
        return DC_ERR_IO;

    *resident = (uint64_t)residentPages * (uint64_t)sysconf(_SC_PAGESIZE);

    /* the kernel updates ru_maxrss behind statm: a peak is never below now */
    if (*residentPeak < *resident)
        *residentPeak = *resident;
#endif

    return DC_OK;
}
