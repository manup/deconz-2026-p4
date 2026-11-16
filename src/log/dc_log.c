/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_threads_ex.h"
#include "dc_mem.h"
#include "pl.h"
#include "dc_log.h"

/* time, level, component, text and the newline */
#define DC_LOG_OUTPUT_MAX (DC_LOG_TEXT_MAX + 48)

typedef struct DcLog
{
    int isReady;
    int isStopping;
    int hasWriter;
    DcLogLevel threshold;
    uint64_t startMs;
    uint32_t refusedReported;
    U_Mutex lock;
    U_Semaphore wake;
    U_Thread writer;
    DcLogRing ring;
} DcLog;

static DcLog s_log;

static const char *const s_levelNames[] = { "ERROR", "WARN ", "INFO ", "DEBUG" };
static const char *const s_componentNames[DC_LOG_COMP_COUNT] = { "app  ", "rt   ", "timer", "net  ", "store", "model" };

/* value in decimal, zero-padded to at least width digits */
static void logPutPadded(U_SStream *ss, uint64_t value, uint32_t width)
{
    char text[21];
    uint32_t n = sizeof(text) - 1;

    text[n] = '\0';

    do
    {
        n--;
        text[n] = (char)('0' + value % 10);
        value /= 10;
    }
    while (value != 0 && n > 0);

    while (sizeof(text) - 1 - n < width && n > 0)
    {
        n--;
        text[n] = '0';
    }

    U_sstream_put_str(ss, &text[n]);
}

static void logOutput(const DcLogRecord *record)
{
    char out[DC_LOG_OUTPUT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, out, sizeof(out));
    logPutPadded(&ss, record->timeMs / 1000, 6);
    U_sstream_put_str(&ss, ".");
    logPutPadded(&ss, record->timeMs % 1000, 3);
    U_sstream_put_str(&ss, " ");
    U_sstream_put_str(&ss, s_levelNames[record->level]);
    U_sstream_put_str(&ss, " ");
    U_sstream_put_str(&ss, s_componentNames[record->component]);
    U_sstream_put_str(&ss, " ");
    U_sstream_put_str(&ss, record->text);
    U_sstream_put_str(&ss, "\n");
    Pl_ConsoleWrite(out, U_sstream_pos(&ss));
}

static void logOutputRefused(uint32_t refused)
{
    DcLogRecord record;
    U_SStream ss;

    record.timeMs = Pl_MonotonicMs() - s_log.startMs;
    record.level = DC_LOG_LEVEL_WARN;
    record.component = DC_LOG_COMP_APP;
    U_sstream_init(&ss, record.text, sizeof(record.text));
    U_sstream_put_ulonglong(&ss, refused);
    U_sstream_put_str(&ss, " log lines dropped, the ring was full");
    record.len = (uint16_t)U_sstream_pos(&ss);
    logOutput(&record);
}

/* Writes every waiting line; returns 1 when the log is stopping and the ring is empty. */
static int logDrain(void)
{
    DcLogRecord record;
    uint32_t refused;
    int hasRecord;
    int isStopping;

    for (;;)
    {
        U_thread_mutex_lock(&s_log.lock);
        hasRecord = DcLogRing_Take(&s_log.ring, &record);
        refused = s_log.ring.refused - s_log.refusedReported;
        s_log.refusedReported = s_log.ring.refused;
        isStopping = s_log.isStopping;
        U_thread_mutex_unlock(&s_log.lock);

        if (refused != 0)
            logOutputRefused(refused);

        if (!hasRecord)
            return isStopping;

        logOutput(&record);
    }
}

static void logWriterMain(void *arg)
{
    (void)arg;
    U_thread_set_name_self("log");

    for (;;)
    {
        U_thread_semaphore_wait(&s_log.wake);

        if (logDrain())
            break;
    }
}

DcStatus DcLog_Init(DcLogLevel threshold)
{
    if (s_log.isReady)
        return DC_ERR_STATE;

    if (U_thread_mutex_init(&s_log.lock) != 1)
        return DC_ERR_IO;

    if (U_thread_semaphore_init(&s_log.wake, 0) != 1)
    {
        U_thread_mutex_destroy(&s_log.lock);
        return DC_ERR_IO;
    }

    DcLogRing_Init(&s_log.ring);
    s_log.threshold = threshold;
    s_log.startMs = Pl_MonotonicMs();
    s_log.refusedReported = 0;
    s_log.isStopping = 0;
    s_log.hasWriter = 0;
    s_log.isReady = 1;
    return DC_OK;
}

DcStatus DcLog_StartWriter(void)
{
    if (!s_log.isReady || s_log.hasWriter)
        return DC_ERR_STATE;

    if (U_thread_create(&s_log.writer, logWriterMain, 0) != 1)
        return DC_ERR_IO;

    s_log.hasWriter = 1;
    U_thread_semaphore_post(&s_log.wake);
    return DC_OK;
}

void DcLog_Shutdown(void)
{
    if (!s_log.isReady)
        return;

    U_thread_mutex_lock(&s_log.lock);
    s_log.isStopping = 1;
    U_thread_mutex_unlock(&s_log.lock);

    if (s_log.hasWriter)
    {
        U_thread_semaphore_post(&s_log.wake);
        U_thread_join(&s_log.writer);
        s_log.hasWriter = 0;
    }
    else
    {
        logDrain();
    }

    s_log.isReady = 0;
    U_thread_semaphore_destroy(&s_log.wake);
    U_thread_mutex_destroy(&s_log.lock);
}

int DcLog_Enabled(DcLogLevel level)
{
    return s_log.isReady && level <= s_log.threshold;
}

static void logPut(DcLogLevel level, DcLogComponent component, const char *text, uint32_t len)
{
    DcLogRecord record;
    DcStatus status;

    if (!DcLog_Enabled(level) || (unsigned)component >= DC_LOG_COMP_COUNT)
        return;

    if (len > DC_LOG_TEXT_MAX - 1)
        len = DC_LOG_TEXT_MAX - 1;

    record.timeMs = Pl_MonotonicMs() - s_log.startMs;
    record.level = (uint8_t)level;
    record.component = (uint8_t)component;
    record.len = (uint16_t)len;
    Dc_memcpy(record.text, text, len);
    record.text[len] = '\0';

    status = DC_ERR_STATE;
    U_thread_mutex_lock(&s_log.lock);

    if (!s_log.isStopping)
        status = DcLogRing_Put(&s_log.ring, &record);

    U_thread_mutex_unlock(&s_log.lock);

    if (status == DC_OK && s_log.hasWriter)
        U_thread_semaphore_post(&s_log.wake);
}

void DcLog_Text(DcLogLevel level, DcLogComponent component, const char *text)
{
    logPut(level, component, text, Dc_strnlen(text, DC_LOG_TEXT_MAX - 1));
}

void DcLog_LineBegin(DcLogLine *line, DcLogLevel level, DcLogComponent component)
{
    line->level = level;
    line->component = component;
    line->text[0] = '\0';
    U_sstream_init(&line->ss, line->text, sizeof(line->text));
}

void DcLog_LineEnd(DcLogLine *line)
{
    logPut(line->level, line->component, line->text, U_sstream_pos(&line->ss));
}
