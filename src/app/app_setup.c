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
#include "discovery_ssdp.h"
#include "pl.h"
#include "rest_graphics_api.h"
#include "rt_ids.h"
#include "zcl_server.h"
#include "app_setup.h"

#define APP_DATABASE_NAME "zll.db"
#define APP_DDF_USER_NAME "devices"
#define APP_GRAPHICS_NAME "graphics"
#define APP_WEBAPP_NAME "webapp"
#define APP_STORE_DEADLINE_MS 5000
#define APP_NET_START_DEADLINE_MS 15000     /* an RCP's bring-up and the load before it */
#define APP_NET_STOP_DEADLINE_MS 5000       /* the last save and the RCP's reset */
#define APP_MODEL_DEADLINE_MS 5000          /* its load of the kept devices, through the store */
#define APP_MODEL_STOP_DEADLINE_MS 5000     /* its last save of every item changed, the store's own deadline */
#define APP_HTTP_DEADLINE_MS 2000

#define APP_SITE_WEBAPP 0               /* the http actor's sites, in the order it looks */
#define APP_SITE_API 1
#define APP_SITE_DISCOVERY 2

/* The page loads nothing from elsewhere and runs no inline script. */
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

        /* a ConBee named is known by its kind; anything else, a RaspBee's UART, takes the stack's
           default unless --baudrate names one */
        appCopy(setup->radioName, sizeof(setup->radioName), "RaspBee");

        if (NetRcp_Describe(args->dev, &rcp) == DC_OK)
        {
            appCopy(setup->radioName, sizeof(setup->radioName), NetRcp_Name(rcp.kind));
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
    appCopy(setup->radioName, sizeof(setup->radioName), NetRcp_Name(rcp.kind));
    setup->net.net.baud = rcp.baud;
    setup->hasNetwork = 1;
    appLog(DC_LOG_LEVEL_INFO, "the RCP found: ", NetRcp_Name(rcp.kind), "");

    if (rcp.found > 1)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "more than one ConBee attached: the first is taken (name one with --dev)");
}

/* The coordinator's endpoint, as zcl_server declares the clusters it plays. */
static void appEndpoint(NetConfig *config)
{
    ZclServer_Endpoint(&config->endpoints[0]);
    config->endpointCount = 1;
}

/* A directory of the program's own into out: the one named, or name in the data
   directory it was built for; 0 when it does not fit. */
static int appOwnDirectory(const char *named, const char *name, char *out)
{
    if (named)
        return appCopy(out, APP_PATH_MAX, named);

    return Pl_PathJoin(out, APP_PATH_MAX, DECONZ_DATA_DIR, name) == DC_OK;
}

static int appIsDirectory(const char *path)
{
    PlDir dir;

    if (Pl_DirOpen(&dir, path) != DC_OK)
        return 0;

    Pl_DirClose(&dir);
    return 1;
}

/* The graphic files: those the program comes with, and the uploads in <appdata>/graphics.
   None shipped is no error: the library is the uploads. */
static void appGraphics(const AppArgs *args, AppSetup *setup)
{
    if (!appOwnDirectory(args->graphicsRoot, APP_GRAPHICS_NAME, setup->graphicsRoot))
        setup->graphicsRoot[0] = '\0';

    if (appIsDirectory(setup->graphicsRoot))
        appLog(DC_LOG_LEVEL_INFO, "graphics shipped in ", setup->graphicsRoot, "");
    else
        appLog(DC_LOG_LEVEL_WARN, "no graphics shipped in ", setup->graphicsRoot, ": name them with --graphics-root");

    if (Pl_PathJoin(setup->graphicsUploads, APP_PATH_MAX, setup->appdata, APP_GRAPHICS_NAME) != DC_OK)
        setup->graphicsUploads[0] = '\0';
}

/* 1 when the data directory lies in dir, where every file of it, zll.db's keys among them,
   would be served. */
static int appHoldsData(const char *dir, const AppSetup *setup)
{
    char real[APP_PATH_MAX];
    char data[APP_PATH_MAX];
    DcStr root;
    DcStr inner;

    if (Pl_RealPath(dir, real, sizeof(real)) != DC_OK || Pl_RealPath(setup->appdata, data, sizeof(data)) != DC_OK)
        return 0;

    root = DcStr_Bounded(real, sizeof(real));
    inner = DcStr_Bounded(data, sizeof(data));

    if (!DcStr_StartsWith(inner, root))
        return 0;

    return root.length == 1 || inner.length == root.length || inner.text[root.length] == '/';
}

/* The web app's files: the directory named, or the one the program comes with, read on
   every request. None there is no error: a page's path is 404, the REST API runs on. One
   that holds the data directory is not served. */
static void appWebapp(const AppArgs *args, AppSetup *setup)
{
    if (!appOwnDirectory(args->httpRoot, APP_WEBAPP_NAME, setup->webappRoot))
        setup->webappRoot[0] = '\0';

    if (!appIsDirectory(setup->webappRoot))
        appLog(DC_LOG_LEVEL_WARN, "no web app in ", setup->webappRoot, ": name one with --http-root");
    else if (appHoldsData(setup->webappRoot, setup))
    {
        appLog(DC_LOG_LEVEL_WARN, "no web app served from ", setup->webappRoot,
               ", which holds the data directory: name another with --http-root");
        setup->webappRoot[0] = '\0';
    }
    else
        appLog(DC_LOG_LEVEL_INFO, "web app in ", setup->webappRoot, "");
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

/* Listeners on port for sites: the address named, or every IPv4 and every IPv6 one; 0
   when the address is no numeric one. */
static int appListen(HttpActorConfig *http, const char *address, uint16_t port, uint8_t sites)
{
    uint32_t first = http->listenerCount;

    if (address)
    {
        if (Pl_AddressParse(address, Dc_strnlen(address, PL_ADDRESS_TEXT_MAX), port, &http->listeners[first]) != DC_OK)
            return 0;

        http->listenerSites[first] = sites;
        http->listenerCount = first + 1;
        return 1;
    }

    Pl_AddressParse("0.0.0.0", 7, port, &http->listeners[first]);
    Pl_AddressParse("::", 2, port, &http->listeners[first + 1]);
    http->listenerSites[first] = sites;
    http->listenerSites[first + 1] = sites;
    http->listenerCount = first + 2;
    return 1;
}

static void appLogNumber(const char *what, uint32_t number)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, what);
    U_sstream_put_ulonglong(&line.ss, number);
    DcLog_LineEnd(&line);
}

/* The web app and the REST API on --http-port, one port as legacy's.
   The page is the REST API's neighbour: /api and every path under it the API's, then the
   web app's /stats and its files, every other path the API's. */
static void appHttp(const AppArgs *args, AppSetup *setup)
{
    HttpActorConfig *http = &setup->http;

    setup->hasWebapp = 0;
    setup->hasRest = 0;
    http->sites[APP_SITE_WEBAPP].root = setup->webappRoot;
    http->sites[APP_SITE_WEBAPP].handler = RT_ACTOR_STATS;
    http->sites[APP_SITE_WEBAPP].path = DC_STR("/stats");
    http->sites[APP_SITE_WEBAPP].securityPolicy = DcStr_Make(s_webappPolicy, (uint32_t)sizeof(s_webappPolicy) - 1);
    http->sites[APP_SITE_API].handler = RT_ACTOR_REST;
    http->sites[APP_SITE_API].prefix = DC_STR("/api");
    http->sites[APP_SITE_API].isApi = 1;
    http->sites[APP_SITE_API].eventSlots = 1;   /* legacy's events must all arrive: queued */
    http->sites[APP_SITE_API].takesFile = RestGraphicsApi_TakesFile;
    http->sites[APP_SITE_API].fileBytesMax = GRAPHICS_FILE_BYTES_MAX;
    http->sites[APP_SITE_DISCOVERY].handler = RT_ACTOR_DISCOVERY;
    http->sites[APP_SITE_DISCOVERY].path = DC_STR("/description.xml");
    http->sites[APP_SITE_DISCOVERY].eventSlots = 1;
    http->siteCount = 3;

    if (args->httpPort == 0)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no REST API (--http-port=0)");
        return;
    }

    if (!appListen(http, args->httpListen, args->httpPort,
                   1u << APP_SITE_WEBAPP | 1u << APP_SITE_API | 1u << APP_SITE_DISCOVERY))
    {
        appLog(DC_LOG_LEVEL_WARN, "no REST API: --http-listen=", args->httpListen, " is no numeric address");
        return;
    }

    setup->hasWebapp = 1;
    setup->hasRest = 1;
    setup->httpPort = args->httpPort;
    appLogNumber("the web app and the REST API on port ", args->httpPort);
    appWebapp(args, setup);
}

/* 1 for the loopback's address, IPv4's or IPv6's */
static int appIsLoopback(const PlAddress *address)
{
    static const uint8_t loopback6[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };

    if (address->family == PL_AF_IPV4)
        return address->octets[0] == 127;

    return address->family == PL_AF_IPV6 && Dc_memcmp(address->octets, loopback6, 16) == 0;
}

/* The discovery actor with the REST API, its /description.xml; SSDP on 1900 unless --upnp=0
   or the API listens on the loopback alone, where no client of the LAN reaches it. */
static void appDiscovery(const AppArgs *args, AppSetup *setup)
{
    DiscoveryActorConfig *discovery = &setup->discovery;

    if (!setup->hasRest)
        return;

    setup->hasDiscovery = 1;
    discovery->identity = RT_ACTOR_REST;

    if (args->upnp == 0)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no SSDP (--upnp=0)");
        return;
    }

    if (args->httpListen && appIsLoopback(&setup->http.listeners[0]))
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no SSDP: the REST API listens on the loopback");
        return;
    }

    /* SSDP tells an IPv4 address, which no IPv6 listener alone takes */
    if (args->httpListen && setup->http.listeners[0].family != PL_AF_IPV4)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "no SSDP: the REST API listens on IPv6 alone");
        return;
    }

    /* one address named, other than every one: the one told */
    if (args->httpListen && Dc_memcmp(setup->http.listeners[0].octets, "\0\0\0\0", 4) != 0)
    {
        discovery->address = setup->http.listeners[0];
        discovery->address.port = 0;
    }

    discovery->hasSsdp = 1;
    discovery->hasGroup = 1;
    Pl_AddressParse("0.0.0.0", 7, DISCOVERY_SSDP_PORT, &discovery->bind);
    Pl_AddressParse(DISCOVERY_SSDP_GROUP, sizeof(DISCOVERY_SSDP_GROUP) - 1, DISCOVERY_SSDP_PORT, &discovery->notifyTo);
    appLogNumber("SSDP on port ", DISCOVERY_SSDP_PORT);
}

static void appComponent(AppSetup *setup, const char *name, am_actor_id actor, uint32_t startMs, uint32_t stopMs)
{
    SupervisorComponent *component;

    if (setup->componentCount >= APP_COMPONENT_MAX)
        return;

    component = &setup->components[setup->componentCount];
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
    appGraphics(args, setup);
    appComponent(setup, "store", RT_ACTOR_STORE, APP_STORE_DEADLINE_MS, APP_STORE_DEADLINE_MS);
    appComponent(setup, "model", RT_ACTOR_MODEL, APP_MODEL_DEADLINE_MS, APP_MODEL_STOP_DEADLINE_MS);
    appHttp(args, setup);

    /* the keys known before the API's port opens */
    if (setup->hasRest)
        appComponent(setup, "rest", RT_ACTOR_REST, APP_STORE_DEADLINE_MS, APP_STORE_DEADLINE_MS);

    if (setup->hasWebapp || setup->hasRest)
        appComponent(setup, "http", RT_ACTOR_HTTP, APP_HTTP_DEADLINE_MS, APP_HTTP_DEADLINE_MS);

    appDiscovery(args, setup);

    if (setup->hasDiscovery)
        appComponent(setup, "discovery", RT_ACTOR_DISCOVERY, APP_HTTP_DEADLINE_MS, APP_HTTP_DEADLINE_MS);

    appDevice(args, setup);

    if (!setup->hasNetwork)
        return DC_OK;

    /* legacy's --baudrate over the RCP's kind: a RaspBee's UART has none to tell */
    if (args->baud != 0)
    {
        setup->net.net.baud = args->baud;
        appLogNumber("the RCP's link at baud ", args->baud);
    }

    setup->net.client = RT_ACTOR_MODEL;
    setup->net.hasStore = 1;
    setup->net.net.path = setup->device;
    setup->net.net.channel = 0;
    setup->net.net.entropy = NetActor_Entropy;

    if (args->channel != 0)
        setup->net.net.channel = args->channel;

    setup->net.net.panId = args->panId;

    setup->net.net.permitSeconds = args->permitSeconds;

    if (args->permitSeconds != 0)
        appLogPermit(args->permitSeconds);

    appEndpoint(&setup->net.net);
    appComponent(setup, "network 0", RT_ACTOR_NET0, APP_NET_START_DEADLINE_MS, APP_NET_STOP_DEADLINE_MS);
    return DC_OK;
}
