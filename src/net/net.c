/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "net.h"
#include "net_rcp.h"
#include "zdp_codec.h"
#include "zdp_spec.h"

DC_STATIC_ASSERT(net_tag_reserved, NET_FLOW_TAG_RESERVED == ZB_STACK_TAG_DEVICE_OBJECT);
DC_STATIC_ASSERT(net_asdu_holds_indication, NET_ASDU_MAX >= APS_INDICATION_ASDU_MAX);
DC_STATIC_ASSERT(net_endpoints, NET_ENDPOINT_MAX <= ZB_STACK_ENDPOINT_MAX);
DC_STATIC_ASSERT(net_clusters, NET_CLUSTER_MAX <= AF_CLUSTER_MAX);

static ZbStatus netEntropy(void *context, uint8_t *out, uint32_t len)
{
    Net *net = (Net *)context;

    if (net->entropy(net->entropyContext, out, len) != DC_OK)
        return ZB_ERR_DEVICE;

    return ZB_OK;
}

static void netEmitState(Net *net, NetState state)
{
    NetEvent event;

    net->state = state;
    net->info.state = state;
    net->info.stackStatus = net->stackStatus;
    event.type = NET_EVENT_STATE;
    event.info = net->info;
    net->sink(net->sinkContext, &event);
}

static void netEmitConfirm(Net *net, const NetDataRequest *request, NetConfirmStatus status, const Aps_Confirm *sent)
{
    NetEvent event;
    NetDataConfirm *confirm = &event.confirm;

    event.type = NET_EVENT_CONFIRM;
    confirm->tag = request->tag;
    confirm->status = (uint8_t)status;
    confirm->apsStatus = 0;
    confirm->stackStatus = 0;
    confirm->dstAddrMode = request->dstAddrMode;
    confirm->dstAddress = request->dstAddress;
    confirm->dstEndpoint = request->dstEndpoint;
    confirm->srcEndpoint = request->srcEndpoint;

    if (sent)
    {
        confirm->stackStatus = (uint8_t)sent->status;

        if (sent->apsStatus <= 0xFF)
            confirm->apsStatus = (uint8_t)sent->apsStatus;
    }

    net->sink(net->sinkContext, &event);
}

static void netEmitRefused(Net *net, const NetDataRequest *request, ZbStatus status)
{
    Aps_Confirm refusal;

    Dc_memset(&refusal, 0, sizeof(refusal));
    refusal.status = status;
    refusal.apsStatus = 0;
    net->stats.stackRefusals++;
    netEmitConfirm(net, request, NET_CONFIRM_REFUSED, &refusal);
}

/* Every outstanding request leaves with status. */
static void netFlush(Net *net, NetConfirmStatus status)
{
    NetDataRequest request;

    while (NetFlow_TakeAny(&net->flow, &request))
        netEmitConfirm(net, &request, status, 0);
}

static void netOnEnergy(Net *net, const Zb_StackEvent *event)
{
    NetEvent out;
    uint32_t i;

    if (net->state != NET_STATE_SCANNING)
    {
        net->stats.eventsIgnored++;
        return;
    }

    net->scan.stackStatus = event->status;
    net->scan.count = 0;

    for (i = 0; i < event->energy.count && net->scan.count < NET_CHANNEL_CANDIDATES; i++)
    {
        net->scan.levels[net->scan.count].channel = event->energy.levels[i].channel;
        net->scan.levels[net->scan.count].dbm = event->energy.levels[i].dbm;
        net->scan.levels[net->scan.count].isMeasured = event->energy.levels[i].measured;
        net->scan.count++;
    }

    net->scan.chosenChannel = NetChannel_Choose(net->scan.levels, net->scan.count);
    out.type = NET_EVENT_SCAN;
    out.scan = net->scan;
    net->sink(net->sinkContext, &out);
}

/* The scan's RCP stopped: the new network forms on the channel chosen. */
static void netStartChosen(Net *net)
{
    net->pending.channel = net->scan.chosenChannel;
    net->channel = net->scan.chosenChannel;

    if (Zb_StackStart(&net->stack, &net->pending) == ZB_OK)
    {
        netEmitState(net, NET_STATE_STARTING);
        return;
    }

    net->stackStatus = ZB_ERR_BAD_ARGUMENT;
    netEmitState(net, NET_STATE_FAILED);
    netFlush(net, NET_CONFIRM_NOT_UP);
}

static void netEmitJoining(Net *net, uint8_t seconds)
{
    NetEvent event;

    event.type = NET_EVENT_JOINING;
    event.joining.seconds = seconds;
    net->sink(net->sinkContext, &event);
}

static void netOnUp(Net *net, const Zb_StackNetwork *network)
{
    uint8_t version[RCP_RADIO_VERSION_MAX];
    uint32_t versionLength;

    if (net->state != NET_STATE_STARTING)
    {
        net->stats.eventsIgnored++;
        return;
    }

    net->stackStatus = 0;
    net->info.networkAddress = network->networkAddress;
    net->info.panId = network->panId;
    net->info.extendedPanId = network->extendedPanId;
    net->info.channel = (uint8_t)network->channel;
    net->info.ieee = network->ieee;
    versionLength = RcpRadio_VersionText(&net->stack.rcp, version, sizeof(version));

    /* a text the stack cut short may have lost the end of its version */
    if (versionLength < sizeof(version))
        (void)NetRcp_Version(DcStr_Make((const char *)version, versionLength), &net->info.firmware);

    /* the stack permits joining on the coordinator already: only the routers are left */
    NetPermit_Set(&net->permit, net->permitOnUpS, net->nowMs);
    netEmitState(net, NET_STATE_UP);
    netEmitJoining(net, net->permitOnUpS);
}

static void netEmitPermit(Net *net, NetPermitOutcome outcome, uint8_t seconds, ZbStatus status, uint8_t apsStatus)
{
    NetEvent event;

    event.type = NET_EVENT_PERMIT;
    event.permit.outcome = outcome;
    event.permit.seconds = seconds;
    event.permit.stackStatus = (uint32_t)status;
    event.permit.apsStatus = apsStatus;
    net->sink(net->sinkContext, &event);
}

/* The broadcast's confirm: a failure counted and told, of the stack or of APS. */
static void netOnPermitSent(Net *net, const Aps_Confirm *sent)
{
    uint8_t apsStatus = APS_STATUS_SUCCESS;

    /* a status above an octet is the stack's sentinel for none */
    if (sent->apsStatus <= 0xFF)
        apsStatus = (uint8_t)sent->apsStatus;

    if (sent->status == ZB_OK && apsStatus == APS_STATUS_SUCCESS)
        return;

    net->stats.permitsFailed++;
    netEmitPermit(net, NET_PERMIT_OUTCOME_FAILED, 0, sent->status, apsStatus);
}

static void netOnSent(Net *net, const Aps_Confirm *sent)
{
    NetDataRequest request;

    if (sent->tag == NET_FLOW_TAG_PERMIT)
    {
        netOnPermitSent(net, sent);
        return;
    }

    if (!NetFlow_Confirm(&net->flow, sent->tag, &request))
    {
        net->stats.confirmsUnknown++;
        return;
    }

    if (sent->status == ZB_OK)
    {
        net->stats.apsDelivered++;
        netEmitConfirm(net, &request, NET_CONFIRM_SUCCESS, sent);
    }
    else
    {
        net->stats.apsFailed++;
        netEmitConfirm(net, &request, NET_CONFIRM_FAILED, sent);
    }
}

static void netOnData(Net *net, const Aps_Indication *data)
{
    NetEvent event;
    NetDataIndication *ind = &event.indication;

    event.type = NET_EVENT_INDICATION;
    ind->dstAddrMode = (uint8_t)data->dstAddrMode;
    ind->dstAddress = data->dstAddress;
    ind->dstEndpoint = data->dstEndpoint;
    ind->srcAddrMode = (uint8_t)data->srcAddrMode;
    ind->srcAddress = data->srcAddress;
    ind->srcExtAddress = data->srcExtendedAddress;
    ind->srcEndpoint = data->srcEndpoint;
    ind->profileId = data->profileId;
    ind->clusterId = data->clusterId;
    ind->linkQuality = (uint8_t)data->linkQuality;
    ind->securityStatus = (uint8_t)data->securityStatus;
    ind->asduLength = (uint16_t)data->asduLength;
    Dc_memcpy(ind->asdu, data->asdu, data->asduLength);
    net->stats.apsReceived++;
    net->sink(net->sinkContext, &event);
}

static void netOnJoined(Net *net, const Zb_StackJoined *joined)
{
    NetEvent event;

    event.type = NET_EVENT_JOINED;
    event.joined.networkAddress = joined->networkAddress;
    event.joined.ieee = joined->ieee;
    event.joined.capability = joined->capability;
    net->sink(net->sinkContext, &event);
}

static void netOnLeft(Net *net, const Zb_StackLeft *left)
{
    NetEvent event;

    event.type = NET_EVENT_LEFT;
    event.left.networkAddress = left->networkAddress;
    event.left.ieee = left->ieee;
    event.left.rejoin = (uint8_t)left->rejoin;
    event.left.reported = (uint8_t)left->reported;
    net->sink(net->sinkContext, &event);
}

static void netOnAddress(Net *net, const Zb_StackAddress *address)
{
    NetEvent event;

    event.type = NET_EVENT_ADDRESS;
    event.address.networkAddress = address->networkAddress;
    event.address.ieee = address->ieee;

    if (address->reason == ZB_ADDRESS_LEARNED)
        event.address.reason = NET_ADDRESS_LEARNED;
    else if (address->reason == ZB_ADDRESS_CHANGED)
        event.address.reason = NET_ADDRESS_CHANGED;
    else
        event.address.reason = NET_ADDRESS_CONFLICT;

    net->sink(net->sinkContext, &event);
}

static void netOnChildPoll(Net *net, const Zb_StackChildPoll *poll)
{
    NetEvent event;

    event.type = NET_EVENT_POLLED;
    event.polled.networkAddress = poll->networkAddress;
    event.polled.ieee = 0;
    event.polled.framePending = (uint8_t)(poll->framePending != 0);

    if (poll->ieeeKnown)
        event.polled.ieee = poll->ieee;

    net->sink(net->sinkContext, &event);
}

/* The RCP is gone or back: only a running network changes state on it. */
static void netOnRcp(Net *net, const Zb_StackEvent *event)
{
    if (event->type == ZB_EVENT_RCP_LOST && net->state == NET_STATE_UP)
    {
        net->stackStatus = event->status;
        netEmitState(net, NET_STATE_LOST);
    }
    else if (event->type == ZB_EVENT_RCP_BACK && net->state == NET_STATE_LOST)
    {
        net->stackStatus = 0;
        netEmitState(net, NET_STATE_UP);
    }
    else
    {
        net->stats.eventsIgnored++;
    }
}

static void netOnStackEvent(Net *net, const Zb_StackEvent *event)
{
    switch (event->type)
    {
    case ZB_EVENT_NETWORK_UP:
        netOnUp(net, &event->network);
        break;

    case ZB_EVENT_NETWORK_FAILED:
        if (net->state == NET_STATE_STARTING)
        {
            net->stackStatus = event->status;
            netEmitState(net, NET_STATE_FAILED);
            netFlush(net, NET_CONFIRM_NOT_UP);
        }
        break;

    case ZB_EVENT_RCP_LOST:
    case ZB_EVENT_RCP_BACK:
        netOnRcp(net, event);
        break;

    case ZB_EVENT_ENERGY_SCAN:
        netOnEnergy(net, event);
        break;

    case ZB_EVENT_STOPPED:
        if (net->state == NET_STATE_SCANNING)
            netStartChosen(net);
        else
            netEmitState(net, NET_STATE_STOPPED);
        break;

    case ZB_EVENT_SENT:
        netOnSent(net, &event->sent);
        break;

    case ZB_EVENT_DATA:
        netOnData(net, &event->data);
        break;

    case ZB_EVENT_DEVICE_JOINED:
        netOnJoined(net, &event->joined);
        break;

    case ZB_EVENT_DEVICE_LEFT:
        netOnLeft(net, &event->left);
        break;

    case ZB_EVENT_ADDRESS:
        netOnAddress(net, &event->address);
        break;

    case ZB_EVENT_CHILD_POLL:
        netOnChildPoll(net, &event->childPoll);
        break;

    default:
        net->stats.eventsIgnored++;
        break;
    }
}

static void netApsRequest(const NetDataRequest *request, uint16_t tag, Aps_ApsdeReq *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->dstAddrMode = request->dstAddrMode;
    out->dstAddress = request->dstAddress;
    out->dstExtendedAddress = request->dstExtAddress;
    out->dstEndpoint = request->dstEndpoint;
    out->srcEndpoint = request->srcEndpoint;
    out->profileId = request->profileId;
    out->clusterId = request->clusterId;
    out->asdu = request->asdu;
    out->asduLength = request->asduLength;
    out->txOptions = request->txOptions;
    out->radiusCounter = request->radius;
    out->tag = tag;
}

/* Hands the stack queued requests, oldest first, until it has no room. */
static void netSendQueued(Net *net)
{
    NetFlowSlot *slot;
    NetDataRequest request;
    Aps_ApsdeReq aps;
    ZbStatus status;
    uint16_t tag;

    if (net->state != NET_STATE_UP)
        return;

    for (;;)
    {
        slot = NetFlow_NextQueued(&net->flow);

        if (!slot)
            break;

        tag = NetFlow_FreeTag(&net->flow);
        netApsRequest(&slot->request, tag, &aps);
        status = Zb_StackApsRequest(&net->stack, &aps);

        if (status == ZB_OK)
        {
            NetFlow_MarkSent(&net->flow, slot, tag);
            net->stats.apsSent++;
            continue;
        }

        if (status == ZB_ERR_NO_SPACE || status == ZB_ERR_BUSY || status == ZB_ERR_NOT_READY)
            break;

        NetFlow_Release(&net->flow, slot, &request);
        netEmitRefused(net, &request, status);
    }
}

/* The routers told to permit joining when it is due; one the stack cannot take now is
   tried again at the next turn. */
static void netSendPermit(Net *net)
{
    uint8_t asdu[3];
    uint8_t seconds;
    uint8_t sequence;
    Aps_ApsdeReq aps;
    ZbStatus status;

    if (net->state != NET_STATE_UP || !NetPermit_Due(&net->permit, net->nowMs, &seconds, &sequence))
        return;

    Dc_memset(&aps, 0, sizeof(aps));
    aps.dstAddrMode = NET_ADDR_MODE_NWK;
    aps.dstAddress = NET_BROADCAST_ROUTERS;
    aps.profileId = ZDP_PROFILE;
    aps.clusterId = ZDP_MGMT_PERMIT_JOINING_REQ;
    aps.asdu = asdu;
    aps.asduLength = ZdpCodec_MgmtPermitJoiningReq(sequence, seconds, asdu, sizeof(asdu));
    aps.tag = NET_FLOW_TAG_PERMIT;
    status = Zb_StackApsRequest(&net->stack, &aps);

    if (status == ZB_ERR_NO_SPACE || status == ZB_ERR_BUSY || status == ZB_ERR_NOT_READY)
        return;

    NetPermit_Sent(&net->permit, net->nowMs);

    if (status != ZB_OK)
    {
        net->stats.permitsRefused++;
        netEmitPermit(net, NET_PERMIT_OUTCOME_REFUSED, seconds, status, 0);
        return;
    }

    net->stats.permitsSent++;
    netEmitPermit(net, NET_PERMIT_OUTCOME_SENT, seconds, status, 0);
}

static void netExpire(Net *net)
{
    NetDataRequest request;

    while (NetFlow_TakeExpired(&net->flow, net->nowMs, &request))
    {
        net->stats.requestsExpired++;
        netEmitConfirm(net, &request, NET_CONFIRM_TIMEOUT, 0);
    }
}

static void netStackEndpoint(const NetEndpoint *from, Af_SimpleDescriptor *to)
{
    uint32_t i;

    Dc_memset(to, 0, sizeof(*to));
    to->endpoint = from->endpoint;
    to->profileId = from->profileId;
    to->deviceId = from->deviceId;
    to->deviceVersion = from->deviceVersion;
    to->inputClusterCount = from->inputClusterCount;
    to->outputClusterCount = from->outputClusterCount;

    for (i = 0; i < from->inputClusterCount; i++)
        to->inputClusters[i] = from->inputClusters[i];

    for (i = 0; i < from->outputClusterCount; i++)
        to->outputClusters[i] = from->outputClusters[i];
}

static int netIsZero(const uint8_t *octets, uint32_t len)
{
    uint32_t i;

    for (i = 0; i < len; i++)
    {
        if (octets[i] != 0)
            return 0;
    }

    return 1;
}

static int netConfigValid(const NetConfig *config)
{
    uint32_t i;

    if (config->endpointCount > NET_ENDPOINT_MAX || config->permitSeconds > NET_PERMIT_SECONDS_MAX)
        return 0;

    if (!config->saved && netIsZero(config->linkKeySeed, NET_KEY_OCTETS))
        return 0;

    for (i = 0; i < config->endpointCount; i++)
    {
        if (config->endpoints[i].inputClusterCount > NET_CLUSTER_MAX ||
            config->endpoints[i].outputClusterCount > NET_CLUSTER_MAX)
            return 0;
    }

    return 1;
}

static void netStackConfig(Net *net, const NetConfig *config, Zb_StackConfig *cfg)
{
    uint32_t i;

    Zb_StackCoordinatorDefaults(cfg);
    cfg->path = config->path;
    cfg->baud = config->baud;
    cfg->radio = config->radio;
    cfg->permitSeconds = config->permitSeconds;
    cfg->endpointCount = config->endpointCount;

    if (config->saved)
    {
        cfg->state = &config->saved->state;
        cfg->channel = config->saved->channel;
        Dc_memcpy(cfg->linkKeySeed, config->saved->linkKeySeed, NET_KEY_OCTETS);
    }
    else
    {
        cfg->channel = config->channel;
        cfg->panId = config->panId;
        cfg->extendedPanId = config->extendedPanId;
        Dc_memcpy(cfg->networkKey, config->networkKey, NET_KEY_OCTETS);
        Dc_memcpy(cfg->linkKeySeed, config->linkKeySeed, NET_KEY_OCTETS);
    }

    net->channel = cfg->channel;
    Dc_memcpy(net->linkKeySeed, cfg->linkKeySeed, NET_KEY_OCTETS);

    for (i = 0; i < config->endpointCount; i++)
        netStackEndpoint(&config->endpoints[i], &cfg->endpoints[i]);

    if (config->entropy)
    {
        cfg->entropy = netEntropy;
        cfg->entropyContext = net;
    }
}

void Net_Init(Net *net, NetSink sink, void *sinkContext)
{
    net->state = NET_STATE_IDLE;
    net->stackStatus = 0;
    Dc_memset(&net->info, 0, sizeof(net->info));
    net->info.capacity = NET_FLOW_CAPACITY;
    net->sink = sink;
    net->sinkContext = sinkContext;
    net->entropy = 0;
    net->entropyContext = 0;
    net->hasOwnRadio = 0;
    net->nowMs = 0;
    NetFlow_Init(&net->flow);
    NetPermit_Init(&net->permit);
    net->permitOnUpS = 0;
    Dc_memset(&net->stats, 0, sizeof(net->stats));
}

DcStatus Net_Start(Net *net, const NetConfig *config, uint32_t nowMs)
{
    Zb_StackConfig cfg;

    if (net->state != NET_STATE_IDLE)
        return DC_ERR_STATE;

    if (!netConfigValid(config))
        return DC_ERR_INVALID;

    net->entropy = config->entropy;
    net->entropyContext = config->entropyContext;
    net->hasOwnRadio = config->radio != 0;
    net->nowMs = nowMs;
    net->permitOnUpS = config->permitSeconds;
    netStackConfig(net, config, &cfg);

    if (!config->saved && config->channel == 0)
    {
        net->pending = cfg;
        net->scan.chosenChannel = NET_CHANNEL_DEFAULT;
        net->scan.count = 0;

        if (Zb_StackEnergyScan(&net->stack, &net->pending, NET_CHANNEL_MASK, NET_SCAN_DURATION) == ZB_OK)
        {
            netEmitState(net, NET_STATE_SCANNING);
            return DC_OK;
        }

        /* a scan that cannot even begin leaves the default channel */
        cfg.channel = NET_CHANNEL_DEFAULT;
        net->channel = NET_CHANNEL_DEFAULT;
    }

    if (Zb_StackStart(&net->stack, &cfg) != ZB_OK)
        return DC_ERR_INVALID;

    netEmitState(net, NET_STATE_STARTING);
    return DC_OK;
}

DcStatus Net_Capture(Net *net, NetSaved *out)
{
    if (net->state != NET_STATE_UP && net->state != NET_STATE_LOST)
        return DC_ERR_STATE;

    if (Zb_StackCapture(&net->stack, 1, &out->state) != ZB_OK)
        return DC_ERR_STATE;

    out->channel = net->channel;
    Dc_memcpy(out->linkKeySeed, net->linkKeySeed, NET_KEY_OCTETS);
    return DC_OK;
}

void Net_Stop(Net *net)
{
    if (net->state == NET_STATE_IDLE || net->state == NET_STATE_STOPPING || net->state == NET_STATE_STOPPED)
        return;

    netFlush(net, NET_CONFIRM_STOPPED);
    netEmitState(net, NET_STATE_STOPPING);

    if (Zb_StackStop(&net->stack) != ZB_OK)
        netEmitState(net, NET_STATE_STOPPED);
}

void Net_Turn(Net *net, uint32_t nowMs, uint32_t waitMs)
{
    Zb_StackEvent event;

    if (net->state == NET_STATE_IDLE || net->state == NET_STATE_STOPPED)
        return;

    net->nowMs = nowMs;

    if (net->hasOwnRadio)
        Zb_StackTurn(&net->stack, nowMs);
    else if (Zb_StackNextEvent(&net->stack, &event, waitMs))
        netOnStackEvent(net, &event);

    while (Zb_StackPollEvent(&net->stack, &event))
        netOnStackEvent(net, &event);

    netSendQueued(net);
    netSendPermit(net);
    netExpire(net);
}

int Net_WaitsOnRcp(const Net *net)
{
    if (net->hasOwnRadio || net->state == NET_STATE_IDLE || net->state == NET_STATE_STOPPED)
        return 0;

    return 1;
}

DcStatus Net_Request(Net *net, const NetDataRequest *request)
{
    DcStatus status;

    if (net->state != NET_STATE_SCANNING && net->state != NET_STATE_STARTING && net->state != NET_STATE_UP &&
        net->state != NET_STATE_LOST)
        return DC_ERR_STATE;

    if (request->asduLength > NET_ASDU_MAX)
        return DC_ERR_INVALID;

    status = NetFlow_Take(&net->flow, request, net->nowMs);

    if (status != DC_OK)
    {
        net->stats.requestsRefused++;
        return status;
    }

    net->stats.requestsTaken++;
    netSendQueued(net);
    return DC_OK;
}

DcStatus Net_PermitJoin(Net *net, uint8_t seconds)
{
    if (seconds > NET_PERMIT_SECONDS_MAX)
        return DC_ERR_INVALID;

    if (net->state != NET_STATE_UP)
        return DC_ERR_STATE;

    if (Zb_StackPermitJoining(&net->stack, seconds) != ZB_OK)
        return DC_ERR_IO;

    NetPermit_Set(&net->permit, seconds, net->nowMs);
    netEmitJoining(net, seconds);
    netSendPermit(net);
    return DC_OK;
}

DcStatus Net_Forget(Net *net, uint64_t ieee)
{
    ZbStatus status;

    if (net->state != NET_STATE_UP)
        return DC_ERR_STATE;

    status = Zb_CoreForgetLinkKey(Zb_StackCore(&net->stack), ieee);

    if (status == ZB_ERR_NOT_FOUND)
        return DC_ERR_NOT_FOUND;

    if (status != ZB_OK)
        return DC_ERR_IO;

    return DC_OK;
}

NetState Net_State(const Net *net)
{
    return net->state;
}

const NetStats *Net_Stats(const Net *net)
{
    return &net->stats;
}

uint32_t Net_Outstanding(const Net *net)
{
    return NetFlow_Count(&net->flow);
}
