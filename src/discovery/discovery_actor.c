/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/message_rw.h"
#include "actor/service.h"
#include "dc_log.h"
#include "dc_mem.h"
#include "http_actor.h"
#include "http_msg.h"
#include "lifecycle.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "u_sstream_ex.h"
#include "u_threads.h"
#include "discovery_actor.h"
#include "discovery_msg.h"

typedef struct DiscoveryActor
{
    DiscoveryActorConfig config;
    struct am_message_queue *queue;
    struct am_actor actor;
    PlSocket socket;
    uint16_t port;
    int isRunning;
    DiscoveryIdentity identity;
    uint64_t nextAskMs;
    uint32_t interfaceCount;
    PlInterface interfaces[DISCOVERY_ACTOR_INTERFACE_MAX];
    PlAddress told;                         /* the address the NOTIFYs named last, logged when it changes */
    uint8_t datagram[DISCOVERY_SSDP_DATAGRAM_MAX];
    char out[DISCOVERY_SSDP_DATAGRAM_MAX];
    DiscoveryActorStats stats;
} DiscoveryActor;

static DiscoveryActor s_discovery;

static void discoveryLogAddress(const char *text, const PlAddress *address)
{
    char addressText[PL_ADDRESS_TEXT_MAX];
    DcLogLine line;

    if (Pl_AddressText(address, addressText, sizeof(addressText)) != DC_OK)
        addressText[0] = '\0';

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_HTTP);
    U_sstream_put_str(&line.ss, text);
    U_sstream_put_str(&line.ss, addressText);
    DcLog_LineEnd(&line);
}

static void discoverySend(const PlAddress *to, uint32_t length, uint32_t *counter)
{
    if (length > 0 && Pl_UdpSend(&s_discovery.socket, to, (const uint8_t *)s_discovery.out, length) == DC_OK)
        (*counter)++;
    else
        s_discovery.stats.sendsFailed++;
}

/* the three NOTIFYs of ssdp:alive to the group, the address the one the system routes to */
static void discoveryNotify(void)
{
    static const uint8_t targets[] = { DISCOVERY_SSDP_ROOT, DISCOVERY_SSDP_UUID, DISCOVERY_SSDP_BASIC };
    PlAddress group;
    PlAddress address;
    uint32_t i;

    if (!s_discovery.socket.isOpen || !s_discovery.config.hasGroup ||
        !DiscoverySsdp_Choose(s_discovery.interfaces, s_discovery.interfaceCount, 0, &address))
        return;

    if (address.family != s_discovery.told.family || Dc_memcmp(address.octets, s_discovery.told.octets, 4) != 0)
    {
        address.port = s_discovery.identity.httpPort;
        discoveryLogAddress("SSDP tells the gateway at ", &address);
        s_discovery.told = address;
    }

    Pl_AddressParse(DISCOVERY_SSDP_GROUP, sizeof(DISCOVERY_SSDP_GROUP) - 1, DISCOVERY_SSDP_PORT, &group);

    for (i = 0; i < sizeof(targets); i++)
        discoverySend(&group, DiscoverySsdp_Notify(&s_discovery.identity, &address, targets[i], s_discovery.out,
                                                   sizeof(s_discovery.out)),
                      &s_discovery.stats.notifies);
}

static void discoveryAsk(uint64_t nowMs)
{
    struct am_message *msg;

    s_discovery.nextAskMs = nowMs + DISCOVERY_ACTOR_ASK_MS;

    if (s_discovery.identity.bridgeId != 0)
        s_discovery.nextAskMs = nowMs + DISCOVERY_ACTOR_NOTIFY_MS;

    /* the host's interfaces read again each time, as a lease may change them */
    s_discovery.interfaceCount = Pl_NetInterfaces(s_discovery.interfaces, DISCOVERY_ACTOR_INTERFACE_MAX);
    msg = Rt_NewMessage(RT_ACTOR_DISCOVERY, s_discovery.config.identity, DISCOVERY_M_ASK);

    if (!msg)
        return;

    AM_MessagePutU32(msg, 0);
    (void)Rt_Send(msg);
}

static void discoveryOnIdentity(struct am_message *msg)
{
    DiscoveryIdentity identity;

    if (DiscoveryMsg_GetIdentity(msg, &identity) != DC_OK)
        return;

    /* a gateway that keeps no uuid is told one made of its bridge id */
    if (identity.uuid[0] == '\0')
        DiscoverySsdp_UuidOf(identity.bridgeId, identity.uuid);

    s_discovery.identity = identity;

    if (identity.bridgeId != 0)
        discoveryNotify();
}

/* An M-SEARCH answered to its sender, each target it names apart. */
static void discoveryOnDatagram(uint32_t length, const PlAddress *from)
{
    static const uint8_t targets[] = { DISCOVERY_SSDP_ROOT, DISCOVERY_SSDP_UUID, DISCOVERY_SSDP_BASIC };
    PlAddress address;
    uint8_t wanted;
    uint32_t i;

    if (s_discovery.identity.bridgeId == 0)
        return;

    wanted = DiscoverySsdp_Targets(DcStr_Make((const char *)s_discovery.datagram, length),
                                   DcStr_Bounded(s_discovery.identity.uuid, sizeof(s_discovery.identity.uuid)));

    if (wanted == 0 || !DiscoverySsdp_Choose(s_discovery.interfaces, s_discovery.interfaceCount, from, &address))
        return;

    s_discovery.stats.searches++;

    for (i = 0; i < sizeof(targets); i++)
    {
        if (wanted & targets[i])
            discoverySend(from, DiscoverySsdp_Answer(&s_discovery.identity, &address, targets[i], s_discovery.out,
                                                     sizeof(s_discovery.out)),
                          &s_discovery.stats.answers);
    }
}

static void discoveryAnswer(const HttpMsgRequest *request, uint16_t status, uint32_t object)
{
    HttpMsgAnswer answer;
    struct am_message *msg;

    answer.tag = request->tag;
    answer.slot = request->slot;
    answer.status = status;
    answer.object = object;
    answer.contentType = DC_STR("application/xml");
    answer.cacheControl = DC_STR("");
    answer.stream = HTTP_MSG_STREAM_SITE;
    msg = Rt_NewMessage(RT_ACTOR_DISCOVERY, RT_ACTOR_HTTP, HTTP_M_ANSWER);

    if (msg)
    {
        HttpMsg_PutAnswer(msg, &answer);

        if (Rt_Send(msg) == DC_OK)
            return;
    }

    /* the http actor's deadline answers the client */
    if (object != HTTP_STORE_NONE)
        HttpStore_Release(HttpActor_Store(), object);
}

/* /description.xml, the address the one the client reached, else the one on its subnet */
static void discoveryOnRequest(struct am_message *msg)
{
    HttpMsgRequest request;
    HttpStore *store = HttpActor_Store();
    PlAddress address;
    uint8_t *room;
    uint32_t cap;
    uint32_t length;

    if (HttpMsg_GetRequest(msg, &request) != DC_OK)
        return;

    address = request.local;

    if (request.isUpgrade || s_discovery.identity.bridgeId == 0 ||
        (address.family != PL_AF_IPV4 &&
         !DiscoverySsdp_Choose(s_discovery.interfaces, s_discovery.interfaceCount, 0, &address)))
    {
        discoveryAnswer(&request, 404, HTTP_STORE_NONE);
        return;
    }

    room = HttpStore_Begin(store, &cap);
    length = DiscoverySsdp_Description(&s_discovery.identity, &address, (char *)room, cap);

    if (length == 0)
    {
        (void)HttpStore_Commit(store, 0, 1);
        discoveryAnswer(&request, 503, HTTP_STORE_NONE);
        return;
    }

    s_discovery.stats.descriptions++;
    discoveryAnswer(&request, 200, HttpStore_Commit(store, length, 1));
}

/* the socket opened as the config asks; a failure logged, the actor running on without it */
static void discoveryOpen(void)
{
    PlAddress address;
    const PlAddress *group = 0;
    PlAddress bound;

    if (!s_discovery.config.hasSsdp)
        return;

    if (s_discovery.config.hasGroup)
    {
        Pl_AddressParse(DISCOVERY_SSDP_GROUP, sizeof(DISCOVERY_SSDP_GROUP) - 1, DISCOVERY_SSDP_PORT, &address);
        group = &address;
    }

    if (Pl_UdpOpen(&s_discovery.socket, &s_discovery.config.bind, group) != DC_OK)
    {
        discoveryLogAddress("no SSDP: its socket could not be bound at ", &s_discovery.config.bind);
        return;
    }

    if (Pl_SocketAddress(&s_discovery.socket, &bound) == DC_OK)
        s_discovery.port = bound.port;

    discoveryLogAddress("SSDP answers at ", &bound);
}

static int discoveryOnMessage(struct am_message *msg)
{
    uint16_t tag;

    if (msg->id == DISCOVERY_M_IDENTITY && msg->src == s_discovery.config.identity)
    {
        discoveryOnIdentity(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == HTTP_M_REQUEST && msg->src == RT_ACTOR_HTTP)
    {
        discoveryOnRequest(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_SUPERVISOR && (msg->id == LIFECYCLE_M_START || msg->id == LIFECYCLE_M_STOP))
    {
        if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
            return AM_CB_STATUS_INVALID;

        if (msg->id == LIFECYCLE_M_START)
        {
            discoveryOpen();
            s_discovery.isRunning = 1;
            discoveryAsk(Pl_MonotonicMs());
            Lifecycle_Report(RT_ACTOR_DISCOVERY, tag, LIFECYCLE_STARTED);
        }
        else
        {
            s_discovery.isRunning = 0;
            Pl_SocketClose(&s_discovery.socket);
            Lifecycle_Report(RT_ACTOR_DISCOVERY, tag, LIFECYCLE_STOPPED);
        }

        return AM_CB_STATUS_OK;
    }

    return AM_CB_STATUS_UNSUPPORTED;
}

/* every datagram waiting, then the next ask when it is due */
static void discoveryPoll(void)
{
    PlPoll poll;
    PlAddress from;
    uint32_t ready = 0;
    uint32_t length;
    uint64_t nowMs;

    if (s_discovery.socket.isOpen)
    {
        poll.socket = &s_discovery.socket;
        poll.wants = PL_POLL_READ;

        if (Pl_Poll(&poll, 1, DISCOVERY_ACTOR_POLL_MS, &ready) != DC_OK)
            ready = 0;

        while (ready > 0 && Pl_UdpReceive(&s_discovery.socket, s_discovery.datagram, sizeof(s_discovery.datagram),
                                          &length, &from) == DC_OK)
            discoveryOnDatagram(length, &from);
    }
    else
    {
        U_thread_msleep(DISCOVERY_ACTOR_POLL_MS);
    }

    nowMs = Pl_MonotonicMs();

    if (nowMs >= s_discovery.nextAskMs)
        discoveryAsk(nowMs);
}

static void discoveryMain(void *arg)
{
    (void)arg;

    while (Rt_IsRunning())
    {
        if (AM_Tick(s_discovery.queue) == 0)
            break;

        if (s_discovery.isRunning)
            discoveryPoll();
        else
            U_thread_msleep(DISCOVERY_ACTOR_POLL_MS);
    }

    Pl_SocketClose(&s_discovery.socket);
}

DcStatus DiscoveryActor_Init(const DiscoveryActorConfig *config)
{
    DcStatus status;

    Dc_memset(&s_discovery, 0, (uint32_t)sizeof(s_discovery));
    s_discovery.config = *config;
    s_discovery.queue = Rt_CreateQueue(RT_QUEUE_DISCOVERY, DISCOVERY_ACTOR_QUEUE_CAPACITY);

    if (!s_discovery.queue)
        return DC_ERR_NO_SPACE;

    AM_INIT_ACTOR(&s_discovery.actor, RT_ACTOR_DISCOVERY, discoveryOnMessage);
    status = Rt_RegisterActor(&s_discovery.actor, RT_QUEUE_DISCOVERY);

    if (status != DC_OK)
        return status;

    return Rt_StartThread("discovery", discoveryMain, 0);
}

uint16_t DiscoveryActor_Port(void)
{
    return s_discovery.port;
}

void DiscoveryActor_GetStats(DiscoveryActorStats *stats)
{
    *stats = s_discovery.stats;
}
