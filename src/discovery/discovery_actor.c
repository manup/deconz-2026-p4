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
    int isJoined;
    int isOpenFailing;                      /* its failure logged, its success to be */
    int isJoinFailing;
    int isSendFailing;
    DiscoveryIdentity identity;
    uint64_t nextAskMs;
    uint64_t nextRetryMs;
    uint32_t interfaceCount;
    PlInterface interfaces[DISCOVERY_ACTOR_INTERFACE_MAX];
    PlAddress routed;                       /* the host's address the system sends to the group from; family 0: none */
    PlAddress told;                         /* the address the NOTIFYs named last, logged when it changes */
    uint8_t datagram[DISCOVERY_SSDP_RECEIVE_MAX];
    char out[DISCOVERY_SSDP_DATAGRAM_MAX];
    DiscoveryActorStats stats;
} DiscoveryActor;

static DiscoveryActor s_discovery;

static void discoveryLogAddress(DcLogLevel level, const char *text, const PlAddress *address)
{
    char addressText[PL_ADDRESS_TEXT_MAX];
    DcLogLine line;

    if (Pl_AddressText(address, addressText, sizeof(addressText)) != DC_OK)
        addressText[0] = '\0';

    DcLog_LineBegin(&line, level, DC_LOG_COMP_HTTP);
    U_sstream_put_str(&line.ss, text);
    U_sstream_put_str(&line.ss, addressText);
    DcLog_LineEnd(&line);
}

static void discoveryGroup(PlAddress *out)
{
    Pl_AddressParse(DISCOVERY_SSDP_GROUP, sizeof(DISCOVERY_SSDP_GROUP) - 1, DISCOVERY_SSDP_PORT, out);
}

/* the address told a peer, 0 for none: the config's, else the chooser's */
static int discoveryAddressFor(const PlAddress *peer, PlAddress *out)
{
    if (s_discovery.config.address.family == PL_AF_IPV4)
    {
        *out = s_discovery.config.address;
        return 1;
    }

    return DiscoverySsdp_Choose(s_discovery.interfaces, s_discovery.interfaceCount, peer, &s_discovery.routed, out);
}

/* a failed send logged once, until one goes out again */
static void discoverySend(const PlAddress *to, uint32_t length, uint32_t *counter)
{
    if (length > 0 && Pl_UdpSend(&s_discovery.socket, to, (const uint8_t *)s_discovery.out, length) == DC_OK)
    {
        (*counter)++;

        if (s_discovery.isSendFailing)
            discoveryLogAddress(DC_LOG_LEVEL_INFO, "SSDP sends again, to ", to);

        s_discovery.isSendFailing = 0;
        return;
    }

    s_discovery.stats.sendsFailed++;

    if (!s_discovery.isSendFailing)
        discoveryLogAddress(DC_LOG_LEVEL_WARN, "SSDP could not send, told once until it can: to ", to);

    s_discovery.isSendFailing = 1;
}

/* the three NOTIFYs of ssdp:alive */
static void discoveryNotify(void)
{
    static const uint8_t targets[] = { DISCOVERY_SSDP_ROOT, DISCOVERY_SSDP_UUID, DISCOVERY_SSDP_BASIC };
    PlAddress address;
    uint32_t i;

    if (!s_discovery.socket.isOpen || s_discovery.config.notifyTo.family == 0 || !discoveryAddressFor(0, &address))
        return;

    if (address.family != s_discovery.told.family || Dc_memcmp(address.octets, s_discovery.told.octets, 4) != 0)
    {
        s_discovery.told = address;
        address.port = s_discovery.identity.httpPort;
        discoveryLogAddress(DC_LOG_LEVEL_INFO, "SSDP tells the gateway at ", &address);
    }

    for (i = 0; i < sizeof(targets); i++)
        discoverySend(&s_discovery.config.notifyTo,
                      DiscoverySsdp_Notify(&s_discovery.identity, &address, targets[i], s_discovery.out,
                                           sizeof(s_discovery.out)),
                      &s_discovery.stats.notifies);
}

/* the socket bound, then joined, whichever is missing; each failure logged once */
static void discoveryRetry(void)
{
    PlAddress group;
    PlAddress bound;

    if (!s_discovery.config.hasSsdp)
        return;

    if (!s_discovery.socket.isOpen)
    {
        if (Pl_UdpOpen(&s_discovery.socket, &s_discovery.config.bind) != DC_OK)
        {
            if (!s_discovery.isOpenFailing)
                discoveryLogAddress(DC_LOG_LEVEL_WARN, "SSDP could not bind its socket, tried each second: ",
                                    &s_discovery.config.bind);

            s_discovery.isOpenFailing = 1;
            return;
        }

        s_discovery.isOpenFailing = 0;
        bound = s_discovery.config.bind;

        if (Pl_SocketAddress(&s_discovery.socket, &bound) == DC_OK)
            s_discovery.port = bound.port;

        discoveryLogAddress(DC_LOG_LEVEL_INFO, "SSDP answers at ", &bound);
    }

    if (!s_discovery.config.hasGroup || s_discovery.isJoined)
        return;

    discoveryGroup(&group);

    if (Pl_UdpJoin(&s_discovery.socket, &group) != DC_OK)
    {
        if (!s_discovery.isJoinFailing)
            discoveryLogAddress(DC_LOG_LEVEL_WARN, "SSDP could not join its group, tried each second: ", &group);

        s_discovery.isJoinFailing = 1;
        return;
    }

    s_discovery.isJoined = 1;
    s_discovery.isJoinFailing = 0;
    discoveryLogAddress(DC_LOG_LEVEL_INFO, "SSDP joined ", &group);
}

static void discoveryAsk(uint64_t nowMs)
{
    struct am_message *msg;
    PlAddress group;

    s_discovery.nextAskMs = nowMs + DISCOVERY_ACTOR_ASK_MS;

    if (s_discovery.identity.bridgeId != 0)
        s_discovery.nextAskMs = nowMs + DISCOVERY_ACTOR_NOTIFY_MS;

    /* the host's interfaces and its route read again each time, as a lease may change them */
    s_discovery.interfaceCount = Pl_NetInterfaces(s_discovery.interfaces, DISCOVERY_ACTOR_INTERFACE_MAX);
    discoveryGroup(&group);

    if (Pl_UdpSource(&group, &s_discovery.routed) != DC_OK)
        s_discovery.routed.family = 0;

    msg = Rt_NewMessage(RT_ACTOR_DISCOVERY, s_discovery.config.identity, DISCOVERY_M_ASK);

    if (!msg)
        return;

    AM_MessagePutU32(msg, 0);
    (void)Rt_Send(msg);
}

/* NOTIFYs when the bridge id becomes known, the next ask the period after; then after each
   periodic ask's answer */
static void discoveryOnIdentity(struct am_message *msg)
{
    DiscoveryIdentity identity;
    int wasKnown = s_discovery.identity.bridgeId != 0;

    if (DiscoveryMsg_GetIdentity(msg, &identity) != DC_OK)
        return;

    s_discovery.identity = identity;

    if (identity.bridgeId == 0)
        return;

    if (!wasKnown)
        s_discovery.nextAskMs = Pl_MonotonicMs() + DISCOVERY_ACTOR_NOTIFY_MS;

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

    if (wanted == 0 || !discoveryAddressFor(from, &address))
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

    Dc_memset(&answer, 0, sizeof(answer));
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

/* /description.xml, the address the config's, else the one the client reached, else the chooser's */
static void discoveryOnRequest(struct am_message *msg)
{
    HttpMsgRequest request;
    HttpStore *store = HttpActor_Store();
    PlAddress address;
    uint8_t *room;
    uint32_t cap;
    uint32_t length;
    uint32_t object;
    int hasAddress;

    if (HttpMsg_GetRequest(msg, &request) != DC_OK)
        return;

    address = request.local;
    hasAddress = address.family == PL_AF_IPV4 && s_discovery.config.address.family == 0;

    if (!hasAddress)
        hasAddress = discoveryAddressFor(0, &address);

    if (request.isUpgrade || s_discovery.identity.bridgeId == 0 || !hasAddress)
    {
        discoveryAnswer(&request, 404, HTTP_STORE_NONE);
        return;
    }

    room = HttpStore_Begin(store, &cap);
    length = DiscoverySsdp_Description(&s_discovery.identity, &address, (char *)room, cap);
    object = HttpStore_Commit(store, length, 1);

    if (object == HTTP_STORE_NONE)
    {
        discoveryAnswer(&request, 503, HTTP_STORE_NONE);
        return;
    }

    s_discovery.stats.descriptions++;
    discoveryAnswer(&request, 200, object);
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
            s_discovery.isRunning = 1;
            discoveryRetry();
            s_discovery.nextRetryMs = Pl_MonotonicMs() + DISCOVERY_ACTOR_RETRY_MS;
            discoveryAsk(Pl_MonotonicMs());
            Lifecycle_Report(RT_ACTOR_DISCOVERY, tag, LIFECYCLE_STARTED);
        }
        else
        {
            s_discovery.isRunning = 0;
            s_discovery.isJoined = 0;
            Pl_SocketClose(&s_discovery.socket);
            Lifecycle_Report(RT_ACTOR_DISCOVERY, tag, LIFECYCLE_STOPPED);
        }

        return AM_CB_STATUS_OK;
    }

    return AM_CB_STATUS_UNSUPPORTED;
}

/* every datagram waiting, then a retry and the next ask when they are due */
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

    if (nowMs >= s_discovery.nextRetryMs)
    {
        discoveryRetry();
        s_discovery.nextRetryMs = nowMs + DISCOVERY_ACTOR_RETRY_MS;
    }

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
