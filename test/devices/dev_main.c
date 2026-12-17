/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* devsim: a simulated device on an RCP, sending real Zigbee traffic.

     devsim --dev=<path or usb-serial:serial> --state=<file> --channel=<n>
            --extended-pan=<16 hex digits> [--seconds=<n>] [--baud=<n>] [--keep-joined-key]

   The first run joins the one network named, on the one channel named, and only it; the
   device's state is then kept in the file, in p4's own tables (zigbee_state_db.h), and a
   later run comes back to it without a join, its outgoing counters a bank further on, so
   it is never rejected as a replay. A joiner asks for a link key of its own, as Zigbee
   3.0 devices do (R23.1 4.7.3.8); --keep-joined-key makes it an older device that does
   not. The file holds the network key: keep it private. Nothing printed holds a key.
   SIGINT or SIGTERM stops it, after a last save. */

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "dev_ledvance_plug.h"
#include "zigbee_save.h"
#include "zigbee_state_db.h"
#include "pl.h"
#include "sql.h"

#define DEVSIM_NET 0
#define DEVSIM_WAIT_MS 20
#define DEVSIM_STATS_MS 60000
#define DEVSIM_STOP_WITHIN_MS 5000
#define DEVSIM_CHANNEL_MIN 11
#define DEVSIM_CHANNEL_MAX 26

typedef struct DevsimArgs
{
    const char *dev;
    const char *state;
    uint32_t channel;
    uint64_t extendedPanId;
    uint32_t seconds;
    uint32_t baud;
    int keepJoinedLinkKey;
} DevsimArgs;

typedef struct Devsim
{
    DevDevice device;
    SqlDb *db;
    ZigbeeSaved loaded;
    ZigbeeSaved written;
    ZigbeeSaved now;
    int hasWritten;
    uint32_t writtenAtMs;
    uint32_t capturedAtMs;
    uint32_t saves;
} Devsim;

static Devsim s_devsim;
static volatile sig_atomic_t s_isStopAsked;

static void devsimOnSignal(int signal)
{
    (void)signal;
    s_isStopAsked = 1;
}

static const char *devsimValue(const char *arg, const char *name)
{
    size_t length = strlen(name);

    if (strncmp(arg, name, length) != 0 || arg[length] != '=')
        return 0;

    return arg + length + 1;
}

/* One option: 1 taken, 0 refused (not known, or not a number where one is due). */
static int devsimOption(const char *arg, DevsimArgs *args)
{
    const char *value;
    char *end = 0;

    if (strcmp(arg, "--keep-joined-key") == 0)
    {
        args->keepJoinedLinkKey = 1;
        return 1;
    }

    value = devsimValue(arg, "--dev");

    if (value)
    {
        args->dev = value;
        return 1;
    }

    value = devsimValue(arg, "--state");

    if (value)
    {
        args->state = value;
        return 1;
    }

    value = devsimValue(arg, "--channel");

    if (value)
        args->channel = (uint32_t)strtoul(value, &end, 10);

    if (!value)
    {
        value = devsimValue(arg, "--extended-pan");

        if (value)
            args->extendedPanId = (uint64_t)strtoull(value, &end, 16);
    }

    if (!value)
    {
        value = devsimValue(arg, "--seconds");

        if (value)
            args->seconds = (uint32_t)strtoul(value, &end, 10);
    }

    if (!value)
    {
        value = devsimValue(arg, "--baud");

        if (value)
            args->baud = (uint32_t)strtoul(value, &end, 10);
    }

    if (!value || end == value || *end != '\0')
        return 0;

    return 1;
}

/* 0, or the index of the first argument refused. */
static int devsimParse(int argc, char **argv, DevsimArgs *args)
{
    int i;

    memset(args, 0, sizeof(*args));

    for (i = 1; i < argc; i++)
    {
        if (!devsimOption(argv[i], args))
            return i;
    }

    return 0;
}

static int devsimSave(Devsim *sim, uint32_t nowMs)
{
    if (Sql_Exec(sim->db, "BEGIN") != DC_OK)
        return 0;

    if (ZigbeeStateDb_Write(sim->db, DEVSIM_NET, &sim->now) != DC_OK || Sql_Exec(sim->db, "COMMIT") != DC_OK)
    {
        Sql_Exec(sim->db, "ROLLBACK");
        printf("devsim: a save failed; it is tried again\n");
        return 0;
    }

    sim->written = sim->now;
    sim->hasWritten = 1;
    sim->writtenAtMs = nowMs;
    sim->saves++;
    return 1;
}

/* What the device holds now, written when the policy of the coordinator's own state says so. */
static void devsimKeep(Devsim *sim, uint32_t nowMs, int isLast)
{
    if (!sim->device.isUp)
        return;

    if (Zb_StackCapture(&sim->device.stack, 1, &sim->now.state) != ZB_OK)
        return;

    sim->now.channel = sim->device.channel;
    sim->capturedAtMs = nowMs;

    if (isLast || ZigbeeSave_IsDue(&sim->written, sim->hasWritten, &sim->now, nowMs - sim->writtenAtMs))
        devsimSave(sim, nowMs);
}

static void devsimPrintStats(const DevDevice *device)
{
    printf("devsim: frames in %u, answers %u, reports %u, refused by the stack %u, failed %u (last APS status "
           "0x%02x), unsupported %u\n",
           (unsigned)device->stats.framesIn, (unsigned)device->stats.answers, (unsigned)device->stats.reports,
           (unsigned)device->stats.sendsRefused, (unsigned)device->stats.sendsFailed,
           (unsigned)device->stats.lastApsStatus, (unsigned)device->stats.unsupported);
}

/* The state file: the saved device when there is one, its channel the one asked for. */
static int devsimOpen(Devsim *sim, const DevsimArgs *args, DevStart *start)
{
    DcStatus status;

    if (Sql_Init() != DC_OK || Sql_Open(args->state, &sim->db) != DC_OK)
    {
        printf("devsim: the state file cannot be opened\n");
        return 0;
    }

    status = ZigbeeStateDb_Read(sim->db, DEVSIM_NET, &sim->loaded);

    if (status == DC_ERR_NOT_FOUND)
    {
        printf("devsim: no saved state: joining extended PAN 0x%016llx on channel %u only\n",
               (unsigned long long)args->extendedPanId, (unsigned)args->channel);
        return 1;
    }

    if (status != DC_OK)
    {
        printf("devsim: the saved state cannot be read; nothing is joined over it\n");
        return 0;
    }

    if (sim->loaded.channel != args->channel)
    {
        printf("devsim: the saved state is on channel %u, not %u\n", (unsigned)sim->loaded.channel,
               (unsigned)args->channel);
        return 0;
    }

    start->state = &sim->loaded.state;
    start->channel = sim->loaded.channel;
    sim->written = sim->loaded;
    sim->hasWritten = 1;
    printf("devsim: saved state found: back on channel %u without a join\n", (unsigned)sim->loaded.channel);
    return 1;
}

static int devsimRun(Devsim *sim, const DevsimArgs *args)
{
    DevProfile profile;
    DevStart start;
    uint32_t startMs = (uint32_t)Pl_MonotonicMs();
    uint32_t statsAtMs = startMs;
    uint32_t stopAtMs = 0;
    uint32_t nowMs;
    int isStopping = 0;
    int wasUp = 0;

    memset(&start, 0, sizeof(start));
    start.path = args->dev;
    start.baud = args->baud;
    start.channelMask = (uint32_t)1 << args->channel;
    start.extendedPanId = args->extendedPanId;
    start.announceAfterRestore = 1;
    start.keepJoinedLinkKey = args->keepJoinedLinkKey;

    if (!devsimOpen(sim, args, &start))
        return 1;

    Dev_LedvancePlug(&profile);
    printf("devsim: %s on %s\n", profile.name, args->dev);

    if (Dev_Start(&sim->device, &profile, &start) != DC_OK)
    {
        printf("devsim: the stack did not start\n");
        return 1;
    }

    while (!sim->device.isStopped)
    {
        nowMs = (uint32_t)Pl_MonotonicMs();
        Dev_Turn(&sim->device, nowMs, DEVSIM_WAIT_MS);

        if (sim->device.isUp && !wasUp)
        {
            wasUp = 1;
            printf("devsim: up as 0x%04x, IEEE 0x%016llx, on channel %u\n", (unsigned)sim->device.networkAddress,
                   (unsigned long long)sim->device.ieee, (unsigned)sim->device.channel);
        }

        if (!isStopping && nowMs - sim->capturedAtMs >= ZIGBEE_SAVE_CAPTURE_MS)
            devsimKeep(sim, nowMs, 0);

        if (nowMs - statsAtMs >= DEVSIM_STATS_MS)
        {
            statsAtMs = nowMs;
            devsimPrintStats(&sim->device);
        }

        if (args->seconds != 0 && nowMs - startMs >= args->seconds * 1000u)
            s_isStopAsked = 1;

        if (sim->device.hasFailed && !isStopping)
        {
            printf("devsim: the network failed\n");
            s_isStopAsked = 1;
        }

        if (s_isStopAsked && !isStopping)
        {
            isStopping = 1;
            stopAtMs = nowMs;
            devsimKeep(sim, nowMs, 1);
            printf("devsim: stopping, %u saves\n", (unsigned)sim->saves);
            Dev_Stop(&sim->device);
        }

        if (isStopping && nowMs - stopAtMs >= DEVSIM_STOP_WITHIN_MS)
        {
            printf("devsim: the RCP did not stop in time\n");
            break;
        }
    }

    devsimPrintStats(&sim->device);
    printf("devsim: stopped\n");
    return sim->device.hasFailed;
}

int main(int argc, char **argv)
{
    DevsimArgs args;
    int bad;
    int status;

    setvbuf(stdout, 0, _IOLBF, 0);
    bad = devsimParse(argc, argv, &args);

    if (bad != 0 || !args.dev || !args.state || args.channel < DEVSIM_CHANNEL_MIN ||
        args.channel > DEVSIM_CHANNEL_MAX || args.extendedPanId == 0)
    {
        printf("usage: devsim --dev=<path or usb-serial:serial> --state=<file> --channel=<11..26>\n"
               "              --extended-pan=<16 hex digits> [--seconds=<n>] [--baud=<n>] [--keep-joined-key]\n");
        return 2;
    }

    /* the state file holds the network key */
    umask(077);
    signal(SIGINT, devsimOnSignal);
    signal(SIGTERM, devsimOnSignal);
    status = devsimRun(&s_devsim, &args);

    if (s_devsim.db)
        Sql_Close(s_devsim.db);

    return status;
}
