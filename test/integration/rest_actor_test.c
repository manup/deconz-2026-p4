/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The REST API on loopback (src/rest/rest_actor.h): the store, the model, the rest actor
   and the http actor started by the supervisor, a zll.db with a key of deCONZ v2's auth
   table and its kept bridge id. A key not known is deCONZ v2's unauthorized user but
   for GET /config, which answers what homebridge-deconz finds a gateway by; the key known
   lists the devices;
   POST /api from this host with a Host of localhost makes a key, which then lists them
   too and is in the table after the run; from elsewhere, a body that is no JSON or
   lacks its devicetype, legacy's errors; a resource or method this tree has not,
   legacy's not available; OPTIONS legacy's preflight. The web app's site on the same
   port, as the process has it, the probe its handler: its file and its path its, with
   its policy and no CORS origin, its WebSocket its and with its events; every other
   path, method and upgrade the API's; an upgrade on /api/<key>/devices/requests the
   socket of the handled requests' events, its key known. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "u_threads.h"
#include "harness.h"
#include "dc_log.h"
#include "pl.h"
#include "pl_net.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "lifecycle.h"
#include "supervisor.h"
#include "sql.h"
#include "store.h"
#include "arena.h"
#include "core_actor.h"
#include "tls.h"
#include "ddf_items.h"
#include "http_actor.h"
#include "rest_actor.h"
#include "rest_graphics_api.h"
#include "harness_atoms.h"
#include "http_msg.h"

#define TEST_PROBE RT_ACTOR_TEST_FIRST
#define TEST_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_KEY "1234567890"
#define TEST_BASIC_CONFIG                                                                                     \
    "{\"apiversion\":\"0.1.0\",\"bridgeid\":\"00212EFFFF0E212E\",\"datastoreversion\":\"93\",\"devicename\":"        \
    "\"ConBee II\",\"factorynew\":false,\"modelid\":\"deCONZ\",\"name\":\"Phoscon-GW\",\"replacesbridgeid\":null," \
    "\"starterkitid\":\"\",\"swversion\":\"0.1.0\"}"
#define TEST_LINK_PIR "{\"classid\":2020,\"description\":\"\",\"links\":[\"/groups/1\"],\"name\":\"pir\"," \
                      "\"owner\":\"" TEST_KEY "\",\"recycle\":false,\"type\":\"Link\"}"
#define TEST_POLICY "default-src 'self'"

#define TEST_ROOT "rest_actor_test.root"
#define TEST_INDEX "<!doctype html><title>p</title>"

typedef struct Test
{
    struct am_actor probe;
    U_Semaphore started;
    U_Semaphore done;
    int hasFailed;
} Test;

static Test s_test;
static char s_reply[16384];
static char s_uploads[PL_PATH_MAX];
static char s_shipped[PL_PATH_MAX];

/* the probe last: once it starts, every component before it has */
static const SupervisorComponent s_components[5] = {
    {"store", RT_ACTOR_STORE, 2000, 2000},
    {"model", RT_ACTOR_MODEL, 2000, 2000},
    {"rest", RT_ACTOR_REST, 2000, 2000},
    {"http", RT_ACTOR_HTTP, 2000, 2000},
    {"probe", TEST_PROBE, 2000, 2000},
};

/* The page's handler: its path answered, its socket taken, its events {"page":N}. */
static int testOnPage(struct am_message *msg)
{
    static uint32_t events;
    HttpMsgRequest request;
    HttpMsgAnswer answer;
    struct am_message *out;
    uint32_t slot;
    uint32_t cap;
    uint8_t *octets;

    if (msg->id == HTTP_M_EVENT_READY && HttpMsg_GetEventReady(msg, &slot) == DC_OK)
    {
        U_thread_msleep(20);
        octets = HttpStore_Begin(HttpActor_Store(), &cap);
        events++;
        out = Rt_NewMessage(TEST_PROBE, RT_ACTOR_HTTP, HTTP_M_EVENT);
        HttpMsg_PutEvent(out, slot,
                         HttpStore_Commit(HttpActor_Store(),
                                          (uint32_t)snprintf((char *)octets, cap, "{\"page\":%u}", events), 1),
                         HTTP_MSG_EVENT_LATEST, HTTP_MSG_STREAM_SITE, 0);
        Rt_Send(out);
        return AM_CB_STATUS_OK;
    }

    if (HttpMsg_GetRequest(msg, &request) != DC_OK || !HttpActor_Slot(request.slot, &cap))
        return AM_CB_STATUS_INVALID;

    memset(&answer, 0, sizeof(answer));
    answer.tag = request.tag;
    answer.slot = request.slot;
    answer.status = 200;
    answer.object = HTTP_STORE_NONE;
    answer.contentType = DC_STR("application/json");
    answer.cacheControl = DC_STR("no-store");
    answer.stream = HTTP_MSG_STREAM_SITE;

    if (request.isUpgrade)
        answer.status = 101;
    else
    {
        octets = HttpStore_Begin(HttpActor_Store(), &cap);
        memcpy(octets, "{\"page\":true}", 13);
        answer.object = HttpStore_Commit(HttpActor_Store(), 13, 1);
    }

    out = Rt_NewMessage(TEST_PROBE, RT_ACTOR_HTTP, HTTP_M_ANSWER);
    HttpMsg_PutAnswer(out, &answer);
    Rt_Send(out);
    return AM_CB_STATUS_OK;
}

static int testOnMessage(struct am_message *msg)
{
    uint16_t tag;

    if (msg->src == RT_ACTOR_HTTP)
        return testOnPage(msg);

    if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    if (msg->id == LIFECYCLE_M_START)
    {
        Lifecycle_Report(TEST_PROBE, tag, LIFECYCLE_STARTED);
        U_thread_semaphore_post(&s_test.started);
    }
    else
    {
        Lifecycle_Report(TEST_PROBE, tag, LIFECYCLE_STOPPED);
    }

    return AM_CB_STATUS_OK;
}

static void testOnDone(int hasFailed)
{
    s_test.hasFailed = hasFailed;
    U_thread_semaphore_post(&s_test.done);
}

/* A zll.db as legacy left one: its auth table, one key in it; a resource link Phoscon's app made, a
   row of an id that is none, and one of no JSON. */
static int testSeed(const char *path)
{
    SqlDb *db = 0;
    int isSeeded;

    (void)Pl_FileRemove(path);
    isSeeded = Sql_Init() == DC_OK && Sql_Open(path, &db) == DC_OK &&
               Sql_Exec(db, "CREATE TABLE auth (apikey TEXT PRIMARY KEY, devicetype TEXT, createdate TEXT, "
                            "lastusedate TEXT, useragent TEXT)") == DC_OK &&
               Sql_Exec(db, "INSERT INTO auth VALUES ('" TEST_KEY "', 'legacy#client', '2025-01-01T00:00:00', "
                            "'2025-01-01T00:00:00', 'curl')") == DC_OK &&
               Sql_Exec(db, "CREATE TABLE resourcelinks (id TEXT PRIMARY KEY, json TEXT)") == DC_OK &&
               Sql_Exec(db, "INSERT INTO resourcelinks VALUES ('3', '{\"classid\": 2020, \"links\": "
                            "[\"/groups/1\"], \"name\": \"pir\", \"owner\": \"" TEST_KEY "\", \"recycle\": false, "
                            "\"type\": \"Link\"}'), ('x', '{}'), ('4', '{\"name\":')") == DC_OK &&
               Sql_Exec(db, "CREATE TABLE config2 (key text PRIMARY KEY, value text)") == DC_OK &&
               Sql_Exec(db, "INSERT INTO config2 VALUES ('bridgeid', '00212EFFFF0E212E')") == DC_OK;

    if (db)
        Sql_Close(db);

    return isSeeded;
}

static uint32_t testKeysKept(const char *path)
{
    SqlStatement *statement = 0;
    SqlDb *db = 0;
    uint32_t count = 0;

    if (Sql_Open(path, &db) == DC_OK && Sql_Prepare(db, "SELECT count(*) FROM auth", &statement) == DC_OK &&
        Sql_Step(statement) == SQL_STEP_ROW)
        count = (uint32_t)Sql_ColumnInt64(statement, 0);

    if (statement)
        Sql_Finalize(statement);

    if (db)
        Sql_Close(db);

    return count;
}

/* 1 when the groups table holds the row of gid, its name and state as expected */
static int testGroupKept(const char *path, const char *gid, const char *name, const char *state)
{
    SqlStatement *statement = 0;
    SqlDb *db = 0;
    char text[2][32];
    int isKept = 0;

    if (Sql_Open(path, &db) == DC_OK &&
        Sql_Prepare(db, "SELECT name, state FROM groups WHERE gid = ?1", &statement) == DC_OK &&
        Sql_BindText(statement, 1, gid) == DC_OK && Sql_Step(statement) == SQL_STEP_ROW)
    {
        (void)Sql_ColumnText(statement, 0, text[0], sizeof(text[0]));
        (void)Sql_ColumnText(statement, 1, text[1], sizeof(text[1]));
        isKept = strcmp(text[0], name) == 0 && strcmp(text[1], state) == 0;
    }

    if (statement)
        Sql_Finalize(statement);

    if (db)
        Sql_Close(db);

    return isKept;
}

/* the built-in items and virtual sensors' types, as the program loads them */
#define TEST_GENERIC_ARENA_BYTES (2u * 1024u * 1024u)
static DdfGeneric s_generic;
ARENA_STORAGE(s_genericStorage, TEST_GENERIC_ARENA_BYTES);
static Arena s_genericArena;
static cj_token s_genericTokens[DDF_TOKEN_MAX];

static int testStart(const char *path)
{
    const char *refusal = 0;

    struct am_message_queue *core;
    struct am_message_queue *queue;
    HttpActorConfig config;

    memset(&config, 0, sizeof(config));
    Pl_AddressParse("127.0.0.1", 9, 0, &config.listeners[0]);
    Pl_AddressParse("::1", 3, 0, &config.listeners[1]);
    config.listenerCount = 2;
    config.siteCount = 2;
    config.sites[0].root = TEST_ROOT;
    config.sites[0].handler = TEST_PROBE;
    config.sites[0].path = DC_STR("/stats");
    config.sites[0].securityPolicy = DC_STR(TEST_POLICY);
    config.sites[1].handler = RT_ACTOR_REST;
    config.sites[1].prefix = DC_STR("/api");
    config.sites[1].isApi = 1;
    config.sites[1].eventSlots = 1;
    config.sites[1].takesFile = RestGraphicsApi_TakesFile;
    config.sites[1].fileBytesMax = GRAPHICS_FILE_BYTES_MAX;

    if (Pl_MakeDirs(TEST_ROOT "/api") != DC_OK ||
        Pl_WriteFile(TEST_ROOT "/index.html", (const uint8_t *)TEST_INDEX, sizeof(TEST_INDEX) - 1, 0) != DC_OK ||
        Pl_WriteFile(TEST_ROOT "/api/config", (const uint8_t *)"shadowed", 8, 0) != DC_OK)
        return 0;

    if (Rt_Init() != DC_OK)
        return 0;

    /* OpenSSL before the threads, as main.c loads it: an alarm code is hashed by it, where there is one */
    (void)Tls_Init();
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    Arena_Init(&s_genericArena, s_genericStorage, TEST_GENERIC_ARENA_BYTES);
    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    queue = Rt_CreateQueue(TEST_QUEUE, 32);

    if (!core || !queue || Timer_Init() != DC_OK || Store_Init(path) != DC_OK ||
        DdfItems_Load(&s_generic, &s_genericArena, s_genericTokens, DDF_TOKEN_MAX, &refusal) == 0 ||
        CoreActor_Init(0, 0, &s_generic, Harness_Atoms()) != DC_OK ||
        RestActor_Init(8080, DC_STR("0.1.0"), DC_STR("ConBee II")) != DC_OK ||
        HttpActor_Init(&config) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.probe, TEST_PROBE, testOnMessage);

    if (Rt_RegisterActor(&s_test.probe, TEST_QUEUE) != DC_OK || Supervisor_Init(s_components, 5, testOnDone) != DC_OK)
        return 0;

    return Rt_StartQueueThread("core", core) == DC_OK && Rt_StartQueueThread("probe", queue) == DC_OK &&
           Supervisor_RequestStart() == DC_OK;
}

static int testWait(PlSocket *socket, uint8_t wants)
{
    PlPoll entry;
    uint32_t ready;

    entry.socket = socket;
    entry.wants = wants;
    entry.ready = 0;
    return Pl_Poll(&entry, 1, 5000, &ready) == DC_OK && ready == 1;
}

/* One request of length octets on a connection of its own, the answer whole in s_reply;
   its body, or 0. */
static const char *testAskOctets(const char *host, uint16_t port, const char *request, uint32_t length)
{
    uint32_t have = 0;
    uint32_t got;
    uint32_t sent;
    unsigned long body;
    const char *end;
    PlAddress address;
    PlSocket socket;

    s_reply[0] = '\0';

    if (Pl_AddressParse(host, (uint32_t)strlen(host), port, &address) != DC_OK ||
        Pl_TcpConnect(&socket, &address) != DC_OK || !testWait(&socket, PL_POLL_WRITE) ||
        Pl_TcpConnected(&socket) != DC_OK)
        return 0;

    while (length > 0 && testWait(&socket, PL_POLL_WRITE) &&
           Pl_TcpWrite(&socket, (const uint8_t *)request, length, &sent) == DC_OK)
    {
        request += sent;
        length -= sent;
    }

    while (have < sizeof(s_reply) - 1 && testWait(&socket, PL_POLL_READ) &&
           Pl_TcpRead(&socket, (uint8_t *)s_reply + have, sizeof(s_reply) - 1 - have, &got) == DC_OK && got > 0)
    {
        have += got;
        s_reply[have] = '\0';
        end = strstr(s_reply, "\r\n\r\n");
        body = 0;

        if (end && strstr(s_reply, "Content-Length: "))
            body = strtoul(strstr(s_reply, "Content-Length: ") + 16, 0, 10);

        if (end && (uint32_t)(end + 4 + body - s_reply) <= have)
            break;
    }

    Pl_SocketClose(&socket);
    end = strstr(s_reply, "\r\n\r\n");

    if (!end)
        return 0;

    return end + 4;
}

static const char *testAsk(const char *host, uint16_t port, const char *request)
{
    return testAskOctets(host, port, request, (uint32_t)strlen(request));
}

/* 1 when text is in the length octets at octets, zeros among them. */
static int testFind(const char *octets, uint32_t length, const char *text)
{
    uint32_t size = (uint32_t)strlen(text);
    uint32_t i;

    for (i = 0; i + size <= length; i++)
    {
        if (memcmp(octets + i, text, size) == 0)
            return 1;
    }

    return 0;
}

static int testIs(const char *body, const char *status, const char *expected)
{
    return body && strncmp(s_reply, status, strlen(status)) == 0 && strcmp(body, expected) == 0;
}

static const char s_configFirst[] = "{\"UTC\":\"";
static const char s_stateFirst[] = "{\"alarmsystems\":{\"1\":{\"config\":{\"armed_away_entry_delay\":120,";

static void testKeys(uint16_t port, uint16_t port6)
{
    char request[512];
    char key[16];
    const char *body;

    body = testAsk("127.0.0.1", port, "GET /api/NOTAKEY000/devices HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 403", "[{\"error\":{\"address\":\"/devices\",\"description\":\"unauthorized user\",\"type\":1}}]"),
          "a key not known: legacy's unauthorized user, 403, its address the path after the key");
    CHECK(strstr(s_reply, "Access-Control-Allow-Origin: *\r\n") && strstr(s_reply, "Content-Type: application/json; charset=utf-8\r\n") &&
          !strstr(s_reply, "Content-Security-Policy"),
          "with legacy's CORS origin and its type, not the page's policy");
    body = testAsk("127.0.0.1", port, "GET /api/config HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", TEST_BASIC_CONFIG),
          "GET /api/config without a key: the basic config, its bridge id the one kept while no network is up, a "
          "radio's name; no UTC, no whitelist, as homebridge-deconz needs to find the gateway and to tell a lost key");
    body = testAsk("127.0.0.1", port, "GET /api/NOTAKEY000/config HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", TEST_BASIC_CONFIG), "and with a key not known");
    body = testAsk("127.0.0.1", port, "PUT /api/config HTTP/1.1\r\nHost: localhost\r\nContent-Length: 2\r\n\r\n{}");
    CHECK(testIs(body, "HTTP/1.1 403", "[{\"error\":{\"address\":\"/\",\"description\":\"unauthorized user\",\"type\":1}}]"),
          "a PUT without a key: unauthorized");
    body = testAsk("127.0.0.1", port, "GET /api/NOTAKEY000/config/whitelist HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 403", 12) == 0, "a path below /config without a key: unauthorized");

    body = testAsk("::1", port6, "GET /api/" TEST_KEY "/devices HTTP/1.1\r\nHost: [::1]:8080\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "[]"), "the key of zll.db's auth table: the devices, none yet");
    body = testAsk("::1", port6, "GET /api/" TEST_KEY "/devices/00:21:2e:ff:ff:00:00:09/introspect HTTP/1.1\r\n"
                                 "Host: [::1]:8080\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "{\"introspect\": false}"), "a device's introspect, deCONZ v2's of any device");
    body = testAsk("::1", port6, "GET /api/" TEST_KEY "/devices/00:21:2e:ff:ff:00:00:09-01-1000/state/buttonevent/introspect "
                                 "HTTP/1.1\r\nHost: [::1]:8080\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", ""), "an item's of a sub-device not known: a 404 of no body");

    body = testAsk("127.0.0.1", port, "POST /api HTTP/1.1\r\nHost: localhost:8080\r\nContent-Length: 24\r\n\r\n"
                                      "{\"devicetype\":\"p4#test\"}");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strncmp(body, "[{\"success\":{\"username\":\"", 25) == 0 &&
          strlen(body) == 25 + 10 + 4 && strcmp(body + 35, "\"}}]") == 0,
          "POST /api from this host, Host localhost: a key, ten characters as legacy makes one");
    memset(key, 0, sizeof(key));

    if (body && strlen(body) >= 35)
        memcpy(key, body + 25, 10);

    CHECK(strspn(key, "0123456789ABCDEF") == 10, "in upper-case hex");
    snprintf(request, sizeof(request), "GET /api/%s/devices HTTP/1.1\r\nHost: localhost\r\n\r\n", key);
    body = testAsk("127.0.0.1", port, request);
    CHECK(testIs(body, "HTTP/1.1 200", "[]"), "which is known at once");

    body = testAsk("127.0.0.1", port, "POST /api HTTP/1.1\r\nHost: 192.168.178.47\r\nContent-Length: 24\r\n\r\n"
                                      "{\"devicetype\":\"p4#test\"}");
    CHECK(testIs(body, "HTTP/1.1 403", "[{\"error\":{\"address\":\"/\",\"description\":\"link button not pressed\",\"type\":101}}]"),
          "a Host not this host's name: link button not pressed");
    body = testAsk("127.0.0.1", port, "POST /api HTTP/1.1\r\nHost: localhost\r\nX-Forwarded-For: 192.168.178.20\r\n"
                                      "Content-Length: 24\r\n\r\n{\"devicetype\":\"p4#test\"}");
    CHECK(testIs(body, "HTTP/1.1 403", "[{\"error\":{\"address\":\"/\",\"description\":\"link button not pressed\",\"type\":101}}]"),
          "nor through a proxy on this host");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 &&
              strncmp(body, s_configFirst, sizeof(s_configFirst) - 1) == 0 &&
              strstr(body, "\",\"apiversion\":\"0.1.0\",\"bridgeid\":\"00212EFFFF0E212E\",\"datastoreversion\":\"93\","
                           "\"devicename\":\"ConBee II\",\"factorynew\":false,\"fwversion\":\"0x00000000\",") &&
              strstr(body, "\"linkbutton\":false,\"localtime\":\"") && strstr(body, "\"timezone\":\"") &&
              strstr(body, "\",\"modelid\":\"deCONZ\",\"name\":\"Phoscon-GW\"") &&
              strstr(body, "\"websocketnotifyall\":true,\"websocketport\":8080,\"whitelist\":{},\"zigbeechannel\":0}"),
          "GET /config: deCONZ v2's keys a client needs, in a QMap's order; no network yet, so the bridge id kept and "
          "no firmware's version, which homebridge-deconz reads as a string of ten");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY " HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strncmp(body, s_stateFirst, sizeof(s_stateFirst) - 1) == 0 &&
              strstr(body, "},\"groups\":{},\"lights\":{},\"resourcelinks\":{\"3\":" TEST_LINK_PIR "},"
                           "\"rules\":{},\"schedules\":{},\"sensors\":{}}"),
          "GET /api/<key>: the whole state, every resource there, as Home Assistant needs them");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 13\r\n\r\n{\"unlock\":60}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/config/unlock\":60}}]"),
          "PUT /config unlock: the gateway unlocked for a minute, as the Phoscon App's unlock gateway");
    body = testAsk("127.0.0.1", port, "POST /api HTTP/1.1\r\nHost: 192.168.178.47\r\nContent-Length: 24\r\n\r\n"
                                      "{\"devicetype\":\"p4#test\"}");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strncmp(body, "[{\"success\":{\"username\":\"", 25) == 0,
          "unlocked: a key for a client of another host");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 12\r\n\r\n{\"unlock\":0}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/config/unlock\":0}}]"), "unlock 0 locks it again");
    body = testAsk("127.0.0.1", port, "POST /api HTTP/1.1\r\nHost: 192.168.178.47\r\nContent-Length: 24\r\n\r\n"
                                      "{\"devicetype\":\"p4#test\"}");
    CHECK(testIs(body, "HTTP/1.1 403", "[{\"error\":{\"address\":\"/\",\"description\":\"link button not pressed\",\"type\":101}}]"),
          "locked: link button not pressed again");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 14\r\n\r\n{\"unlock\":601}");
    CHECK(testIs(body, "HTTP/1.1 400", "[{\"error\":{\"address\":\"/config/unlock\","
                                      "\"description\":\"invalid value, 601, for parameter, unlock\",\"type\":7}}]"),
          "past legacy's 600 s: invalid value");
    body = testAsk("127.0.0.1", port, "POST /api HTTP/1.1\r\nHost: localhost\r\nContent-Length: 5\r\n\r\n{\"de\"");
    CHECK(testIs(body, "HTTP/1.1 400", "[{\"error\":{\"address\":\"/\",\"description\":\"body contains invalid JSON\",\"type\":2}}]"),
          "a body that is no JSON: invalid JSON");
    body = testAsk("127.0.0.1", port, "POST /api HTTP/1.1\r\nHost: localhost\r\nContent-Length: 2\r\n\r\n{}");
    CHECK(testIs(body, "HTTP/1.1 400", "[{\"error\":{\"address\":\"/\",\"description\":\"missing parameters in body\",\"type\":5}}]"),
          "no devicetype: missing parameters");
}

/* /alarmsystems through the actors: system 1 made, POST 501 of no body, its name set; with an
   OpenSSL, a code set and armed away by it, its delays of 0 run out on the core's timer */
static void testAlarm(uint16_t port)
{
    static const char code[] = "{\"code0\": \"1234\", \"armed_away_exit_delay\": 0}";
    char request[512];
    const char *body;
    uint64_t untilMs;

    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/alarmsystems HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strncmp(body, "{\"1\":{\"config\":{", 15) == 0 &&
              strstr(body, "\"name\":\"default\",\"state\":{\"armstate\":\"disarmed\",\"seconds_remaining\":0}}}"),
          "GET /alarmsystems: system 1, default, disarmed");
    body = testAsk("127.0.0.1", port, "POST /api/" TEST_KEY "/alarmsystems HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 2\r\n\r\n{}");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 501", 12) == 0 && body[0] == '\0', "POST /alarmsystems: 501, of no body");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/alarmsystems/1 HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 16\r\n\r\n{\"name\": \"Haus\"}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/alarmsystems/1/name\":\"Haus\"}}]"), "its name set");

    if (strcmp(Tls_BackendName(), "none") == 0)
        return;

    (void)snprintf(request, sizeof(request),
                   "PUT /api/" TEST_KEY "/alarmsystems/1/config HTTP/1.1\r\nHost: localhost\r\nContent-Length: %u\r\n\r\n%s",
                   (unsigned)(sizeof(code) - 1), code);
    body = testAsk("127.0.0.1", port, request);
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/alarmsystems/1/config/armed_away_exit_delay\":0}},"
                                       "{\"success\":{\"/alarmsystems/1/config/configured\":true}}]"),
          "its code set by OpenSSL's scrypt, its exit delay 0");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/alarmsystems/1/arm_away HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 17\r\n\r\n{\"code0\": \"1234\"}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/alarmsystems/1/config/armmode\":\"armed_away\"}}]"),
          "armed away by its code");
    untilMs = Pl_MonotonicMs() + 4000;

    do
        body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/alarmsystems/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    while (body && !strstr(body, "\"armstate\":\"armed_away\"") && Pl_MonotonicMs() < untilMs);

    CHECK(body && strstr(body, "\"armstate\":\"armed_away\""), "armed away once its exit delay and arming ran out");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/alarmsystems/1/disarm HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 17\r\n\r\n{\"code0\": \"1234\"}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/alarmsystems/1/config/armmode\":\"disarmed\"}}]"),
          "disarmed by its code");
}

static void testNotAvailable(uint16_t port)
{
    const char *body;

    body = testAsk("127.0.0.1", port, "GET /api HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strstr(s_reply, "HTTP/1.1 404") == s_reply && strstr(body, "\"type\":3") != 0,
          "GET /api, which legacy's handlers leave: resource not available, as any GET left");

    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/devices/00:21:2e:ff:ff:00:00:01 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", "") && strstr(s_reply, "Content-Length: 0\r\n"),
          "a device not known: legacy's 404 of no body");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/devices/notamac HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", ""), "nor one that is no mac");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/devices/00:21:2e:ff:ff:00:00:01/neighbors HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", "") && strstr(s_reply, "Content-Length: 0\r\n"),
          "the neighbours of a device not known: a 404 of no body too");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/devices/00:21:2e:ff:ff:00:00:01/position HTTP/1.1\r\n"
                                      "Host: localhost\r\nContent-Length: 16\r\n\r\n{\"x\": 1, \"y\": 2}");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/devices/00:21:2e:ff:ff:00:00:01/position\","
                                      "\"description\":\"resource, /devices/00:21:2e:ff:ff:00:00:01/position, not "
                                      "available\",\"type\":3}}]"),
          "the place of a device not known: resource not available");

    body = testAsk("127.0.0.1", port, "POST /api/" TEST_KEY "/devices/00:21:2e:ff:ff:00:00:01/subdevices/"
                                      "00:21:2e:ff:ff:00:00:01-01/commands HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 18\r\n\r\n[{\"command\":\"on\"}]");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0 && strstr(body, "\"type\":3"),
          "commands to a device not known: resource not available");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/devices/requests/7 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/devices/requests/7\","
                                      "\"description\":\"resource, /devices/requests/7, not available\",\"type\":3}}]"),
          "a request not open: resource not available, as one handled is forgotten");
    body = testAsk("127.0.0.1", port, "DELETE /api/" TEST_KEY "/devices/requests/7 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0, "nor to be cancelled");

    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/touchlink HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/touchlink\",\"description\":\"resource, /touchlink, not available\",\"type\":3}}]"),
          "a resource this tree has not yet: legacy's resource not available");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/schedules HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "{}"), "no schedules: an empty object, as legacy's");
    body = testAsk("127.0.0.1", port,
                   "POST /api/" TEST_KEY "/schedules HTTP/1.1\r\nHost: localhost\r\nContent-Length: 117\r\n\r\n"
                   "{\"name\": \"Later\", \"command\": {\"address\": \"/api/x/lights/1/state\", \"method\": \"PUT\", "
                   "\"body\": {}}, \"time\": \"PT01:00:00\"}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "POST /schedules: a timer made, its id");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/schedules/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 &&
              strstr(body, "\"command\":{\"address\":\"/api/x/lights/1/state\",\"body\":{},\"method\":\"PUT\"}") &&
              strstr(body, "\"name\":\"Later\"") && strstr(body, "\"status\":\"enabled\"") &&
              strstr(body, "\"time\":\"PT01:00:00\""),
          "GET /schedules/<id>: its command, name, status and time");
    body = testAsk("127.0.0.1", port, "DELETE /api/" TEST_KEY "/schedules/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":\"/schedules/1 deleted.\"}]"), "DELETE: legacy's answer");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/sensors HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "{}"), "no sensors: an empty object, as legacy's");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/sensors/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/sensors/1\",\"description\":\"resource, /sensors/1, not available\",\"type\":3}}]"),
          "a sensor not known: resource not available");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/lights HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "{}"), "no lights: an empty object, as legacy's");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/lights/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/lights/1\",\"description\":\"resource, /lights/1, not available\",\"type\":3}}]"),
          "a light not known: legacy's resource not available");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/lights/1/state HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 11\r\n\r\n{\"on\":true}");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/lights/1\","
                                      "\"description\":\"resource, /lights/1, not available\",\"type\":3}}]"),
          "a state of a light not known: resource not available, of the light, as legacy's");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/lights/1 HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 15\r\n\r\n{\"name\":\"Desk\"}");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/lights/1\","
                                      "\"description\":\"resource, /lights/1, not available\",\"type\":3}}]"),
          "a rename of a light not known: resource not available, as deCONZ v2's");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/devices HTTP/1.1\r\nHost: localhost\r\nContent-Length: 2\r\n\r\n{}");
    CHECK(testIs(body, "HTTP/1.1 404",
                 "[{\"error\":{\"address\":\"/devices\",\"description\":\"method, PUT, not available for resource, /devices\",\"type\":4}}]"),
          "a method a resource has not: legacy's method not available");
    body = testAsk("127.0.0.1", port, "OPTIONS /api/" TEST_KEY "/devices HTTP/1.1\r\nHost: localhost\r\nOrigin: http://phoscon\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 &&
          strstr(s_reply, "Access-Control-Allow-Origin: http://phoscon\r\n") &&
          strstr(s_reply, "Access-Control-Allow-Methods: POST, GET, OPTIONS, PUT, DELETE\r\n") &&
          strstr(s_reply, "Access-Control-Allow-Headers: Authorization, Access-Control-Allow-Origin, Content-Type\r\n"),
          "OPTIONS: legacy's preflight, the request's origin echoed");
}

/* PUT /config's permitjoin: with no network up here, its values checked
   and then refused for the network; every other way of asking answered as legacy's. */
static void testConfig(uint16_t port)
{
    const char *body;

    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 18\r\n\r\n{\"permitjoin\": 60}");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 503", 12) == 0 && strstr(body, "\"address\":\"/config/permitjoin\"") &&
              strstr(body, "\"type\":951"),
          "permitjoin while no network is up: refused, busy");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 19\r\n\r\n{\"permitjoin\": 300}");
    CHECK(testIs(body, "HTTP/1.1 400",
                 "[{\"error\":{\"address\":\"/config/permitjoin\","
                 "\"description\":\"invalid value, 300, for parameter, permitjoin\",\"type\":7}}]"),
          "past 254, which one permit holds: invalid value, its text as legacy's");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 20\r\n\r\n{\"permitjoin\": \"60\"}");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 400", 12) == 0 && strstr(body, "\"type\":7"), "a string: invalid value");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 2\r\n\r\n{}");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 400", 12) == 0 && strstr(body, "\"type\":5"), "none: missing parameters");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 1\r\n\r\n{");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 400", 12) == 0 && strstr(body, "\"type\":2"), "no JSON: invalid JSON");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/config/x HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0 && strstr(body, "\"type\":3"),
          "a path below it: resource not available");
}

/* A WebSocket's handshake on path: what came within a second, the head and any frames, in s_reply. */
/* The store full, as answers to slow clients might leave it: 503, to ask again in a second;
   then with room again, the answer. */
static void testStoreFull(uint16_t port)
{
    uint32_t cap;
    uint32_t filler;
    const char *body;

    (void)HttpStore_Begin(HttpActor_Store(), &cap);
    filler = HttpStore_Commit(HttpActor_Store(), cap, 1);
    CHECK(filler != HTTP_STORE_NONE, "the store filled by one object");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/devices HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 503 ", 13) == 0 && strstr(s_reply, "Retry-After: 1\r\n") &&
          strstr(s_reply, "Content-Length: 0\r\n"), "no room for the answer: 503, Retry-After 1, no body");
    HttpStore_Release(HttpActor_Store(), filler);
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/devices HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "[]"), "the object let go: the answer as before");
}

static void testUpgrade(uint16_t port, const char *path, const char *until)
{
    char request[512];
    uint32_t have = 0;
    uint32_t got;
    uint32_t sent;
    uint64_t untilMs = Pl_MonotonicMs() + 1000;
    PlAddress address;
    PlSocket socket;

    s_reply[0] = '\0';
    snprintf(request, sizeof(request),
             "GET %s HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n",
             path);

    if (Pl_AddressParse("127.0.0.1", 9, port, &address) != DC_OK || Pl_TcpConnect(&socket, &address) != DC_OK ||
        !testWait(&socket, PL_POLL_WRITE) || Pl_TcpConnected(&socket) != DC_OK ||
        Pl_TcpWrite(&socket, (const uint8_t *)request, (uint32_t)strlen(request), &sent) != DC_OK)
        return;

    /* a frame's head is binary: the payload looked for past it, by memmem's way */
    while (Pl_MonotonicMs() < untilMs && have < sizeof(s_reply) - 1 && testWait(&socket, PL_POLL_READ) &&
           Pl_TcpRead(&socket, (uint8_t *)s_reply + have, sizeof(s_reply) - 1 - have, &got) == DC_OK && got > 0)
    {
        have += got;
        s_reply[have] = '\0';

        if (strstr(s_reply, "\r\n\r\n") && (!until || strncmp(s_reply, "HTTP/1.1 101", 12) != 0 ||
                                              testFind(s_reply, have, until)))
            break;
    }

    Pl_SocketClose(&socket);
}

static void testMerged(uint16_t port)
{
    const char *body;

    body = testAsk("127.0.0.1", port, "GET / HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "<!doctype html><title>p</title>") &&
          strstr(s_reply, "Content-Security-Policy: " TEST_POLICY "\r\n") && !strstr(s_reply, "Access-Control-Allow-Origin"),
          "the page's file on the API's port: with its policy, no CORS origin");
    body = testAsk("127.0.0.1", port, "GET /api/config HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(body, "\"bridgeid\"") && !strstr(body, "shadowed") &&
              strstr(s_reply, "Access-Control-Allow-Origin: *\r\n"),
          "a path under /api the API's, though the page's root has a file of its name");
    body = testAsk("127.0.0.1", port, "GET /stats HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "{\"page\":true}") && strstr(s_reply, "Content-Security-Policy: ") &&
          !strstr(s_reply, "Access-Control-Allow-Origin"),
          "its path its handler's, with its policy");
    body = testAsk("127.0.0.1", port, "POST /stats HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 405", 12) == 0, "another method on its path: 405, the page's");
    body = testAsk("127.0.0.1", port, "POST / HTTP/1.1\r\nHost: localhost\r\nContent-Length: 0\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0 && strstr(body, "\"type\":3") &&
          strstr(s_reply, "Access-Control-Allow-Origin: *\r\n"),
          "another method on its file's path: the API's, resource not available");
    body = testAsk("127.0.0.1", port, "OPTIONS / HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(s_reply, "Access-Control-Allow-Methods: "),
          "OPTIONS on any path: legacy's preflight");

    testUpgrade(port, "/stats", "{\"page\":");
    CHECK(strncmp(s_reply, "HTTP/1.1 101", 12) == 0 && testFind(s_reply, sizeof(s_reply) - 1, "{\"page\":"),
          "a WebSocket on the page's path: its handler's, with its events");
    testUpgrade(port, "/", 0);
    CHECK(strncmp(s_reply, "HTTP/1.1 101", 12) == 0,
          "one on any other path, / as Home Assistant opens it: legacy's event stream, no key needed");
    testUpgrade(port, "/api/" TEST_KEY "/devices/requests", 0);
    CHECK(strncmp(s_reply, "HTTP/1.1 101", 12) == 0, "one on /devices/requests with its key: the requests' socket");
    testUpgrade(port, "/api/0000000000/devices/requests", 0);
    CHECK(strncmp(s_reply, "HTTP/1.1 403", 12) == 0 && strstr(s_reply, "Access-Control-Allow-Origin: *\r\n"),
          "with a key not known: refused, unauthorized");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/devices/requests HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0 && strstr(body, "\"type\":3"),
          "its path as a GET: resource not available, as no list of the open requests is built");
}

/* the legacy stream's socket: its frames' text payloads read for ms, each counted by what it
   has, up to sizeof(text) octets kept */
static uint32_t testStream(PlSocket *socket, uint32_t ms, char *text, uint32_t cap)
{
    uint8_t buffer[4096];
    uint32_t have = 0;
    uint32_t used = 0;
    uint32_t frames = 0;
    uint32_t got;
    uint32_t length;
    uint32_t head;
    uint64_t untilMs = Pl_MonotonicMs() + ms;
    PlPoll entry;
    uint32_t ready;

    text[0] = '\0';

    while (Pl_MonotonicMs() < untilMs)
    {
        entry.socket = socket;
        entry.wants = PL_POLL_READ;
        entry.ready = 0;

        if (Pl_Poll(&entry, 1, 50, &ready) != DC_OK || ready == 0)
            continue;

        if (Pl_TcpRead(socket, buffer + have, sizeof(buffer) - have, &got) != DC_OK || got == 0)
            break;

        have += got;

        /* a server's frames: unmasked, a length of 7 bits or 16 */
        while (have >= 2)
        {
            length = buffer[1] & 0x7fu;
            head = 2;

            if (length == 126)
            {
                if (have < 4)
                    break;

                length = (uint32_t)buffer[2] << 8 | buffer[3];
                head = 4;
            }

            if (have < head + length)
                break;

            if ((buffer[0] & 0x0fu) == 1 && used + length + 2 < cap)
            {
                memcpy(text + used, buffer + head, length);
                used += length;
                text[used] = '\n';
                used++;
                text[used] = '\0';
                frames++;
            }

            memmove(buffer, buffer + head + length, have - head - length);
            have -= head + length;
        }
    }

    return frames;
}

static uint32_t testCount(const char *text, const char *needle)
{
    uint32_t count = 0;

    while ((text = strstr(text, needle)) != 0)
    {
        count++;
        text++;
    }

    return count;
}

/* A virtual sensor made, written and deleted with a socket on legacy's stream: an event a
   state set, a config one only for a change, none for a repeat, its deletion told; the
   events' own message never refused (sendsFailed). */
static void testVirtualEvents(uint16_t port)
{
    static char events[4096];
    char request[512];
    char reply[256];
    const char *body;
    uint32_t have = 0;
    uint32_t got;
    uint32_t sent;
    PlAddress address;
    PlSocket socket;
    RtStats stats;

    body = testAsk("127.0.0.1", port,
                   "POST /api/" TEST_KEY "/sensors HTTP/1.1\r\nHost: localhost\r\nContent-Length: 138\r\n\r\n"
                   "{\"name\": \"Away\", \"modelid\": \"flag\", \"swversion\": \"1.0\", \"type\": \"CLIPGenericFlag\", "
                   "\"uniqueid\": \"clip-away\", \"manufacturername\": \"Phoscon\"}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "a CLIPGenericFlag made, its id 1");

    snprintf(request, sizeof(request),
             "GET / HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
    reply[0] = '\0';

    if (Pl_AddressParse("127.0.0.1", 9, port, &address) != DC_OK || Pl_TcpConnect(&socket, &address) != DC_OK ||
        !testWait(&socket, PL_POLL_WRITE) || Pl_TcpConnected(&socket) != DC_OK ||
        Pl_TcpWrite(&socket, (const uint8_t *)request, (uint32_t)strlen(request), &sent) != DC_OK)
    {
        CHECK(0, "a socket on legacy's stream");
        return;
    }

    while (!strstr(reply, "\r\n\r\n") && have < sizeof(reply) - 1 && testWait(&socket, PL_POLL_READ) &&
           Pl_TcpRead(&socket, (uint8_t *)reply + have, 1, &got) == DC_OK && got == 1)
    {
        have++;
        reply[have] = '\0';
    }

    CHECK(strncmp(reply, "HTTP/1.1 101", 12) == 0, "a socket on legacy's stream");
    (void)testStream(&socket, 300, events, sizeof(events));

    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/sensors/1/state HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 14\r\n\r\n{\"flag\": true}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/sensors/1/state/flag\":true}}]"), "its state set");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/sensors/1/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 13\r\n\r\n{\"on\": false}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/sensors/1/config/on\":false}}]"), "its config set");
    body = testAsk("127.0.0.1", port, "PUT /api/" TEST_KEY "/sensors/1/config HTTP/1.1\r\nHost: localhost\r\n"
                                      "Content-Length: 13\r\n\r\n{\"on\": false}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/sensors/1/config/on\":false}}]"), "and again, the same");
    body = testAsk("127.0.0.1", port, "DELETE /api/" TEST_KEY "/sensors/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "and deleted");

    (void)testStream(&socket, 600, events, sizeof(events));
    Pl_SocketClose(&socket);
    CHECK(testCount(events, "\"r\":\"sensors\"") == 3 && testCount(events, "\"flag\":true") == 1 &&
              testCount(events, "\"config\":{\"on\":false") == 1 && testCount(events, "\"e\":\"deleted\"") == 1,
          "on the stream: its state event, one config event of the change and none of the repeat, its deletion");
    Rt_GetStats(&stats);
    CHECK(stats.sendsFailed == 0, "no message refused: the changes' own told after each call");
}

/* A schedule's command run as legacy runs it, through the REST API's routes: a timer of a
   second that sets a CLIP flag; then deleted, as it deletes itself. */
static void testScheduleFires(uint16_t port)
{
    char request[512];
    const char *body;
    const char *at;
    uint32_t i;
    int isSet = 0;
    unsigned id = 0;

    body = testAsk("127.0.0.1", port,
                   "POST /api/" TEST_KEY "/sensors HTTP/1.1\r\nHost: localhost\r\nContent-Length: 140\r\n\r\n"
                   "{\"name\": \"Timer\", \"modelid\": \"flag\", \"swversion\": \"1.0\", \"type\": \"CLIPGenericFlag\", "
                   "\"uniqueid\": \"clip-timer\", \"manufacturername\": \"Phoscon\"}");
    at = 0;

    if (body)
        at = strstr(body, "\"id\":\"");

    if (at)
        id = (unsigned)strtoul(at + 6, 0, 10);

    CHECK(id != 0, "a CLIP flag made");
    snprintf(request, sizeof(request),
             "POST /api/" TEST_KEY "/schedules HTTP/1.1\r\nHost: localhost\r\nContent-Length: %u\r\n\r\n"
             "{\"command\": {\"address\": \"/api/any/sensors/%u/state\", \"method\": \"PUT\", "
             "\"body\": {\"flag\": true}}, \"time\": \"PT00:00:01\"}",
             (unsigned)(115 + (id > 9)), id);
    body = testAsk("127.0.0.1", port, request);
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0, "a schedule of it in a second");

    for (i = 0; i < 40 && !isSet; i++)
    {
        U_thread_msleep(100);
        snprintf(request, sizeof(request), "GET /api/" TEST_KEY "/sensors/%u HTTP/1.1\r\nHost: localhost\r\n\r\n",
                 id);
        body = testAsk("127.0.0.1", port, request);
        isSet = body && strstr(body, "\"flag\":true") != 0;
    }

    CHECK(isSet, "its command run at its time: the flag set");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/schedules HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "{}"), "then deleted, as it deletes itself");
}

/* a CLIP flag made, its id */
static unsigned testVirtual(uint16_t port, const char *name, const char *type);

static unsigned testFlag(uint16_t port, const char *name)
{
    return testVirtual(port, name, "CLIPGenericFlag");
}

/* a virtual sensor of type made, its id */
static unsigned testVirtual(uint16_t port, const char *name, const char *type)
{
    char request[512];
    char json[256];
    const char *body;
    const char *at;

    snprintf(json, sizeof(json),
             "{\"name\": \"%s\", \"modelid\": \"clip\", \"swversion\": \"1.0\", \"type\": \"%s\", "
             "\"uniqueid\": \"clip-%s\", \"manufacturername\": \"Phoscon\"}",
             name, type, name);
    snprintf(request, sizeof(request),
             "POST /api/" TEST_KEY "/sensors HTTP/1.1\r\nHost: localhost\r\nContent-Length: %u\r\n\r\n%s",
             (unsigned)strlen(json), json);
    body = testAsk("127.0.0.1", port, request);
    at = 0;

    if (body)
        at = strstr(body, "\"id\":\"");

    if (!at)
        return 0;

    return (unsigned)strtoul(at + 6, 0, 10);
}

/* A rule run as legacy runs it: when one CLIP flag turns true, its action sets another, after
   the call that set the first. */
static void testRuleFires(uint16_t port)
{
    char request[640];
    char json[400];
    const char *body;
    unsigned a = testFlag(port, "ruleA");
    unsigned b = testFlag(port, "ruleB");
    uint32_t i;
    int isSet = 0;

    CHECK(a != 0 && b != 0, "two CLIP flags made");
    snprintf(json, sizeof(json),
             "{\"name\": \"Follow\", \"conditions\": [{\"address\": \"/sensors/%u/state/flag\", \"operator\": "
             "\"eq\", \"value\": \"true\"}], \"actions\": [{\"address\": \"/sensors/%u/state\", \"method\": "
             "\"PUT\", \"body\": {\"flag\": true}}]}",
             a, b);
    snprintf(request, sizeof(request),
             "POST /api/" TEST_KEY "/rules HTTP/1.1\r\nHost: localhost\r\nContent-Length: %u\r\n\r\n%s",
             (unsigned)strlen(json), json);
    body = testAsk("127.0.0.1", port, request);
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "POST /rules: made, its id");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/rules/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(body, "\"lasttriggered\":\"none\"") &&
              strstr(body, "\"operator\":\"eq\",\"value\":\"true\"") && strstr(body, "\"owner\":\"" TEST_KEY "\"") &&
              strstr(body, "\"timestriggered\":0"),
          "GET /rules/<id>: legacy's object, its owner the key that made it");
    snprintf(request, sizeof(request),
             "PUT /api/" TEST_KEY "/sensors/%u/state HTTP/1.1\r\nHost: localhost\r\nContent-Length: 14\r\n\r\n"
             "{\"flag\": true}",
             a);
    body = testAsk("127.0.0.1", port, request);
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0, "the first flag set");

    for (i = 0; i < 20 && !isSet; i++)
    {
        U_thread_msleep(50);
        snprintf(request, sizeof(request), "GET /api/" TEST_KEY "/sensors/%u HTTP/1.1\r\nHost: localhost\r\n\r\n", b);
        body = testAsk("127.0.0.1", port, request);
        isSet = body && strstr(body, "\"flag\":true") != 0;
    }

    CHECK(isSet, "the rule's action run: the second flag set");
    body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/rules/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(body && strstr(body, "\"timestriggered\":1"), "counted");
    body = testAsk("127.0.0.1", port, "DELETE /api/" TEST_KEY "/rules/1 HTTP/1.1\r\nHost: localhost\r\n\r\n");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "DELETE /rules/<id>: legacy's answer");
}

/* Phoscon's rule of a switch: buttonevent eq and lastupdated dx, so each press triggers, the
   same button twice too */
static void testSwitchRule(uint16_t port)
{
    char request[640];
    char json[460];
    const char *body;
    unsigned button = testVirtual(port, "button", "CLIPSwitch");
    unsigned flag = testFlag(port, "pressed");
    uint32_t i;
    uint32_t press;
    int isCounted = 0;

    CHECK(button != 0 && flag != 0, "a CLIPSwitch and a CLIP flag made");
    snprintf(json, sizeof(json),
             "{\"name\": \"Press\", \"conditions\": [{\"address\": \"/sensors/%u/state/buttonevent\", \"operator\": "
             "\"eq\", \"value\": \"1002\"}, {\"address\": \"/sensors/%u/state/lastupdated\", \"operator\": \"dx\"}], "
             "\"actions\": [{\"address\": \"/sensors/%u/state\", \"method\": \"PUT\", \"body\": {\"flag\": true}}]}",
             button, button, flag);
    snprintf(request, sizeof(request),
             "POST /api/" TEST_KEY "/rules HTTP/1.1\r\nHost: localhost\r\nContent-Length: %u\r\n\r\n%s",
             (unsigned)strlen(json), json);
    body = testAsk("127.0.0.1", port, request);
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0, "Phoscon's switch rule made");

    for (press = 0; press < 2; press++)
    {
        snprintf(request, sizeof(request),
                 "PUT /api/" TEST_KEY "/sensors/%u/state HTTP/1.1\r\nHost: localhost\r\nContent-Length: 21\r\n\r\n"
                 "{\"buttonevent\": 1002}",
                 button);
        body = testAsk("127.0.0.1", port, request);
        U_thread_msleep(300);
    }

    for (i = 0; i < 20 && !isCounted; i++)
    {
        U_thread_msleep(50);
        body = testAsk("127.0.0.1", port, "GET /api/" TEST_KEY "/rules HTTP/1.1\r\nHost: localhost\r\n\r\n");
        isCounted = body && strstr(body, "\"name\":\"Press\"") && strstr(body, "\"timestriggered\":2");
    }

    CHECK(isCounted, "the same button pressed twice: fired twice, by lastupdated");
}

/* a request of method at path, its body json, answered */
static const char *testCall(uint16_t port, const char *method, const char *path, const char *json)
{
    char request[640];

    snprintf(request, sizeof(request),
             "%s /api/" TEST_KEY "%s HTTP/1.1\r\nHost: localhost\r\nContent-Length: %u\r\n\r\n%s", method, path,
             (unsigned)strlen(json), json);
    return testAsk("127.0.0.1", port, request);
}

/* 1 when the resourcelinks table holds count rows of id */
static int testLinkKept(const char *path, const char *id, uint32_t count)
{
    SqlStatement *statement = 0;
    SqlDb *db = 0;
    uint32_t kept = 0xffffffffu;

    if (Sql_Open(path, &db) == DC_OK &&
        Sql_Prepare(db, "SELECT count(*) FROM resourcelinks WHERE id = ?1", &statement) == DC_OK)
    {
        Sql_BindText(statement, 1, id);

        if (Sql_Step(statement) == SQL_STEP_ROW)
            kept = (uint32_t)Sql_ColumnInt64(statement, 0);
    }

    if (statement)
        Sql_Finalize(statement);

    if (db)
        Sql_Close(db);

    return kept == count;
}

/* /resourcelinks through the core, as homebridge-deconz keeps its own: the link of zll.db served,
   one made at the lowest id no row holds, its owner the key, its links set, a body of no key and
   one lacking what a POST needs, deleted, its id not given again */
static void testResourceLinks(uint16_t port)
{
    const char *body;

    body = testCall(port, "GET", "/resourcelinks", "");
    CHECK(testIs(body, "HTTP/1.1 200", "{\"3\":" TEST_LINK_PIR "}"),
          "GET /resourcelinks: zll.db's link in deCONZ v2's order, the row of id x not");
    body = testCall(port, "POST", "/resourcelinks",
                    "{\"name\": \"homebridge-deconz\", \"description\": \"migration\", \"classid\": 1, "
                    "\"links\": [\"/lights/1\", \"/sensors/2\"]}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "POST /resourcelinks: made at id 1");
    body = testCall(port, "GET", "/resourcelinks", "");
    CHECK(testIs(body, "HTTP/1.1 200",
                 "{\"1\":{\"classid\":1,\"description\":\"migration\",\"links\":[\"/lights/1\",\"/sensors/2\"],"
                 "\"name\":\"homebridge-deconz\",\"owner\":\"" TEST_KEY "\",\"recycle\":false,\"type\":\"Link\"},"
                 "\"3\":" TEST_LINK_PIR "}"),
          "GET /resourcelinks: the link made beside zll.db's");
    body = testCall(port, "GET", "/resourcelinks/1", "");
    CHECK(testIs(body, "HTTP/1.1 200",
                 "{\"classid\":1,\"description\":\"migration\",\"links\":[\"/lights/1\",\"/sensors/2\"],"
                 "\"name\":\"homebridge-deconz\",\"owner\":\"" TEST_KEY "\",\"recycle\":false,\"type\":\"Link\"}"),
          "GET /resourcelinks/<id>: its owner the key that made it, as homebridge-deconz finds its own");
    body = testCall(port, "PUT", "/resourcelinks/1", "{\"links\": [\"/lights/1\"]}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/resourcelinks/1/links\":[\"/lights/1\"]}}]"),
          "PUT: its links set, the value as kept");
    body = testCall(port, "PUT", "/resourcelinks/1", "{}");
    CHECK(testIs(body, "HTTP/1.1 200", "[]"), "PUT of no key: [], as deCONZ v2's");
    body = testCall(port, "PUT", "/resourcelinks/9", "{\"name\": 5}");
    CHECK(testIs(body, "HTTP/1.1 404", "[{\"error\":{\"address\":\"/resourcelinks/9\","
                                      "\"description\":\"resource, /resourcelinks/9, not available\",\"type\":3}}]"),
          "PUT of a link not there: not available, before its body");
    body = testCall(port, "POST", "/resourcelinks", "{\"name\": \"n\", \"owner\": \"me\"}");
    CHECK(testIs(body, "HTTP/1.1 400",
                 "[{\"error\":{\"address\":\"/resourcelinks/classid\",\"description\":\"invalid/missing parameters in body\","
                 "\"type\":5}},{\"error\":{\"address\":\"/resourcelinks/links\",\"description\":\"invalid/missing "
                 "parameters in body\",\"type\":5}}]"),
          "POST lacking classid and links: each missing one listed, nothing else checked");
    body = testCall(port, "DELETE", "/resourcelinks/1", "");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":\"/resourcelinks/1 deleted.\"}]"), "DELETE: deCONZ v2's answer");
    body = testCall(port, "POST", "/resourcelinks", "{\"name\": \"n\", \"classid\": 1, \"links\": []}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"2\"}}]"),
          "made again: id 2, the deleted one's not given in the run");
    body = testCall(port, "POST", "/resourcelinks", "{\"name\": \"n\", \"classid\": 1, \"links\": []}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"5\"}}]"),
          "and again: id 5, as 3 and the row 4 of no JSON hold theirs");
}

/* /groups through the core: a group made at the lowest free address, read, renamed, listed,
   its scenes asked of a group of no lights, deleted */
static void testGroups(uint16_t port)
{
    const char *body;

    body = testCall(port, "POST", "/groups",
                    "{\"name\": \"Kitchen\", \"type\": \"Room\", \"class\": \"Kitchen\"}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "POST /groups: made at address 1");
    body = testCall(port, "GET", "/groups/1", "");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(body, "\"class\":\"Kitchen\"") &&
              strstr(body, "\"lights\":[]") && strstr(body, "\"name\":\"Kitchen\"") &&
              strstr(body, "\"state\":{\"all_on\":false,\"any_on\":false}") &&
              strstr(body, "\"type\":\"Room\""),
          "GET /groups/<id>: legacy's object, of no lights neither on");
    body = testCall(port, "PUT", "/groups/1", "{\"name\": \"Hall\"}");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"/groups/1/name\":\"Hall\"}}]"), "PUT: renamed");
    body = testCall(port, "GET", "/groups", "");
    CHECK(body && strncmp(body, "{\"1\":{", 6) == 0 && strstr(body, "\"name\":\"Hall\""), "GET /groups: by its id");
    body = testCall(port, "GET", "/groups/1/scenes", "");
    CHECK(testIs(body, "HTTP/1.1 200", "{}"), "its scenes: none");
    body = testCall(port, "DELETE", "/groups/1", "");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":{\"id\":\"1\"}}]"), "DELETE /groups/<id>");
    body = testCall(port, "GET", "/groups/1", "");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0, "and gone");
    body = testCall(port, "GET", "/groups", "");
    CHECK(testIs(body, "HTTP/1.1 200", "{}"), "a deleted group not listed");
}

/* A socket on legacy's stream, its 101 read. */
static int testLegacySocket(uint16_t port, PlSocket *socket)
{
    static const char request[] = "GET / HTTP/1.1\r\nHost: localhost\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                  "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
    char reply[256];
    uint32_t have = 0;
    uint32_t got;
    uint32_t sent;
    PlAddress address;

    reply[0] = '\0';

    if (Pl_AddressParse("127.0.0.1", 9, port, &address) != DC_OK || Pl_TcpConnect(socket, &address) != DC_OK ||
        !testWait(socket, PL_POLL_WRITE) || Pl_TcpConnected(socket) != DC_OK ||
        Pl_TcpWrite(socket, (const uint8_t *)request, (uint32_t)strlen(request), &sent) != DC_OK)
        return 0;

    while (!strstr(reply, "\r\n\r\n") && have < sizeof(reply) - 1 && testWait(socket, PL_POLL_READ) &&
           Pl_TcpRead(socket, (uint8_t *)reply + have, 1, &got) == DC_OK && got == 1)
    {
        have++;
        reply[have] = '\0';
    }

    return strncmp(reply, "HTTP/1.1 101", 12) == 0;
}

/* A client's text frame, masked as a client's must be. */
static int testSendText(PlSocket *socket, const char *text)
{
    static const uint8_t mask[4] = {1, 2, 3, 4};
    uint8_t frame[64];
    uint32_t length = (uint32_t)strlen(text);
    uint32_t sent;
    uint32_t i;

    frame[0] = 0x81;
    frame[1] = (uint8_t)(0x80u | length);
    memcpy(frame + 2, mask, 4);

    for (i = 0; i < length; i++)
        frame[6 + i] = (uint8_t)text[i] ^ mask[i % 4];

    return Pl_TcpWrite(socket, frame, 6 + length, &sent) == DC_OK && sent == 6 + length;
}

#define TEST_GRAPHIC_LENGTH 36

/* A graphic file of HEAD and STRS alone, its HEAD's flags variant: each variant a file of
   its own hash. */
static void testGraphicFile(uint8_t out[TEST_GRAPHIC_LENGTH], uint8_t variant)
{
    static const uint8_t file[TEST_GRAPHIC_LENGTH] = {'R', 'I', 'F', 'F', 28, 0, 0, 0, 'G', 'R', 'P', 'H',
                                                      'H', 'E', 'A', 'D', 4, 0, 0, 0, 0, 0, 0, 0,
                                                      'S', 'T', 'R', 'S', 4, 0, 0, 0, 0, 0, 0, 0};

    memcpy(out, file, sizeof(file));
    out[22] = variant;
}

/* The graphic file of variant into out after a PUT's head of target, a name and any query. */
static uint32_t testGraphicPutOf(char *out, const char *key, const char *target, uint32_t length, uint8_t variant)
{
    int head = snprintf(out, 512, "PUT /api/%s/graphics/%s HTTP/1.1\r\nHost: localhost\r\nContent-Length: %u\r\n\r\n",
                        key, target, length);

    testGraphicFile((uint8_t *)out + head, variant);
    return (uint32_t)head + TEST_GRAPHIC_LENGTH;
}

static uint32_t testGraphicPut(char *out, const char *key, const char *name, uint32_t length)
{
    return testGraphicPutOf(out, key, name, length, 0);
}

/* A shipped graphic file of variant at root's relative path. */
static int testShip(const char *relative, uint8_t variant)
{
    uint8_t file[TEST_GRAPHIC_LENGTH];
    char path[PL_PATH_MAX];
    char dir[PL_PATH_MAX];
    uint32_t end;

    testGraphicFile(file, variant);

    if (Pl_PathJoin(path, sizeof(path), s_shipped, relative) != DC_OK)
        return 0;

    end = (uint32_t)strlen(path);

    while (end > 0 && path[end - 1] != '/')
        end--;

    memcpy(dir, path, end);
    dir[end] = '\0';
    return Pl_MakeDirs(dir) == DC_OK && Pl_WriteFile(path, file, sizeof(file), 0) == DC_OK;
}

/* The ETag a GET of path answers with, its quotes too, into out; empty for none. */
static void testEtagOf(uint16_t port, const char *path, char out[64])
{
    const char *at;

    out[0] = '\0';
    (void)testCall(port, "GET", path, "");
    at = strstr(s_reply, "ETag: ");

    if (strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && at)
        snprintf(out, 64, "%.42s", at + 6);
}

/* The shipped root holds mark/light, variant 1, the style cute's mark/light, variant 2, and
   switch/one, variant 3, a kind whose name sorts after styles. */
static void testGraphicsStyles(uint16_t port)
{
    char library[64];
    char cute[64];
    char etag[64];
    char entry[160];
    char styled[192];
    const char *body;

    testEtagOf(port, "/graphics/mark/light", library);
    testEtagOf(port, "/graphics/mark/light?style=cute", cute);
    CHECK(library[0] != '\0' && cute[0] != '\0' && strcmp(library, cute) != 0,
          "a name asked in a style: the style's shipped file, its own etag");
    testEtagOf(port, "/graphics/mark/light?x=1&style=cute", etag);
    CHECK(strcmp(etag, cute) == 0, "the style among other parameters");
    testEtagOf(port, "/graphics/mark/light?style=bold", etag);
    CHECK(strcmp(etag, library) == 0, "a style not known: the library's file");
    testEtagOf(port, "/graphics/mark/light?style=Cute", etag);
    CHECK(strcmp(etag, library) == 0, "a style's name not of the form: the library's file");
    testEtagOf(port, "/graphics/mark/light?style=", etag);
    CHECK(strcmp(etag, library) == 0, "an empty style: the library's file");
    (void)testCall(port, "GET", "/graphics/mark/none?style=cute", "");
    CHECK(strncmp(s_reply, "HTTP/1.1 404", 12) == 0, "a name in neither: 404");

    snprintf(entry, sizeof(entry), "\"mark/light\":{\"hash\":\"%.40s\",\"shipped\":true,\"size\":36,\"uploaded\":false}",
             library + 1);
    snprintf(styled, sizeof(styled),
             "\"styles/cute/mark/light\":{\"hash\":\"%.40s\",\"shipped\":true,\"size\":36,\"style\":\"cute\",\"uploaded\":false}",
             cute + 1);
    body = testCall(port, "GET", "/graphics", "");
    CHECK(body && strstr(body, entry) && strstr(body, styled), "listed: the library's file as before, the style's by its style");
    CHECK(body && strstr(body, entry) && strstr(body, entry) < strstr(body, styled), "the library's first, then the styles'");
    CHECK(body && strstr(body, styled) && strstr(body, "\"switch/one\":") && strstr(body, styled) < strstr(body, "\"switch/one\":"),
          "the keys in their order: a kind after styles listed after the styles' files");
}

/* PUT and DELETE of a style's files, on the shipped root testGraphicsStyles reads, and
   their events. */
static void testGraphicsStyleWrites(uint16_t port)
{
    static char events[4096];
    char request[640];
    char library[64];
    char cute[64];
    char etag[64];
    char told[256];
    const char *body;
    PlSocket asked;
    uint32_t n;

    testEtagOf(port, "/graphics/mark/light", library);
    testEtagOf(port, "/graphics/mark/light?style=cute", cute);
    CHECK(testLegacySocket(port, &asked) && testSendText(&asked, "{\"graphics\": true}"), "a socket asks for graphics' events");
    U_thread_msleep(100);

    n = testGraphicPutOf(request, TEST_KEY, "mark/light?style=cute", 36, 3);
    body = testAskOctets("127.0.0.1", port, request, n);
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(body, "\"/graphics/mark/light?style=cute\":{\"hash\":\""),
          "a style's file uploaded over its shipped one, through the part file: its address names the style");
    (void)testStream(&asked, 500, events, sizeof(events));
    CHECK(strstr(events, "{\"e\":\"changed\",\"hash\":\"") &&
              strstr(events, "\"id\":\"mark/light\",\"r\":\"graphics\",\"style\":\"cute\",\"t\":\"event\"}"),
          "told changed, its style named");
    testEtagOf(port, "/graphics/mark/light?style=cute", etag);
    CHECK(etag[0] != '\0' && strcmp(etag, cute) != 0 && strcmp(etag, library) != 0, "served in the style now");
    testEtagOf(port, "/graphics/mark/light", etag);
    CHECK(strcmp(etag, library) == 0, "the library's file as it was");

    n = testGraphicPutOf(request, TEST_KEY, "mark/light?style=mine", 36, 4);
    body = testAskOctets("127.0.0.1", port, request, n);
    (void)testStream(&asked, 500, events, sizeof(events));
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(events, "{\"e\":\"added\",\"hash\":\"") &&
              strstr(events, "\"id\":\"mark/light\",\"r\":\"graphics\",\"style\":\"mine\",\"t\":\"event\"}"),
          "a file of a style of none shipped: added, though the library has its name");
    body = testCall(port, "GET", "/graphics", "");
    CHECK(body && strstr(body, "\"styles/mine/mark/light\":{\"hash\":\"") &&
              strstr(body, "\"shipped\":false,\"size\":36,\"style\":\"mine\",\"uploaded\":true}"),
          "and listed by its style");

    n = testGraphicPutOf(request, TEST_KEY, "mark/light?style=Mine", 36, 5);
    (void)testAskOctets("127.0.0.1", port, request, n);
    CHECK(strncmp(s_reply, "HTTP/1.1 400", 12) == 0 && strstr(s_reply, "style"), "a style's name not of the form: 400");
    n = testGraphicPutOf(request, TEST_KEY, "mark/light?style=", 36, 5);
    (void)testAskOctets("127.0.0.1", port, request, n);
    CHECK(strncmp(s_reply, "HTTP/1.1 400", 12) == 0, "an empty style: 400, the library's file never written for it");
    n = testGraphicPutOf(request, TEST_KEY, "styles/mark?style=cute", 36, 5);
    (void)testAskOctets("127.0.0.1", port, request, n);
    CHECK(strncmp(s_reply, "HTTP/1.1 400", 12) == 0, "a kind of styles: 400");
    testEtagOf(port, "/graphics/mark/light", etag);
    CHECK(strcmp(etag, library) == 0, "the library's file untouched by them");

    body = testCall(port, "DELETE", "/graphics/mark/light?style=Mine", "");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 400", 12) == 0, "a delete of a style's name not of the form: 400");
    body = testCall(port, "DELETE", "/graphics/mark/light?style=bold", "");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0, "of a style with no file of the name: 404");
    body = testCall(port, "DELETE", "/graphics/mark/light?style=mine", "");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":\"/graphics/mark/light?style=mine deleted.\"}]"),
          "a style's upload of none shipped deleted");
    (void)testStream(&asked, 500, events, sizeof(events));
    CHECK(strstr(events, "{\"e\":\"deleted\",\"id\":\"mark/light\",\"r\":\"graphics\",\"style\":\"mine\",\"t\":\"event\"}") != 0,
          "told deleted, its style named");
    testEtagOf(port, "/graphics/mark/light?style=mine", etag);
    CHECK(strcmp(etag, library) == 0, "the name in that style the library's again");

    body = testCall(port, "DELETE", "/graphics/mark/light?style=cute", "");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":\"/graphics/mark/light?style=cute deleted.\"}]"),
          "a style's upload over its shipped one deleted");
    (void)testStream(&asked, 500, events, sizeof(events));
    snprintf(told, sizeof(told), "{\"e\":\"changed\",\"hash\":\"%.40s\",\"id\":\"mark/light\",\"r\":\"graphics\",\"style\":\"cute\"",
             cute + 1);
    CHECK(strstr(events, told) != 0, "told changed, the shipped style file's hash");
    testEtagOf(port, "/graphics/mark/light?style=cute", etag);
    CHECK(strcmp(etag, cute) == 0, "the shipped style file served again");
    body = testCall(port, "DELETE", "/graphics/mark/light?style=cute", "");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 403", 12) == 0, "a style's file only shipped: 403");
    Pl_SocketClose(&asked);
}

static void testGraphics(uint16_t port)
{
    static char events[4096];
    static char quiet[4096];
    char request[640];
    char conditional[256];
    char etag[64];
    char slashes[401];
    char path[480];
    const char *body;
    const char *at;
    PlSocket asked;
    PlSocket other;
    uint32_t n;

    CHECK(testLegacySocket(port, &asked) && testLegacySocket(port, &other), "two sockets on legacy's stream");
    CHECK(testSendText(&asked, "{\"graphics\": true}"), "one asks for the graphic files' changes");
    U_thread_msleep(100);

    n = testGraphicPut(request, TEST_KEY, "plan/test", 36);
    body = testAskOctets("127.0.0.1", port, request, n);
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(body, "\"/graphics/plan/test\":{\"hash\":\"") &&
              strstr(body, "\"size\":36}"),
          "a graphic uploaded: taken, written, checked and put in place; its hash and size told");
    (void)testStream(&asked, 500, events, sizeof(events));
    (void)testStream(&other, 200, quiet, sizeof(quiet));
    CHECK(strstr(events, "{\"e\":\"added\",\"hash\":\"") && strstr(events, "\"id\":\"plan/test\",\"r\":\"graphics\",\"t\":\"event\"}"),
          "the socket that asked told it was added");
    CHECK(!strstr(quiet, "graphics"), "the other told nothing of it: legacy's clients never see it");

    body = testCall(port, "GET", "/graphics", "");
    CHECK(body && strstr(body, "\"plan/test\":{\"hash\":\"") && strstr(body, "\"shipped\":false,\"size\":36,\"uploaded\":true"),
          "listed");

    body = testCall(port, "GET", "/graphics/plan/test", "");
    at = strstr(s_reply, "ETag: ");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(s_reply, "Content-Length: 36\r\n") &&
              strstr(s_reply, "Content-Type: application/octet-stream") && at && memcmp(body, "RIFF", 4) == 0,
          "read back, sent from its file, its hash the etag");
    CHECK(strstr(s_reply, "Cache-Control: no-cache\r\n") != 0, "a browser keeps it and asks again by its etag");
    if (at)
    {
        snprintf(etag, sizeof(etag), "%.42s", at + 6);
        snprintf(conditional, sizeof(conditional),
                 "GET /api/" TEST_KEY "/graphics/plan/test HTTP/1.1\r\nHost: localhost\r\nIf-None-Match: %s\r\n\r\n", etag);
        (void)testAsk("127.0.0.1", port, conditional);
        CHECK(strncmp(s_reply, "HTTP/1.1 304", 12) == 0 && strstr(s_reply, etag) &&
                  strstr(s_reply, "Cache-Control: no-cache\r\n"),
              "304 to a client that has it, its etag and Cache-Control again");
        snprintf(request, sizeof(request),
                 "GET /api/" TEST_KEY "/graphics/plan/test?style=cute HTTP/1.1\r\nHost: localhost\r\n"
                 "If-None-Match: %s\r\n\r\n", etag);
        (void)testAsk("127.0.0.1", port, request);
        CHECK(strncmp(s_reply, "HTTP/1.1 304", 12) == 0, "a drawing style p4 keeps no file of: the library's, its etag");

        n = testGraphicPut(request, TEST_KEY, "plan/test", 36);
        request[n - 36 + 22] = 1;       /* HEAD's flags: another file of the name */
        (void)testAskOctets("127.0.0.1", port, request, n);
        CHECK(strncmp(s_reply, "HTTP/1.1 200", 12) == 0, "uploaded again, changed");
        (void)testAsk("127.0.0.1", port, conditional);
        CHECK(strncmp(s_reply, "HTTP/1.1 200", 12) == 0 && strstr(s_reply, "ETag: \"") && !strstr(s_reply, etag),
              "the old etag answered with the new file, its own etag");
    }

    n = testGraphicPut(request, "NOTAKEY0001", "plan/test", 36);
    (void)testAskOctets("127.0.0.1", port, request, n);
    CHECK(strncmp(s_reply, "HTTP/1.1 403", 12) == 0 && strstr(s_reply, "\"type\":1"), "no key: 403 before a byte is written");
    n = testGraphicPut(request, TEST_KEY, "Plan/x", 36);
    (void)testAskOctets("127.0.0.1", port, request, n);
    CHECK(strncmp(s_reply, "HTTP/1.1 400", 12) == 0, "a name not of the form: 400");
    snprintf(request, sizeof(request),
             "PUT /api/" TEST_KEY "/graphics/plan/big HTTP/1.1\r\nHost: localhost\r\nContent-Length: 2000000\r\n\r\n");
    (void)testAsk("127.0.0.1", port, request);
    CHECK(strncmp(s_reply, "HTTP/1.1 413", 12) == 0, "a body past a MiB: 413, nothing read");
    n = testGraphicPut(request, TEST_KEY, "plan/bad", 36);
    request[n - 36 + 12] = 'X';         /* HEAD's tag */
    (void)testAskOctets("127.0.0.1", port, request, n);
    CHECK(strncmp(s_reply, "HTTP/1.1 400", 12) == 0 && strstr(s_reply, "HEAD"), "a file its check refuses: 400, why told");

    /* the path of many slashes between its parts, which its success text never copies */
    memset(slashes, '/', sizeof(slashes) - 1);
    slashes[sizeof(slashes) - 1] = '\0';
    snprintf(path, sizeof(path), "/graphics/plan%stest", slashes);
    body = testCall(port, "DELETE", path, "");
    CHECK(testIs(body, "HTTP/1.1 200", "[{\"success\":\"/graphics/plan/test deleted.\"}]"),
          "removed, by a path of 400 slashes between its parts, its success of the name");
    (void)testStream(&asked, 500, events, sizeof(events));
    CHECK(strstr(events, "{\"e\":\"deleted\",\"id\":\"plan/test\",\"r\":\"graphics\",\"t\":\"event\"}") != 0,
          "and told so");
    body = testCall(port, "DELETE", "/graphics/plan/test", "");
    CHECK(body && strncmp(s_reply, "HTTP/1.1 404", 12) == 0, "then not there");
    Pl_SocketClose(&asked);
    Pl_SocketClose(&other);
}

int main(int argc, char **argv)
{
    uint16_t port;

    CHECK(argc == 2 && testSeed(argv[1]), "a zll.db with legacy's auth table and a key");

    if (argc != 2)
        return Harness_Finish("integration.rest_actor");

    /* the uploads beside its zll.db, none left of a run before */
    snprintf(s_uploads, sizeof(s_uploads), "%s.graphics", argv[1]);
    snprintf(s_reply, sizeof(s_reply), "%s/plan/test.grph", s_uploads);
    (void)Pl_FileRemove(s_reply);
    snprintf(s_reply, sizeof(s_reply), "%s/styles/cute/mark/light.grph", s_uploads);
    (void)Pl_FileRemove(s_reply);
    snprintf(s_reply, sizeof(s_reply), "%s/styles/mine/mark/light.grph", s_uploads);
    (void)Pl_FileRemove(s_reply);
    snprintf(s_shipped, sizeof(s_shipped), "%s.shipped", argv[1]);
    CHECK(testShip("mark/light.grph", 1) && testShip("styles/cute/mark/light.grph", 2) && testShip("switch/one.grph", 3),
          "a shipped root of a style, and a kind after styles");
    RestGraphicsApi_Init(s_shipped, s_uploads);

    U_thread_semaphore_init(&s_test.started, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    DcLog_Init(DC_LOG_LEVEL_WARN);
    DcLog_StartWriter();
    CHECK(testStart(argv[1]), "the store, the model, the rest and the http actor start");
    U_thread_semaphore_wait(&s_test.started);
    port = HttpActor_ListenerPort(0);
    CHECK(port != 0, "listening on loopback");
    testKeys(port, HttpActor_ListenerPort(1));
    testNotAvailable(port);
    testAlarm(port);
    testConfig(port);
    testStoreFull(port);
    testMerged(port);
    testVirtualEvents(port);
    testScheduleFires(port);
    testRuleFires(port);
    testSwitchRule(port);
    testGroups(port);
    testResourceLinks(port);
    testGraphics(port);
    testGraphicsStyles(port);
    testGraphicsStyleWrites(port);
    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_Shutdown();
    DcLog_Shutdown();
    CHECK(!s_test.hasFailed, "every component starts and stops");
    CHECK(testGroupKept(argv[1], "0x0001", "Hall", "deleted"),
          "the group's row as legacy writes it: its name, deleted");
    CHECK(testLinkKept(argv[1], "2", 1) && testLinkKept(argv[1], "5", 1) && testLinkKept(argv[1], "1", 0) &&
              testLinkKept(argv[1], "x", 1) && testLinkKept(argv[1], "4", 1),
          "the links made in their rows after the run, the deleted one's row deleted, the rows of id x and of no "
          "JSON left");
    CHECK(testKeysKept(argv[1]) == 3, "the keys made, from this host and unlocked, are in the auth table after the run, beside legacy's");
    return Harness_Finish("integration.rest_actor");
}
