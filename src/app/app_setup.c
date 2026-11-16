/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_sstream.h"
#include "dc_log.h"
#include "dc_mem.h"
#include "pl.h"
#include "rt_ids.h"
#include "app_setup.h"

#define APP_DATABASE_NAME "/zll.db"
#define APP_DDF_USER_NAME "/devices"
#define APP_STORE_DEADLINE_MS 5000
#define APP_NET_START_DEADLINE_MS 15000     /* a stick's bring-up and the load before it */
#define APP_NET_STOP_DEADLINE_MS 5000       /* the last save and the stick's reset */
#define APP_MODEL_DEADLINE_MS 1000          /* nothing to load yet */

static void appLog(DcLogLevel level, const char *before, const char *text, const char *after)
{
    DcLogLine line;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, before);
    U_sstream_put_str(&line.ss, text);
    U_sstream_put_str(&line.ss, after);
    DcLog_LineEnd(&line);
}

static void appLogPermit(uint8_t seconds)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "joining open for ");
    U_sstream_put_ulonglong(&line.ss, seconds);
    U_sstream_put_str(&line.ss, " s once network 0 is up");
    DcLog_LineEnd(&line);
}

/* out = a then b, cut to cap; 0 when it did not fit */
static int appJoin(char *out, uint32_t cap, const char *a, const char *b)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    return ss.status == U_SSTREAM_OK;
}

static DcStatus appData(const AppArgs *args, AppSetup *setup)
{
    DcStatus status = DC_ERR_NO_SPACE;

    if (!args->appdata)
        status = Pl_DataDir(setup->appdata, APP_PATH_MAX);
    else if (appJoin(setup->appdata, APP_PATH_MAX, args->appdata, ""))
        status = DC_OK;

    if (status == DC_OK)
        status = Pl_MakeDirs(setup->appdata);

    if (status == DC_OK && (!appJoin(setup->database, APP_PATH_MAX, setup->appdata, APP_DATABASE_NAME) ||
                            !appJoin(setup->ddfUser, APP_PATH_MAX, setup->appdata, APP_DDF_USER_NAME)))
        status = DC_ERR_NO_SPACE;

    if (status == DC_OK)
        appLog(DC_LOG_LEVEL_INFO, "data in ", setup->database, "");
    else
        DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_APP, "no data directory: name one with --appdata");

    return status;
}

/* The stick named, or the first ConBee found; none is no error, the process runs without a network. */
static void appDevice(const AppArgs *args, AppSetup *setup)
{
    NetStick stick;

    setup->hasNetwork = 0;

    if (args->hasNoNetwork)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no network (--dev=none)");
        return;
    }

    if (args->dev)
    {
        appJoin(setup->device, NET_STICK_PATH_MAX, args->dev, "");
        setup->hasNetwork = 1;

        /* a ConBee named is known by its kind; anything else, a RaspBee's UART, takes the stack's default */
        if (NetStick_Describe(args->dev, &stick) == DC_OK)
        {
            setup->net.net.baud = stick.baud;
            appLog(DC_LOG_LEVEL_INFO, NetStick_Name(stick.kind), " at ", setup->device);
        }
        else
        {
            setup->net.net.baud = 0;
            appLog(DC_LOG_LEVEL_INFO, "the stick at ", setup->device, "");
        }

        return;
    }

    if (NetStick_Find(&stick) != DC_OK)
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "no ConBee found: running without a network (name one with --dev)");
        return;
    }

    appJoin(setup->device, NET_STICK_PATH_MAX, stick.path, "");
    setup->net.net.baud = stick.baud;
    setup->hasNetwork = 1;
    appLog(DC_LOG_LEVEL_INFO, "the stick found: ", NetStick_Name(stick.kind), "");

    if (stick.found > 1)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "more than one ConBee attached: the first is taken (name one with --dev)");
}

/* The coordinator's endpoint until the model states its own (M4): Home Automation, a
   configuration tool, serving Basic and OTA Upgrade. */
static void appEndpoint(NetConfig *config)
{
    NetEndpoint *endpoint = &config->endpoints[0];

    endpoint->endpoint = 0x01;
    endpoint->profileId = 0x0104;
    endpoint->deviceId = 0x0005;
    endpoint->inputClusterCount = 2;
    endpoint->inputClusters[0] = 0x0000;
    endpoint->inputClusters[1] = 0x0019;
    config->endpointCount = 1;
}

/* The DDF directories: the one named, or legacy's; none known is no error, devices are not matched. */
static void appDdf(const AppArgs *args, AppSetup *setup)
{
    DcStatus status = DC_ERR_NO_SPACE;

    if (!args->ddfRoot)
        status = Pl_DdfRoot(setup->ddfRoot, APP_PATH_MAX);
    else if (appJoin(setup->ddfRoot, APP_PATH_MAX, args->ddfRoot, ""))
        status = DC_OK;

    setup->hasDdfRoot = status == DC_OK;

    if (!setup->hasDdfRoot)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "no DDF directory known: name one with --ddf-root");
}

static void appComponent(AppSetup *setup, const char *name, am_actor_id actor, uint32_t startMs, uint32_t stopMs)
{
    SupervisorComponent *component = &setup->components[setup->componentCount];

    component->name = name;
    component->actor = actor;
    component->startDeadlineMs = startMs;
    component->stopDeadlineMs = stopMs;
    setup->componentCount++;
}

DcStatus AppSetup_FromArgs(const AppArgs *args, AppSetup *setup)
{
    DcStatus status;

    Dc_memset(setup, 0, sizeof(*setup));
    status = appData(args, setup);

    if (status != DC_OK)
        return status;

    appDdf(args, setup);
    appComponent(setup, "store", RT_ACTOR_STORE, APP_STORE_DEADLINE_MS, APP_STORE_DEADLINE_MS);
    appComponent(setup, "model", RT_ACTOR_MODEL, APP_MODEL_DEADLINE_MS, APP_MODEL_DEADLINE_MS);
    appDevice(args, setup);

    if (!setup->hasNetwork)
        return DC_OK;

    setup->net.client = RT_ACTOR_MODEL;
    setup->net.hasStore = 1;
    setup->net.net.path = setup->device;
    setup->net.net.channel = 0;
    setup->net.net.entropy = NetActor_Entropy;

    if (args->channel != 0)
        setup->net.net.channel = args->channel;

    setup->net.net.permitSeconds = args->permitSeconds;

    if (args->permitSeconds != 0)
        appLogPermit(args->permitSeconds);

    appEndpoint(&setup->net.net);
    appComponent(setup, "network 0", RT_ACTOR_NET0, APP_NET_START_DEADLINE_MS, APP_NET_STOP_DEADLINE_MS);
    return DC_OK;
}
