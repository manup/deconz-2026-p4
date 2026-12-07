/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PL_H
#define PL_H

/* The platform layer: the only code that calls the operating system or the C
   library. A target is chosen by the file the
   build links: pl_posix.c (Linux, macOS, the BSDs) or pl_win32.c.

   Threads are u_threads' (vendor/u_threads), not this layer's. */

#include <stdint.h>
#include "dc_status.h"

typedef enum PlSignal
{
    PL_SIGNAL_INTERRUPT = 1,    /* SIGINT, Ctrl-C */
    PL_SIGNAL_TERMINATE = 2,    /* SIGTERM, a service manager stopping the process */
    PL_SIGNAL_RELEASE = 3,      /* Pl_SignalRelease() */
    PL_SIGNAL_ERROR = 4         /* the wait itself failed */
} PlSignal;

/* Milliseconds from an arbitrary start; never goes back, never wraps. */
uint64_t Pl_MonotonicMs(void);

/* The wall clock: milliseconds since 1970-01-01T00:00:00Z; 0 when the system has none.
   It may jump; nothing is timed by it. */
uint64_t Pl_WallClockMs(void);

/* The system's time zone at utcS, seconds since 1970-01-01T00:00:00Z: how far its local
   time is ahead of UTC, in seconds, daylight saving time included; DC_ERR_UNSUPPORTED
   where the platform tells none. */
DcStatus Pl_UtcOffset(int64_t utcS, int32_t *offsetS);

/* The system's time zone's name, as "Europe/Berlin", terminated into out: TZ's, else the
   zone /etc/localtime links to; "Etc/UTC" where it tells none. */
void Pl_TimeZoneName(char *out, uint32_t cap);

/* The process's resident memory now and at its most, in bytes, as the system counts
   them: its pages in RAM, the program's own static storage among them as it is used. */
DcStatus Pl_ProcessMemory(uint64_t *resident, uint64_t *residentPeak);

/* Fills out with len bytes from the operating system's secure random source, all of them or
   none: DC_ERR_IO when it could not. */
DcStatus Pl_Entropy(uint8_t *out, uint32_t len);

/* The directory legacy deCONZ keeps its data in, zll.db among it, as it would find it:
   on macOS ~/Library/Application Support/dresden-elektronik/deCONZ; on Linux the first
   of legacy's three places under ~/.local/share that exists, else
   $XDG_DATA_HOME (or ~/.local/share)/dresden-elektronik/deCONZ. DC_ERR_NO_SPACE when
   it does not fit cap with its terminator. */
DcStatus Pl_DataDir(char *out, uint32_t cap);
/* Where legacy deCONZ's own DDFs are installed: /usr/share/deCONZ/devices on Linux.
   DC_ERR_NOT_FOUND where that depends on where the application lies (macOS, Windows),
   which this program does not know: --ddf-root names it there. */
DcStatus Pl_DdfRoot(char *out, uint32_t cap);
/* Makes the directory path and those above it that are missing. */
DcStatus Pl_MakeDirs(const char *path);

#define PL_PATH_MAX 1024

/* dir/name into out, terminated: name alone when dir is empty, dir alone when name
   is. DC_ERR_NO_SPACE, out empty, when it does not fit cap. */
DcStatus Pl_PathJoin(char *out, uint32_t cap, const char *dir, const char *name);

/* A directory being listed: the caller's struct, opened, read entry by entry, closed. */
typedef struct PlDir
{
    void *handle;
    char path[PL_PATH_MAX];
} PlDir;

/* The whole file at path into out and its length: DC_ERR_NOT_FOUND when it cannot be
   opened, DC_ERR_NO_SPACE when it is longer than cap, DC_ERR_IO when reading fails. */
DcStatus Pl_ReadFile(const char *path, uint8_t *out, uint32_t cap, uint32_t *length);
/* length octets of data as the whole file at path, all of them or none: written beside it
   and renamed over it, so a reader sees the old file or the new. isPrivate: readable by
   the user alone (0600), for a key. DC_ERR_NO_SPACE when path and its suffix do not fit
   PL_PATH_MAX, DC_ERR_IO when writing fails. */
DcStatus Pl_WriteFile(const char *path, const uint8_t *data, uint32_t length, int isPrivate);
/* DC_ERR_NOT_FOUND when path is no directory that can be read. */
DcStatus Pl_DirOpen(PlDir *dir, const char *path);
/* The next entry, "." and ".." left out, in the system's order: DC_OK with its name and
   whether it is a directory; DC_ERR_NOT_FOUND when there are no more; DC_ERR_NO_SPACE for
   a name longer than cap, which is skipped. */
DcStatus Pl_DirNext(PlDir *dir, char *name, uint32_t cap, int *isDirectory);
void Pl_DirClose(PlDir *dir);

/* A file read or written in pieces: the caller's struct, its handle -1 while closed. */
typedef struct PlFile
{
    intptr_t handle;
} PlFile;

/* A new file at path to write, readable by all, writable by the user (0644): DC_ERR_IO
   when it cannot be made, one there already among the reasons. */
DcStatus Pl_FileCreate(PlFile *file, const char *path);
/* The file at path to read: DC_ERR_NOT_FOUND when it cannot be opened. */
DcStatus Pl_FileOpen(PlFile *file, const char *path);
/* Up to cap octets into out and their count, 0 at the file's end; DC_ERR_IO when reading fails. */
DcStatus Pl_FileRead(PlFile *file, uint8_t *out, uint32_t cap, uint32_t *count);
/* All length octets of data at the file's end; DC_ERR_IO when any is not written. */
DcStatus Pl_FileWrite(PlFile *file, const uint8_t *data, uint32_t length);
/* Its size as it is now; DC_ERR_IO when it cannot be told. */
DcStatus Pl_FileSize(PlFile *file, uint64_t *size);
/* What was written, on the disk before it returns; DC_ERR_IO when it is not. */
DcStatus Pl_FileSync(PlFile *file);
/* Closed, its handle -1; a file closed already is left. */
void Pl_FileClose(PlFile *file);
/* The file at from moved to to, over any there, at once as a reader sees it, both on one
   file system; DC_ERR_NOT_FOUND when from is not there, DC_ERR_IO when it cannot be moved. */
DcStatus Pl_FileRename(const char *from, const char *to);
/* The file at path removed; DC_ERR_NOT_FOUND when none is there, DC_ERR_IO when it cannot be. */
DcStatus Pl_FileRemove(const char *path);

typedef enum PlFileKind
{
    PL_FILE_REGULAR = 0,
    PL_FILE_DIRECTORY = 1,
    PL_FILE_OTHER = 2               /* a pipe, a device, a socket */
} PlFileKind;

typedef struct PlFileInfo
{
    PlFileKind kind;
    uint64_t size;
    uint64_t changedNs;             /* its last change, of content or status, in nanoseconds since 1970; no one sets it back */
    uint64_t id;                    /* its number on its file system: a file put in its place has another */
} PlFileInfo;

/* path absolute, every link, "." and ".." in it resolved: DC_ERR_NOT_FOUND when nothing is
   there, DC_ERR_NO_SPACE, out empty, when it does not fit cap. */
DcStatus Pl_RealPath(const char *path, char *out, uint32_t cap);
/* The file at path to read when it is a regular one, a link at its end not followed and a
   pipe never waited on: DC_OK with its info; DC_ERR_INVALID, nothing left open, for any
   other kind, info's kind saying which; DC_ERR_NOT_FOUND when nothing can be opened. */
DcStatus Pl_FileOpenRegular(PlFile *file, const char *path, PlFileInfo *info);
/* The path an open file has now, absolute, its links resolved, whatever path it was opened
   by: DC_ERR_NOT_FOUND when the system cannot tell, DC_ERR_NO_SPACE, out empty, when it
   does not fit cap. */
DcStatus Pl_FilePath(PlFile *file, char *out, uint32_t cap);

/* Numbers for the DDF JavaScript, the C library's behind this layer
   (pl_math.c, the same on every platform). Decimal text is read and written in the C
   locale: this program never calls setlocale. */
double Pl_Pow(double x, double y);
double Pl_Log10(double x);
double Pl_Atan(double x);
/* The angle of (x, y) from the x axis, -pi to pi; y first, as atan2 takes them. */
double Pl_Atan2(double y, double x);
double Pl_Cbrt(double x);
/* The natural logarithm. */
double Pl_Log(double x);
/* sqrt(x * x + y * y), without overflow on the way. */
double Pl_Hypot(double x, double y);
double Pl_Sqrt(double x);
double Pl_Sin(double x);
double Pl_Cos(double x);
double Pl_Asin(double x);
double Pl_Acos(double x);
double Pl_Floor(double x);
double Pl_Ceil(double x);
double Pl_Fmod(double x, double y);         /* the sign of x, as JavaScript's % */
double Pl_Infinity(void);
/* The shortest decimal digits that read back as value, finite and above 0: d1..dk into
   out, not terminated, and n with value = 0.d1..dk x 10^n (ECMA-262 9.8.1's k and n).
   DC_ERR_INVALID for 0, a negative value, infinity or NaN. */
DcStatus Pl_ShortestDigits(double value, char *out, uint32_t cap, uint32_t *count, int32_t *exponent);
/* A decimal number at the start of text, as strtod reads one, without hex or infinity:
   DC_OK, the value and how many octets it took; DC_ERR_INVALID when none starts there. */
DcStatus Pl_ParseDecimal(const char *text, uint32_t length, double *out, uint32_t *used);

/* A shared library opened at run time, for an external one that is optional, as
   OpenSSL is: the caller's struct. A function is looked up by name, as the library exports it. */
typedef struct PlLibrary
{
    void *handle;
} PlLibrary;

typedef void (*PlFunction)(void);

/* The library at path, a file name or a full path as the system's loader takes it:
   DC_ERR_NOT_FOUND when it cannot be loaded. */
DcStatus Pl_LibraryOpen(PlLibrary *out, const char *path);
/* The function name exports, or 0; cast to its own type by the caller. */
PlFunction Pl_LibraryFunction(const PlLibrary *library, const char *name);
void Pl_LibraryClose(PlLibrary *library);

/* Writes to the standard error stream, all of it or nothing. */
DcStatus Pl_ConsoleWrite(const char *text, uint32_t len);

/* Before any thread starts: from then on the stop signals reach only Pl_SignalWait. */
DcStatus Pl_SignalsInit(void);
/* Blocks the calling thread until a stop signal or a Pl_SignalRelease(). */
PlSignal Pl_SignalWait(void);
/* Makes a Pl_SignalWait return PL_SIGNAL_RELEASE; callable from any thread. */
void Pl_SignalRelease(void);

#endif /* PL_H */
