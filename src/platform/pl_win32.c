/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Windows is first tier, but this port is a stub until a Windows
   toolchain is on the bench: every call answers DC_ERR_UNSUPPORTED or its neutral
   value. */

#include "pl.h"

uint64_t Pl_MonotonicMs(void)
{
    return 0;
}

uint64_t Pl_WallClockMs(void)
{
    return 0;
}

DcStatus Pl_UtcOffset(int64_t utcS, int32_t *offsetS)
{
    (void)utcS;
    *offsetS = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_ProcessMemory(uint64_t *resident, uint64_t *residentPeak)
{
    *resident = 0;
    *residentPeak = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_Entropy(uint8_t *out, uint32_t len)
{
    (void)out;
    (void)len;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_DataDir(char *out, uint32_t cap)
{
    (void)out;
    (void)cap;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_DdfRoot(char *out, uint32_t cap)
{
    (void)out;
    (void)cap;
    return DC_ERR_NOT_FOUND;
}

DcStatus Pl_MakeDirs(const char *path)
{
    (void)path;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_ReadFile(const char *path, uint8_t *out, uint32_t cap, uint32_t *length)
{
    (void)path;
    (void)out;
    (void)cap;
    (void)length;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_WriteFile(const char *path, const uint8_t *data, uint32_t length, int isPrivate)
{
    (void)path;
    (void)data;
    (void)length;
    (void)isPrivate;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileCreate(PlFile *file, const char *path)
{
    (void)path;
    file->handle = -1;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileOpen(PlFile *file, const char *path)
{
    (void)path;
    file->handle = -1;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileRead(PlFile *file, uint8_t *out, uint32_t cap, uint32_t *count)
{
    (void)file;
    (void)out;
    (void)cap;
    *count = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileWrite(PlFile *file, const uint8_t *data, uint32_t length)
{
    (void)file;
    (void)data;
    (void)length;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileSize(PlFile *file, uint64_t *size)
{
    (void)file;
    *size = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileSync(PlFile *file)
{
    (void)file;
    return DC_ERR_UNSUPPORTED;
}

void Pl_FileClose(PlFile *file)
{
    file->handle = -1;
}

DcStatus Pl_FileRename(const char *from, const char *to)
{
    (void)from;
    (void)to;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileRemove(const char *path)
{
    (void)path;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_RealPath(const char *path, char *out, uint32_t cap)
{
    (void)path;

    if (cap > 0)
        out[0] = '\0';

    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FileOpenRegular(PlFile *file, const char *path, PlFileInfo *info)
{
    (void)path;
    file->handle = -1;
    info->kind = PL_FILE_OTHER;
    info->size = 0;
    info->changedNs = 0;
    info->id = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_FilePath(PlFile *file, char *out, uint32_t cap)
{
    (void)file;

    if (cap > 0)
        out[0] = '\0';

    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_DirOpen(PlDir *dir, const char *path)
{
    (void)path;
    dir->handle = 0;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_DirNext(PlDir *dir, char *name, uint32_t cap, int *isDirectory)
{
    (void)dir;
    (void)name;
    (void)cap;
    (void)isDirectory;
    return DC_ERR_NOT_FOUND;
}

void Pl_DirClose(PlDir *dir)
{
    dir->handle = 0;
}

DcStatus Pl_LibraryOpen(PlLibrary *out, const char *path)
{
    (void)path;
    out->handle = 0;
    return DC_ERR_UNSUPPORTED;
}

PlFunction Pl_LibraryFunction(const PlLibrary *library, const char *name)
{
    (void)library;
    (void)name;
    return 0;
}

void Pl_LibraryClose(PlLibrary *library)
{
    library->handle = 0;
}

DcStatus Pl_ConsoleWrite(const char *text, uint32_t len)
{
    (void)text;
    (void)len;
    return DC_ERR_UNSUPPORTED;
}

DcStatus Pl_SignalsInit(void)
{
    return DC_ERR_UNSUPPORTED;
}

PlSignal Pl_SignalWait(void)
{
    return PL_SIGNAL_ERROR;
}

void Pl_SignalRelease(void)
{
}
