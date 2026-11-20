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
#include "webapp_files.h"
#include "app_setup.h"

#define APP_DATABASE_NAME "zll.db"
#define APP_DDF_USER_NAME "devices"
#define APP_STORE_DEADLINE_MS 5000
#define APP_NET_START_DEADLINE_MS 15000     /* an RCP's bring-up and the load before it */
#define APP_NET_STOP_DEADLINE_MS 5000       /* the last save and the RCP's reset */
#define APP_MODEL_DEADLINE_MS 1000          /* nothing to load yet */
#define APP_HTTP_DEADLINE_MS 2000

#define APP_SITE_WEBAPP 0               /* the http actor's sites */
#define APP_SITE_API 1

/* The page loads nothing from elsewhere and runs no inline script (webapp-plan.md §5). */
static const char s_webappPolicy[] =
    "default-src 'self'; connect-src 'self'; img-src 'self' data:; base-uri 'none'; frame-ancestors 'none'";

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

/* text into out; 0 when it does not fit */
static int appCopy(char *out, uint32_t cap, const char *text)
{
    return Pl_PathJoin(out, cap, text, "") == DC_OK;
}

static DcStatus appData(const AppArgs *args, AppSetup *setup)
{
    DcStatus status = DC_ERR_NO_SPACE;

    if (!args->appdata)
        status = Pl_DataDir(setup->appdata, APP_PATH_MAX);
    else if (appCopy(setup->appdata, APP_PATH_MAX, args->appdata))
        status = DC_OK;

    if (status == DC_OK)
        status = Pl_MakeDirs(setup->appdata);

    if (status == DC_OK &&
        (Pl_PathJoin(setup->database, APP_PATH_MAX, setup->appdata, APP_DATABASE_NAME) != DC_OK ||
         Pl_PathJoin(setup->ddfUser, APP_PATH_MAX, setup->appdata, APP_DDF_USER_NAME) != DC_OK))
        status = DC_ERR_NO_SPACE;

    if (status == DC_OK)
        appLog(DC_LOG_LEVEL_INFO, "data in ", setup->database, "");
    else
        DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_APP, "no data directory: name one with --appdata");

    return status;
}

/* The RCP named, or the first ConBee found; none is no error, the process runs without a network. */
static void appDevice(const AppArgs *args, AppSetup *setup)
{
    NetRcp rcp;

    setup->hasNetwork = 0;

    if (args->hasNoNetwork)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no network (--dev=none)");
        return;
    }

    if (args->dev)
    {
        appCopy(setup->device, NET_RCP_PATH_MAX, args->dev);
        setup->hasNetwork = 1;

        /* a ConBee named is known by its kind; anything else, a RaspBee's UART, takes the stack's default */
        if (NetRcp_Describe(args->dev, &rcp) == DC_OK)
        {
            setup->net.net.baud = rcp.baud;
            appLog(DC_LOG_LEVEL_INFO, NetRcp_Name(rcp.kind), " at ", setup->device);
        }
        else
        {
            setup->net.net.baud = 0;
            appLog(DC_LOG_LEVEL_INFO, "the RCP at ", setup->device, "");
        }

        return;
    }

    if (NetRcp_Find(&rcp) != DC_OK)
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "no ConBee found: running without a network (name one with --dev)");
        return;
    }

    appCopy(setup->device, NET_RCP_PATH_MAX, rcp.path);
    setup->net.net.baud = rcp.baud;
    setup->hasNetwork = 1;
    appLog(DC_LOG_LEVEL_INFO, "the RCP found: ", NetRcp_Name(rcp.kind), "");

    if (rcp.found > 1)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "more than one ConBee attached: the first is taken (name one with --dev)");
}

/* The coordinator's endpoint until the model states its own: Home Automation, a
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
    else if (appCopy(setup->ddfRoot, APP_PATH_MAX, args->ddfRoot))
        status = DC_OK;

    setup->hasDdfRoot = status == DC_OK;

    if (!setup->hasDdfRoot)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "no DDF directory known: name one with --ddf-root");
}

/* The web app's listeners: the address named, or every IPv4 and every IPv6 one. */
static void appWebapp(const AppArgs *args, AppSetup *setup)
{
    HttpActorConfig *http = &setup->http;
    DcLogLine line;

    setup->hasWebapp = 0;

    if (args->webappPort == 0)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no web app (--webapp-port=0)");
        return;
    }

    if (args->webappListen)
    {
        if (Pl_AddressParse(args->webappListen, Dc_strnlen(args->webappListen, PL_ADDRESS_TEXT_MAX), args->webappPort,
                            &http->listeners[0]) != DC_OK)
        {
            appLog(DC_LOG_LEVEL_WARN, "no web app: --webapp-listen=", args->webappListen, " is no numeric address");
            return;
        }

        http->listenerCount = 1;
    }
    else
    {
        Pl_AddressParse("0.0.0.0", 7, args->webappPort, &http->listeners[0]);
        Pl_AddressParse("::", 2, args->webappPort, &http->listeners[1]);
        http->listenerCount = 2;
    }

    http->listenerSites[0] = APP_SITE_WEBAPP;
    http->listenerSites[1] = APP_SITE_WEBAPP;
    http->sites[APP_SITE_WEBAPP].files = WebappFiles();
    http->sites[APP_SITE_WEBAPP].handler = RT_ACTOR_STATS;
    http->sites[APP_SITE_WEBAPP].securityPolicy = DcStr_Make(s_webappPolicy, (uint32_t)sizeof(s_webappPolicy) - 1);
    http->siteCount = 1;
    setup->hasWebapp = 1;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "the web app on port ");
    U_sstream_put_ulonglong(&line.ss, args->webappPort);
    DcLog_LineEnd(&line);
}

/* The REST API's listeners, after the web app's: the address named, or every IPv4 and
   every IPv6 one, on --http-port (http-plan.md §3). */
static void appRest(const AppArgs *args, AppSetup *setup)
{
    HttpActorConfig *http = &setup->http;
    uint32_t first = http->listenerCount;
    DcLogLine line;

    setup->hasRest = 0;

    if (args->httpPort == 0)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no REST API (--http-port=0)");
        return;
    }

    if (args->httpListen)
    {
        if (Pl_AddressParse(args->httpListen, Dc_strnlen(args->httpListen, PL_ADDRESS_TEXT_MAX), args->httpPort,
                            &http->listeners[first]) != DC_OK)
        {
            appLog(DC_LOG_LEVEL_WARN, "no REST API: --http-listen=", args->httpListen, " is no numeric address");
            return;
        }

        http->listenerSites[first] = APP_SITE_API;
        http->listenerCount = first + 1;
    }
    else
    {
        Pl_AddressParse("0.0.0.0", 7, args->httpPort, &http->listeners[first]);
        Pl_AddressParse("::", 2, args->httpPort, &http->listeners[first + 1]);
        http->listenerSites[first] = APP_SITE_API;
        http->listenerSites[first + 1] = APP_SITE_API;
        http->listenerCount = first + 2;
    }

    http->sites[APP_SITE_API].handler = RT_ACTOR_REST;
    http->sites[APP_SITE_API].isApi = 1;
    http->siteCount = APP_SITE_API + 1;
    setup->hasRest = 1;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "the REST API on port ");
    U_sstream_put_ulonglong(&line.ss, args->httpPort);
    DcLog_LineEnd(&line);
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
    appWebapp(args, setup);
    appRest(args, setup);

    /* the keys known before the API's port opens */
    if (setup->hasRest)
        appComponent(setup, "rest", RT_ACTOR_REST, APP_STORE_DEADLINE_MS, APP_STORE_DEADLINE_MS);

    if (setup->hasWebapp || setup->hasRest)
        appComponent(setup, "http", RT_ACTOR_HTTP, APP_HTTP_DEADLINE_MS, APP_HTTP_DEADLINE_MS);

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
