/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The process: reads its options, brings up the log, the runtime and the
   supervisor with the components app_setup.h settles, then waits on the main thread
   for a stop signal or the supervisor's end, and takes everything down in reverse. */

#include "actor/service.h"
#include "u_threads.h"
#include "dc_mem.h"
#include "dc_sizes.h"
#include "pl.h"
#include "dc_log.h"
#include "u_threads.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "store.h"
#include "net_actor.h"
#include "core_actor.h"
#include "openssl.h"
#include "discovery_actor.h"
#include "http_actor.h"
#include "stats_actor.h"
#include "ddf_scan.h"
#include "ddf_load.h"
#include "ddf_commands.h"
#include "ddf_items.h"
#include "ddf_functions.h"
#include "ddf_quirks.h"
#include "rest_actor.h"
#include "rest_graphics_api.h"
#include "supervisor.h"
#include "args.h"
#include "app_setup.h"

#define MAIN_CORE_QUEUE_CAPACITY DC_SIZES_CORE_QUEUE
#define MAIN_POOL_BYTES (256u * 1024)   /* the service's message pool, beside the queues */

/* Every queue is allocated whole at the start, AM_MAX_MESSAGE_SIZE a message, from the
   runtime's memory: they must fit it with the message pool beside them, or the process
   does not start. */
DC_STATIC_ASSERT(main_queues_fit,
                 (MAIN_CORE_QUEUE_CAPACITY + TIMER_QUEUE_CAPACITY + NET_ACTOR_QUEUE_CAPACITY + STORE_QUEUE_CAPACITY +
                  HTTP_ACTOR_QUEUE_CAPACITY) * AM_MAX_MESSAGE_SIZE + MAIN_POOL_BYTES <= RT_MEMORY_BYTES);

typedef struct Process
{
    U_Mutex lock;
    int isDone;
    int hasFailed;
} Process;

static Process s_process;
static AppSetup s_setup;
static uint64_t s_startMs;                      /* the clock at the start, the web app's t counts from it */
#define MAIN_DDF_ARENA_BYTES DC_SIZES_DDF_ARENA_BYTES

static DdfIndex s_ddf;
static uint8_t s_atomPool[DC_ATOM_POOL_BYTES];
static uint32_t s_atomOffsets[DC_ATOM_SLOTS / 2];
static uint16_t s_atomSlots[DC_ATOM_SLOTS];
static U_Mutex s_atomMutex;
static DcAtoms s_atoms;                         /* the process's, for every thread, never frozen */
static DdfScan s_ddfScan;
static DdfReader s_ddfReader;
static DdfGeneric s_ddfGeneric;
static DdfQuirks s_ddfQuirks;
static Arena s_ddfArena;
static DdfLoad s_ddfLoad;
ARENA_STORAGE(s_ddfArenaStorage, MAIN_DDF_ARENA_BYTES);

static const char s_usage[] =
    "usage: deconz [options]\n"
    "  --appdata=<dir>   where zll.db is kept; deCONZ v2's directory by default\n"
    "  --dev=<path>      the RCP: a device node, or usb-serial:<serial>; the first ConBee found\n"
    "                    by default, none for no network\n"
    "  --ddf-root=<dir>  the DDFs that come with the program; deCONZ v2's place by default.\n"
    "                    The user's own are <appdata>/devices and win over them\n"
    "  --graphics-root=<dir>  the graphic files that come with the program,\n"
    "                    " DECONZ_DATA_DIR "/graphics by default.\n"
    "                    Those uploaded are <appdata>/graphics and win over them\n"
    "  --channel=<n>     a new network's channel, 11 to 26; a kept network keeps its own\n"
    "  --pan=<0xnnnn>    a new network's PAN, 0x0001 to 0xfffe; drawn by default, a kept one keeps its own\n"
    "  --permit-join=<s> joining open for s seconds once the network is up, 0 to 254; closed by default\n"
    "  --baudrate=<n>    the RCP's serial rate, as 57600 for a RaspBee I; by default 57600 for a ConBee I,\n"
    "                    115200 for the others\n"
    "  --http-port=<n>   the REST API's port, the web app's page on it too; 8080 by default, 0 for none\n"
    "  --http-listen=<address>  the address it listens on, numeric; every IPv4 and IPv6 one by default\n"
    "  --http-root=<dir> the web app served on that port, a directory of static files: your own,\n"
    "                    or by default the program's, " DECONZ_DATA_DIR "/webapp\n"
    "  --upnp=<n>        0 for no SSDP, which tells the gateway on the LAN; on by default, off when\n"
    "                    --http-listen is a loopback address\n"
    "  --help, --version\n"
    "deCONZ v2's other options (-platform, --ws-port, --dbg-*, ...) are accepted and not used yet\n";

static void mainOnDone(int hasFailed)
{
    U_thread_mutex_lock(&s_process.lock);
    s_process.isDone = 1;
    s_process.hasFailed = hasFailed;
    U_thread_mutex_unlock(&s_process.lock);
    Pl_SignalRelease();
}

/* 1 once the supervisor is done, and then whether it ended after a failure */
static int mainIsDone(int *hasFailed)
{
    int isDone;

    U_thread_mutex_lock(&s_process.lock);
    isDone = s_process.isDone;
    *hasFailed = s_process.hasFailed;
    U_thread_mutex_unlock(&s_process.lock);
    return isDone;
}

static void mainLogDdf(const char *root, uint32_t before)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_ulonglong(&line.ss, s_ddf.stats.added - before);
    U_sstream_put_str(&line.ss, " DDFs indexed from ");
    U_sstream_put_str(&line.ss, root);
    DcLog_LineEnd(&line);
}

static void mainLogArena(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "DDF arena: ");
    U_sstream_put_ulonglong(&line.ss, s_ddfArena.used);
    U_sstream_put_str(&line.ss, " of ");
    U_sstream_put_ulonglong(&line.ss, MAIN_DDF_ARENA_BYTES);
    U_sstream_put_str(&line.ss, " bytes, the generic items, commands and quirks");
    DcLog_LineEnd(&line);
}

static void mainAtomLock(void *context)
{
    U_thread_mutex_lock((U_Mutex *)context);
}

static void mainAtomUnlock(void *context)
{
    U_thread_mutex_unlock((U_Mutex *)context);
}

/* The process's atom table, under a mutex, as any thread may add to it. */
static DcStatus mainMakeAtoms(void)
{
    DcAtomLock lock;

    if (U_thread_mutex_init(&s_atomMutex) != 1)
        return DC_ERR_INVALID;

    lock.lock = mainAtomLock;
    lock.unlock = mainAtomUnlock;
    lock.context = &s_atomMutex;
    return DcAtoms_Init(&s_atoms, s_atomPool, sizeof(s_atomPool), s_atomOffsets, s_atomSlots, DC_ATOM_SLOTS, &lock);
}

static void mainLogAtoms(void)
{
    DcAtomStats atoms;
    DcLogLine line;

    DcAtoms_Stats(&s_atoms, &atoms);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "atoms ");
    U_sstream_put_ulonglong(&line.ss, atoms.count);
    U_sstream_put_str(&line.ss, " in ");
    U_sstream_put_ulonglong(&line.ss, atoms.poolUsed);
    U_sstream_put_str(&line.ss, " of ");
    U_sstream_put_ulonglong(&line.ss, DC_ATOM_POOL_BYTES);
    U_sstream_put_str(&line.ss, " bytes; refused, full ");
    U_sstream_put_ulonglong(&line.ss, atoms.refusedFull);
    U_sstream_put_str(&line.ss, ", too long ");
    U_sstream_put_ulonglong(&line.ss, atoms.refusedLong);
    DcLog_LineEnd(&line);
}

/* The generic items: this tree's, built in, then the user's, one of the same id taking its
   place. */
static void mainLoadItems(void)
{
    const char *refusal = 0;
    DcLogLine line;
    uint32_t taken = DdfItems_Load(&s_ddfGeneric, &s_ddfArena, s_ddfReader.tokens, DDF_TOKEN_MAX, &refusal);

    (void)DdfScan_Items(&s_ddfScan, &s_ddfGeneric, &s_ddfArena, s_setup.ddfUser);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "items: ");
    U_sstream_put_ulonglong(&line.ss, taken);
    U_sstream_put_str(&line.ss, " built in, ");
    U_sstream_put_ulonglong(&line.ss, s_ddfScan.stats.genericItems);
    U_sstream_put_str(&line.ss, " the user's; deCONZ v2's generic items not read");

    if (refusal)
    {
        U_sstream_put_str(&line.ss, "; one refused: ");
        U_sstream_put_str(&line.ss, refusal);
    }

    DcLog_LineEnd(&line);
}

/* The generic commands: this tree's, built in, then the user's, one of the same id taking
   its place. */
static void mainLoadCommands(void)
{
    const char *refusal = 0;
    DcLogLine line;
    uint32_t taken = DdfCommands_Load(&s_ddfGeneric, &s_ddfArena, s_ddfReader.tokens, DDF_TOKEN_MAX, &refusal);
    const char *functionRefusal = 0;
    uint32_t functions = DdfFunctions_Load(&s_ddfGeneric, &s_ddfArena, s_ddfReader.tokens, DDF_TOKEN_MAX, &functionRefusal);

    (void)DdfScan_Commands(&s_ddfScan, &s_ddfGeneric, &s_ddfArena, s_setup.ddfUser);
    (void)DdfScan_Functions(&s_ddfScan, &s_ddfGeneric, &s_ddfArena, s_setup.ddfUser);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "commands: ");
    U_sstream_put_ulonglong(&line.ss, taken);
    U_sstream_put_str(&line.ss, " built in, ");
    U_sstream_put_ulonglong(&line.ss, s_ddfScan.stats.genericCommands);
    U_sstream_put_str(&line.ss, " the user's, ");
    U_sstream_put_ulonglong(&line.ss, s_ddfGeneric.commandCount);
    U_sstream_put_str(&line.ss, " in all");

    if (refusal)
    {
        U_sstream_put_str(&line.ss, "; one refused: ");
        U_sstream_put_str(&line.ss, refusal);
    }

    DcLog_LineEnd(&line);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "function files: ");
    U_sstream_put_ulonglong(&line.ss, functions);
    U_sstream_put_str(&line.ss, " built in, ");
    U_sstream_put_ulonglong(&line.ss, s_ddfScan.stats.genericFunctions);
    U_sstream_put_str(&line.ss, " the user's");

    if (functionRefusal)
    {
        U_sstream_put_str(&line.ss, "; one refused: ");
        U_sstream_put_str(&line.ss, functionRefusal);
    }

    DcLog_LineEnd(&line);
}

/* The vendor quirks, this tree's, built in; once the DDF directories' constants are known. */
static void mainLoadQuirks(void)
{
    const char *refused = 0;
    DcLogLine line;
    uint32_t taken = DdfQuirks_Load(&s_ddfQuirks, &s_atoms, &s_ddf, &s_ddfArena, s_ddfReader.tokens, DDF_TOKEN_MAX,
                                    &refused);

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "quirks: ");
    U_sstream_put_ulonglong(&line.ss, taken);
    U_sstream_put_str(&line.ss, " built in");

    if (refused)
    {
        U_sstream_put_str(&line.ss, "; one refused: ");
        U_sstream_put_str(&line.ss, refused);
    }

    DcLog_LineEnd(&line);
}

/* The DDFs indexed before any actor runs, the index read-only after: both directories'
   constants first, then the generic part, the user's included, then the program's DDFs
   and the user's. A DDF is compiled on the core thread when a device asks for it. */
static void mainLoadDdf(void)
{
    const char *systemRoot = 0;
    DcLogLine line;
    uint32_t before;

    DdfIndex_Init(&s_ddf, &s_atoms);
    DdfGeneric_Init(&s_ddfGeneric, &s_atoms);
    Arena_Init(&s_ddfArena, s_ddfArenaStorage, MAIN_DDF_ARENA_BYTES);
    DdfScan_Init(&s_ddfScan, &s_ddfReader);

    if (s_setup.hasDdfRoot)
    {
        systemRoot = s_setup.ddfRoot;
        (void)DdfScan_Constants(&s_ddfScan, &s_ddf, systemRoot);
    }

    (void)DdfScan_Constants(&s_ddfScan, &s_ddf, s_setup.ddfUser);
    mainLoadItems();
    mainLoadCommands();
    mainLoadQuirks();

    if (systemRoot)
    {
        if (DdfScan_Directory(&s_ddfScan, &s_ddf, systemRoot, DDF_LOCATION_SYSTEM) == DC_OK)
            mainLogDdf(systemRoot, 0);
        else
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "the DDF directory cannot be read: devices are not matched");
    }

    before = s_ddf.stats.added;

    if (DdfScan_Directory(&s_ddfScan, &s_ddf, s_setup.ddfUser, DDF_LOCATION_USER) == DC_OK)
        mainLogDdf(s_setup.ddfUser, before);

    DdfLoad_Init(&s_ddfLoad, &s_ddf, &s_ddfGeneric, &s_ddfArena, &s_ddfReader, systemRoot, s_setup.ddfUser);
    mainLogArena();
    mainLogAtoms();

    if (s_ddfScan.stats.functionsUnknown != 0)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP);
        U_sstream_put_str(&line.ss, "generic functions neither native nor of a function file: ");
        U_sstream_put_ulonglong(&line.ss, s_ddfScan.stats.functionsUnknown);
        U_sstream_put_str(&line.ss, ", their items not parsed, read or written");
        DcLog_LineEnd(&line);
    }

    if (s_ddf.stats.refused == 0 && s_ddf.stats.full == 0 && s_ddfScan.stats.unreadable == 0 &&
        s_ddfScan.stats.genericRefused == 0)
        return;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "DDF files left out: ");
    U_sstream_put_ulonglong(&line.ss, s_ddf.stats.refused);
    U_sstream_put_str(&line.ss, " malformed, ");
    U_sstream_put_ulonglong(&line.ss, s_ddf.stats.full);
    U_sstream_put_str(&line.ss, " beyond the index, ");
    U_sstream_put_ulonglong(&line.ss, s_ddfScan.stats.unreadable);
    U_sstream_put_str(&line.ss, " unreadable, ");
    U_sstream_put_ulonglong(&line.ss, s_ddfScan.stats.genericRefused);
    U_sstream_put_str(&line.ss, " generic files refused");
    DcLog_LineEnd(&line);
}

/* The web app: its stats actor on the core queue, as the http actor's handler. */
static DcStatus mainStartWebapp(void)
{
    StatsActorConfig stats;
    DcStatus status;

    stats.version = DC_STR(DECONZ_VERSION);
    stats.hasNetwork = s_setup.hasNetwork;
    stats.hasHttp = 1;
    stats.ddfArena = &s_ddfArena;
    stats.ddf = &s_ddf;
    stats.ddfLoad = &s_ddfLoad;
    stats.atoms = &s_atoms;
    stats.startMs = s_startMs;
    status = StatsActor_Init(&stats);
    return status;
}

static void mainLogOpenSsl(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, "OpenSSL found: ");
    U_sstream_put_str(&line.ss, Openssl_Version());
    DcLog_LineEnd(&line);
}

static DcStatus mainCoreActorInit(void)
{
    CoreSetup setup = { .ddfLoad = &s_ddfLoad,
                        .ddfStatusMask = DDF_STATUS_DEFAULT,
                        .ddfGeneric = &s_ddfGeneric,
                        .atoms = &s_atoms,
                        .coordinatorModelId = DcStr_Bounded(s_setup.radioName, sizeof(s_setup.radioName)),
                        .coordinatorSwBuild = DC_STR(DECONZ_VERSION),
                        .quirks = &s_ddfQuirks };

    return CoreActor_Init(&setup);
}

static DcStatus mainStartRuntime(void)
{
    struct am_message_queue *core;
    DcStatus status;

    status = Rt_Init();

    if (status != DC_OK)
        return status;

    core = Rt_CreateQueue(RT_QUEUE_CORE, MAIN_CORE_QUEUE_CAPACITY);

    if (!core)
        return DC_ERR_NO_SPACE;

    status = Timer_Init();

    /* OpenSSL, before the threads: the alarm system's code is hashed by it; none, and no code is set or checked */
    if (status == DC_OK && Openssl_Init() == DC_OK)
        mainLogOpenSsl();
    else if (status == DC_OK)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "no OpenSSL 3 or 4 found: the alarm system's code is not set or checked");

    if (status == DC_OK)
        status = Store_Init(s_setup.database);

    if (status == DC_OK)
        status = mainCoreActorInit();

    if (status == DC_OK && s_setup.hasNetwork)
        status = NetActor_Init(&s_setup.net);

    if (status == DC_OK && s_setup.hasWebapp)
        status = mainStartWebapp();

    if (status == DC_OK && s_setup.hasRest)
        RestGraphicsApi_Init(s_setup.graphicsRoot, s_setup.graphicsUploads);

    if (status == DC_OK && s_setup.hasRest)
        status = RestActor_Init(s_setup.httpPort, DC_STR(DECONZ_VERSION),
                                DcStr_Bounded(s_setup.radioName, sizeof(s_setup.radioName)));

    if (status == DC_OK && (s_setup.hasWebapp || s_setup.hasRest))
        status = HttpActor_Init(&s_setup.http);

    if (status == DC_OK && s_setup.hasDiscovery)
        status = DiscoveryActor_Init(&s_setup.discovery);

    if (status == DC_OK)
        status = Supervisor_Init(s_setup.components, s_setup.componentCount, mainOnDone);

    if (status == DC_OK)
        status = Rt_StartQueueThread("core", core);

    if (status == DC_OK)
        status = Supervisor_RequestStart();

    return status;
}

/* Until the supervisor is done: every stop signal asks it to stop, which is idempotent. */
static void mainWait(void)
{
    PlSignal signal;
    int hasFailed;

    while (!mainIsDone(&hasFailed))
    {
        signal = Pl_SignalWait();

        if (signal == PL_SIGNAL_INTERRUPT)
        {
            DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "interrupted");
            Supervisor_RequestStop();
        }
        else if (signal == PL_SIGNAL_TERMINATE)
        {
            DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "terminated");
            Supervisor_RequestStop();
        }
        else if (signal == PL_SIGNAL_ERROR)
        {
            DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_APP, "waiting for signals failed, stopping");
            Supervisor_RequestStop();
            break;
        }
    }
}

static void mainLogMemory(void)
{
    RtStats stats;
    DcLogLine line;

    Rt_GetStats(&stats);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_RT);
    U_sstream_put_str(&line.ss, "runtime memory peak ");
    U_sstream_put_ulonglong(&line.ss, stats.memoryPeak);
    U_sstream_put_str(&line.ss, " of ");
    U_sstream_put_ulonglong(&line.ss, RT_MEMORY_BYTES);
    U_sstream_put_str(&line.ss, " bytes, refused ");
    U_sstream_put_ulonglong(&line.ss, stats.memoryRefused);
    U_sstream_put_str(&line.ss, ", messages refused ");
    U_sstream_put_ulonglong(&line.ss, stats.messagesRefused);
    U_sstream_put_str(&line.ss, ", sends failed ");
    U_sstream_put_ulonglong(&line.ss, stats.sendsFailed);
    DcLog_LineEnd(&line);
}

/* 0 to go on, else the exit code: --help, --version, or a refused option. */
static int mainOptions(int argc, char **argv, AppArgs *args)
{
    static const char version[] = "deCONZ prototype 4, version " DECONZ_VERSION "\n";
    static const char refused[] = "deconz: option not known: ";
    int bad;

    if (Args_Parse(argc, argv, args, &bad) != DC_OK)
    {
        Pl_ConsoleWrite(refused, sizeof(refused) - 1);
        Pl_ConsoleWrite(argv[bad], Dc_strnlen(argv[bad], 256));
        Pl_ConsoleWrite("\n", 1);
        Pl_ConsoleWrite(s_usage, sizeof(s_usage) - 1);
        return 2;
    }

    if (args->isHelp)
    {
        Pl_ConsoleWrite(s_usage, sizeof(s_usage) - 1);
        return -1;
    }

    if (args->isVersion)
    {
        Pl_ConsoleWrite(version, sizeof(version) - 1);
        return -1;
    }

    return 0;
}

int main(int argc, char **argv)
{
    AppArgs args;
    DcStatus status;
    int hasFailed = 1;
    int exitCode;

    s_startMs = Pl_MonotonicMs();
    exitCode = mainOptions(argc, argv, &args);

    if (exitCode == -1)
        return 0;

    if (exitCode != 0)
        return exitCode;

    if (Pl_SignalsInit() != DC_OK || DcLog_Init(DC_LOG_LEVEL_INFO) != DC_OK)
        return 1;

    if (U_thread_mutex_init(&s_process.lock) != 1 || DcLog_StartWriter() != DC_OK)
    {
        DcLog_Shutdown();
        return 1;
    }

    DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "deCONZ prototype 4, version " DECONZ_VERSION);

    if (args.deconzV2Ignored != 0)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "deCONZ v2 options given are not used yet");

    status = AppSetup_FromArgs(&args, &s_setup);

    if (status == DC_OK)
        status = mainMakeAtoms();

    if (status == DC_OK)
        mainLoadDdf();

    if (status == DC_OK)
        status = mainStartRuntime();

    if (status == DC_OK)
        mainWait();
    else
        DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_APP, "the runtime did not start");

    exitCode = 1;

    if (status == DC_OK && mainIsDone(&hasFailed) && !hasFailed)
        exitCode = 0;

    mainLogMemory();
    Rt_Shutdown();
    U_thread_mutex_destroy(&s_process.lock);
    DcLog_Shutdown();
    return exitCode;
}
