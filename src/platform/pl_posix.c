/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#define _POSIX_C_SOURCE 200809L
/* realpath is XSI's, which glibc declares only when asked */
#define _XOPEN_SOURCE 700
/* O_NOFOLLOW is POSIX's, but macOS shows it only beside its own names */
#define _DARWIN_C_SOURCE

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "pl.h"

/* SIGUSR1 carries Pl_SignalRelease: it is blocked like the stop signals, so only the waiter sees it */
static void plStopSignals(sigset_t *set)
{
    sigemptyset(set);
    sigaddset(set, SIGINT);
    sigaddset(set, SIGTERM);
    sigaddset(set, SIGUSR1);
}

uint64_t Pl_MonotonicMs(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;

    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

uint64_t Pl_WallClockMs(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_REALTIME, &ts) != 0 || ts.tv_sec < 0)
        return 0;

    return (uint64_t)ts.tv_sec * 1000 + (uint64_t)ts.tv_nsec / 1000000;
}

/* localtime_r against gmtime_r, field by field, as tm_gmtoff is not POSIX */
DcStatus Pl_UtcOffset(int64_t utcS, int32_t *offsetS)
{
    time_t t = (time_t)utcS;
    struct tm local;
    struct tm utc;
    int64_t days;

    tzset();

    if (!localtime_r(&t, &local) || !gmtime_r(&t, &utc))
        return DC_ERR_INVALID;

    /* the two dates are a day apart at most: across a year's end their day of the year is not */
    days = local.tm_yday - utc.tm_yday;

    if (local.tm_year > utc.tm_year)
        days = 1;
    else if (local.tm_year < utc.tm_year)
        days = -1;

    *offsetS = (int32_t)(days * 86400 + (local.tm_hour - utc.tm_hour) * 3600 + (local.tm_min - utc.tm_min) * 60 +
                         (local.tm_sec - utc.tm_sec));
    return DC_OK;
}

void Pl_TimeZoneName(char *out, uint32_t cap)
{
    char link[256];
    const char *zone = getenv("TZ");
    const char *at;
    ssize_t length;

    if (cap == 0)
        return;

    out[0] = '\0';

    /* TZ as ":Europe/Berlin" or "Europe/Berlin", a name of the database */
    if (zone && zone[0] == ':')
        zone++;

    if (!zone || zone[0] == '\0' || !strchr(zone, '/'))
    {
        zone = "Etc/UTC";
        length = readlink("/etc/localtime", link, sizeof(link) - 1);

        if (length > 0)
        {
            link[length] = '\0';
            at = strstr(link, "zoneinfo/");

            if (at)
                zone = at + 9;
        }
    }

    strncpy(out, zone, cap - 1);
    out[cap - 1] = '\0';
}

/* /dev/urandom, which every POSIX target has: getentropy() is not declared under _POSIX_C_SOURCE everywhere */
DcStatus Pl_Entropy(uint8_t *out, uint32_t len)
{
    FILE *f;
    size_t got;

    f = fopen("/dev/urandom", "rb");

    if (!f)
        return DC_ERR_IO;

    got = fread(out, 1, len, f);
    fclose(f);

    if (got != len)
        return DC_ERR_IO;

    return DC_OK;
}

#define PL_DATA_SUFFIX "/dresden-elektronik/deCONZ"

static DcStatus plJoin(char *out, uint32_t cap, const char *a, const char *b)
{
    size_t lenA = strlen(a);
    size_t lenB = strlen(b);

    if (lenA + lenB + 1 > cap)
        return DC_ERR_NO_SPACE;

    memcpy(out, a, lenA);
    memcpy(out + lenA, b, lenB + 1);
    return DC_OK;
}

static int plIsDir(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

DcStatus Pl_DataDir(char *out, uint32_t cap)
{
    const char *home = getenv("HOME");
#if !defined(__APPLE__)
    static const char *const deconzV2Dirs[] = {
        "/.local/share/data/dresden-elektronik/deCONZ", "/.local/share/dresden-elektronik/deCONZ", "/.local/share/deCONZ"
    };
    const char *xdg = getenv("XDG_DATA_HOME");
    size_t i;
#endif

    if (!home || home[0] == '\0')
        return DC_ERR_NOT_FOUND;

#if defined(__APPLE__)
    if (plJoin(out, cap, home, "/Library/Application Support" PL_DATA_SUFFIX) != DC_OK)
        return DC_ERR_NO_SPACE;

    return DC_OK;
#else
    for (i = 0; i < sizeof(deconzV2Dirs) / sizeof(deconzV2Dirs[0]); i++)
    {
        if (plJoin(out, cap, home, deconzV2Dirs[i]) == DC_OK && plIsDir(out))
            return DC_OK;
    }

    if (xdg && xdg[0] == '/')
        return plJoin(out, cap, xdg, PL_DATA_SUFFIX);

    return plJoin(out, cap, home, "/.local/share" PL_DATA_SUFFIX);
#endif
}

DcStatus Pl_DdfRoot(char *out, uint32_t cap)
{
#ifdef __linux__
    static const char root[] = "/usr/share/deCONZ/devices";

    if (cap < sizeof(root))
        return DC_ERR_NO_SPACE;

    memcpy(out, root, sizeof(root));
    return DC_OK;
#else
    (void)out;
    (void)cap;
    return DC_ERR_NOT_FOUND;
#endif
}

DcStatus Pl_MakeDirs(const char *path)
{
    char partial[1024];
    size_t len = strlen(path);
    size_t i;

    if (len == 0 || len >= sizeof(partial))
        return DC_ERR_INVALID;

    memcpy(partial, path, len + 1);

    /* every prefix that ends before a separator, then the whole path */
    for (i = 1; i <= len; i++)
    {
        if (partial[i] != '/' && partial[i] != '\0')
            continue;

        partial[i] = '\0';

        if (!plIsDir(partial) && mkdir(partial, 0700) != 0 && errno != EEXIST)
            return DC_ERR_IO;

        partial[i] = path[i];
    }

    return DC_OK;
}

DcStatus Pl_ReadFile(const char *path, uint8_t *out, uint32_t cap, uint32_t *length)
{
    FILE *file = fopen(path, "rb");
    size_t got;
    int isEnd;
    int isError;

    if (!file)
        return DC_ERR_NOT_FOUND;

    got = fread(out, 1, cap, file);
    isError = ferror(file);
    isEnd = got < cap || fgetc(file) == EOF;
    fclose(file);

    if (isError)
        return DC_ERR_IO;

    if (!isEnd)
        return DC_ERR_NO_SPACE;

    *length = (uint32_t)got;
    return DC_OK;
}

DcStatus Pl_WriteFile(const char *path, const uint8_t *data, uint32_t length, int isPrivate)
{
    static const char suffix[] = ".new";
    char temporary[PL_PATH_MAX];
    size_t pathLength = strlen(path);
    uint32_t done = 0;
    mode_t mode = 0644;
    ssize_t n;
    int fd;

    if (pathLength + sizeof(suffix) > sizeof(temporary))
        return DC_ERR_NO_SPACE;

    memcpy(temporary, path, pathLength);
    memcpy(temporary + pathLength, suffix, sizeof(suffix));
    if (isPrivate)
        mode = 0600;

    fd = open(temporary, O_WRONLY | O_CREAT | O_TRUNC, mode);

    if (fd < 0)
        return DC_ERR_IO;

    /* a file left from a write that broke off keeps its own mode through O_CREAT */
    if (fchmod(fd, mode) != 0)
    {
        close(fd);
        unlink(temporary);
        return DC_ERR_IO;
    }

    while (done < length)
    {
        n = write(fd, data + done, length - done);

        if (n < 0 && errno == EINTR)
            continue;

        if (n <= 0)
            break;

        done += (uint32_t)n;
    }

    if (done != length || fsync(fd) != 0)
    {
        close(fd);
        unlink(temporary);
        return DC_ERR_IO;
    }

    if (close(fd) != 0 || rename(temporary, path) != 0)
    {
        unlink(temporary);
        return DC_ERR_IO;
    }

    return DC_OK;
}

DcStatus Pl_DirOpen(PlDir *dir, const char *path)
{
    size_t len = strlen(path);

    dir->handle = 0;

    if (len >= sizeof(dir->path))
        return DC_ERR_NOT_FOUND;

    memcpy(dir->path, path, len + 1);
    dir->handle = opendir(path);

    if (!dir->handle)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

DcStatus Pl_DirNext(PlDir *dir, char *name, uint32_t cap, int *isDirectory)
{
    char full[PL_PATH_MAX];
    struct dirent *entry;
    size_t len;

    if (!dir->handle)
        return DC_ERR_NOT_FOUND;

    for (;;)
    {
        entry = readdir((DIR *)dir->handle);

        if (!entry)
            return DC_ERR_NOT_FOUND;

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;

        len = strlen(entry->d_name);

        if (len >= cap || snprintf(full, sizeof(full), "%s/%s", dir->path, entry->d_name) >= (int)sizeof(full))
            return DC_ERR_NO_SPACE;

        memcpy(name, entry->d_name, len + 1);
        *isDirectory = plIsDir(full);
        return DC_OK;
    }
}

void Pl_DirClose(PlDir *dir)
{
    if (dir->handle)
        closedir((DIR *)dir->handle);

    dir->handle = 0;
}

DcStatus Pl_FileCreate(PlFile *file, const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);

    file->handle = fd;
    if (fd < 0)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus Pl_FileOpen(PlFile *file, const char *path)
{
    int fd = open(path, O_RDONLY);

    file->handle = fd;
    if (fd < 0)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

DcStatus Pl_FileRead(PlFile *file, uint8_t *out, uint32_t cap, uint32_t *count)
{
    ssize_t n;

    *count = 0;

    n = read((int)file->handle, out, cap);

    while (n < 0 && errno == EINTR)
        n = read((int)file->handle, out, cap);

    if (n < 0)
        return DC_ERR_IO;

    *count = (uint32_t)n;
    return DC_OK;
}

DcStatus Pl_FileWrite(PlFile *file, const uint8_t *data, uint32_t length)
{
    uint32_t done = 0;
    ssize_t n;

    while (done < length)
    {
        n = write((int)file->handle, data + done, length - done);

        if (n < 0 && errno == EINTR)
            continue;

        if (n <= 0)
            return DC_ERR_IO;

        done += (uint32_t)n;
    }

    return DC_OK;
}

DcStatus Pl_FileSize(PlFile *file, uint64_t *size)
{
    struct stat st;

    *size = 0;

    if (fstat((int)file->handle, &st) != 0)
        return DC_ERR_IO;

    *size = (uint64_t)st.st_size;
    return DC_OK;
}

DcStatus Pl_FileSync(PlFile *file)
{
    if (fsync((int)file->handle) != 0)
        return DC_ERR_IO;

    return DC_OK;
}

void Pl_FileClose(PlFile *file)
{
    if (file->handle >= 0)
        close((int)file->handle);

    file->handle = -1;
}

DcStatus Pl_FileRename(const char *from, const char *to)
{
    if (rename(from, to) == 0)
        return DC_OK;

    if (errno == ENOENT)
        return DC_ERR_NOT_FOUND;

    return DC_ERR_IO;
}

DcStatus Pl_FileRemove(const char *path)
{
    if (unlink(path) == 0)
        return DC_OK;

    if (errno == ENOENT)
        return DC_ERR_NOT_FOUND;

    return DC_ERR_IO;
}

static void plFileInfo(const struct stat *st, PlFileInfo *info)
{
    info->kind = PL_FILE_OTHER;

    if (S_ISREG(st->st_mode))
        info->kind = PL_FILE_REGULAR;
    else if (S_ISDIR(st->st_mode))
        info->kind = PL_FILE_DIRECTORY;

    info->size = (uint64_t)st->st_size;
    info->id = (uint64_t)st->st_ino;
#if defined(__APPLE__)
    info->changedNs = (uint64_t)st->st_ctimespec.tv_sec * 1000000000u + (uint64_t)st->st_ctimespec.tv_nsec;
#else
    info->changedNs = (uint64_t)st->st_ctim.tv_sec * 1000000000u + (uint64_t)st->st_ctim.tv_nsec;
#endif
}

DcStatus Pl_RealPath(const char *path, char *out, uint32_t cap)
{
    char real[PATH_MAX];
    size_t len;

    if (cap > 0)
        out[0] = '\0';

    if (!realpath(path, real))
        return DC_ERR_NOT_FOUND;

    len = strlen(real);

    if (len >= cap)
        return DC_ERR_NO_SPACE;

    memcpy(out, real, len + 1);
    return DC_OK;
}

DcStatus Pl_FileOpenRegular(PlFile *file, const char *path, PlFileInfo *info)
{
    struct stat st;
    int fd;

    file->handle = -1;
    memset(info, 0, sizeof(*info));

    if (lstat(path, &st) != 0)
        return DC_ERR_NOT_FOUND;

    plFileInfo(&st, info);

    if (info->kind != PL_FILE_REGULAR)
        return DC_ERR_INVALID;

    fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);

    if (fd < 0)
        return DC_ERR_NOT_FOUND;

    /* the file may have been replaced since lstat: what was opened is what counts */
    if (fstat(fd, &st) != 0)
    {
        close(fd);
        return DC_ERR_NOT_FOUND;
    }

    plFileInfo(&st, info);

    if (info->kind != PL_FILE_REGULAR)
    {
        close(fd);
        return DC_ERR_INVALID;
    }

    file->handle = fd;
    return DC_OK;
}

DcStatus Pl_FilePath(PlFile *file, char *out, uint32_t cap)
{
#if defined(__APPLE__)
    char real[PATH_MAX];
#else
    char link[32];
    char real[PATH_MAX];
    ssize_t got;
#endif
    size_t len;

    if (cap > 0)
        out[0] = '\0';

#if defined(__APPLE__)
    if (fcntl((int)file->handle, F_GETPATH, real) == -1)
        return DC_ERR_NOT_FOUND;
#else
    snprintf(link, sizeof(link), "/proc/self/fd/%d", (int)file->handle);
    got = readlink(link, real, sizeof(real) - 1);

    if (got < 0)
        return DC_ERR_NOT_FOUND;

    real[got] = '\0';
#endif

    len = strlen(real);

    if (len >= cap)
        return DC_ERR_NO_SPACE;

    memcpy(out, real, len + 1);
    return DC_OK;
}

DcStatus Pl_LibraryOpen(PlLibrary *out, const char *path)
{
    out->handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);

    if (!out->handle)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

/* POSIX gives an object pointer, which C99 does not convert to a function pointer: copied as octets */
PlFunction Pl_LibraryFunction(const PlLibrary *library, const char *name)
{
    PlFunction function = 0;
    void *symbol;

    if (!library->handle)
        return 0;

    symbol = dlsym(library->handle, name);

    if (symbol)
        memcpy(&function, &symbol, sizeof(function));

    return function;
}

void Pl_LibraryClose(PlLibrary *library)
{
    if (library->handle)
        dlclose(library->handle);

    library->handle = 0;
}

DcStatus Pl_ConsoleWrite(const char *text, uint32_t len)
{
    uint32_t done = 0;
    ssize_t n;

    while (done < len)
    {
        n = write(STDERR_FILENO, text + done, len - done);

        if (n < 0 && errno == EINTR)
            continue;

        if (n <= 0)
            return DC_ERR_IO;

        done += (uint32_t)n;
    }

    return DC_OK;
}

DcStatus Pl_SignalsInit(void)
{
    sigset_t set;

    plStopSignals(&set);

    if (pthread_sigmask(SIG_BLOCK, &set, 0) != 0)
        return DC_ERR_IO;

    return DC_OK;
}

PlSignal Pl_SignalWait(void)
{
    sigset_t set;
    int sig;

    plStopSignals(&set);

    if (sigwait(&set, &sig) != 0)
        return PL_SIGNAL_ERROR;

    if (sig == SIGINT)
        return PL_SIGNAL_INTERRUPT;

    if (sig == SIGTERM)
        return PL_SIGNAL_TERMINATE;

    return PL_SIGNAL_RELEASE;
}

void Pl_SignalRelease(void)
{
    kill(getpid(), SIGUSR1);
}
