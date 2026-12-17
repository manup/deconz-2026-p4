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
#include "zigbee.h"
#include "zigbee_rcp.h"
#include "zdp_codec.h"
#include "zdp_spec.h"

DC_STATIC_ASSERT(net_tag_reserved, ZIGBEE_REQUESTS_TAG_RESERVED == ZB_STACK_TAG_DEVICE_OBJECT);
DC_STATIC_ASSERT(net_asdu_holds_indication, ZIGBEE_ASDU_MAX >= APS_INDICATION_ASDU_MAX);
DC_STATIC_ASSERT(net_endpoints, ZIGBEE_ENDPOINT_MAX <= ZB_STACK_ENDPOINT_MAX);
DC_STATIC_ASSERT(net_clusters, ZIGBEE_CLUSTER_MAX <= AF_CLUSTER_MAX);

static ZbStatus zigbeeEntropy(void *context, uint8_t *out, uint32_t len)
{
    Zigbee *net = (Zigbee *)context;

    if (net->entropy(net->entropyContext, out, len) != DC_OK)
        return ZB_ERR_DEVICE;

    return ZB_OK;
}

static void zigbeeEmitState(Zigbee *net, ZigbeeState state)
{
    ZigbeeEvent event;

    net->state = state;
    net->info.state = state;
    net->info.stackStatus = net->stackStatus;
    event.type = ZIGBEE_EVENT_STATE;
    event.info = net->info;
    net->sink(net->sinkContext, &event);
}

static void zigbeeEmitApsDataConfirm(Zigbee *net, const ZigbeeApsDataRequest *request, ZigbeeConfirmStatus status, const Aps_Confirm *sent)
{
    ZigbeeEvent event;
    ZigbeeApsDataConfirm *confirm = &event.confirm;

    event.type = ZIGBEE_EVENT_APS_DATA_CONFIRM;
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

static void zigbeeEmitRefused(Zigbee *net, const ZigbeeApsDataRequest *request, ZbStatus status)
{
    Aps_Confirm refusal;

    Dc_memset(&refusal, 0, sizeof(refusal));
    refusal.status = status;
    refusal.apsStatus = 0;
    net->stats.stackRefusals++;
    zigbeeEmitApsDataConfirm(net, request, ZIGBEE_CONFIRM_REFUSED, &refusal);
}

/* Every outstanding request leaves with status. */
static void zigbeeFlush(Zigbee *net, ZigbeeConfirmStatus status)
{
    ZigbeeApsDataRequest request;

    while (ZigbeeRequests_PopAny(&net->flow, &request))
        zigbeeEmitApsDataConfirm(net, &request, status, 0);
}

static void zigbeeOnEnergy(Zigbee *net, const Zb_StackEvent *event)
{
    ZigbeeEvent out;
    uint32_t i;

    if (net->state != ZIGBEE_STATE_SCANNING)
    {
        net->stats.eventsIgnored++;
        return;
    }

    net->scan.stackStatus = event->status;
    net->scan.count = 0;

    for (i = 0; i < event->energy.count && net->scan.count < ZIGBEE_CHANNEL_CANDIDATES; i++)
    {
        net->scan.levels[net->scan.count].channel = event->energy.levels[i].channel;
        net->scan.levels[net->scan.count].dbm = event->energy.levels[i].dbm;
        net->scan.levels[net->scan.count].isMeasured = event->energy.levels[i].measured;
        net->scan.count++;
    }

    net->scan.chosenChannel = ZigbeeChannel_Choose(net->scan.levels, net->scan.count);
    out.type = ZIGBEE_EVENT_SCAN;
    out.scan = net->scan;
    net->sink(net->sinkContext, &out);
}

/* The scan's RCP stopped: the new network forms on the channel chosen. */
static void zigbeeStartChosen(Zigbee *net)
{
    net->pending.channel = net->scan.chosenChannel;
    net->channel = net->scan.chosenChannel;

    if (Zb_StackStart(&net->stack, &net->pending) == ZB_OK)
    {
        zigbeeEmitState(net, ZIGBEE_STATE_STARTING);
        return;
    }

    net->stackStatus = ZB_ERR_BAD_ARGUMENT;
    zigbeeEmitState(net, ZIGBEE_STATE_FAILED);
    zigbeeFlush(net, ZIGBEE_CONFIRM_NOT_UP);
}

static void zigbeeEmitPermitJoining(Zigbee *net, uint8_t seconds)
{
    ZigbeeEvent event;

    event.type = ZIGBEE_EVENT_PERMIT_JOINING;
    event.joining.seconds = seconds;
    net->sink(net->sinkContext, &event);
}

static void zigbeeOnUp(Zigbee *net, const Zb_StackNetwork *network)
{
    uint8_t version[RCP_RADIO_VERSION_MAX];
    uint32_t versionLength;

    if (net->state != ZIGBEE_STATE_STARTING)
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
        (void)ZigbeeRcp_Version(DcStr_Make((const char *)version, versionLength), &net->info.firmware);

    /* the stack permits joining on the coordinator already: only the routers are left */
    ZigbeePermit_Set(&net->permit, net->permitOnUpS, net->nowMs);
    zigbeeEmitState(net, ZIGBEE_STATE_UP);
    zigbeeEmitPermitJoining(net, net->permitOnUpS);
}

static void zigbeeEmitPermit(Zigbee *net, ZigbeePermitOutcome outcome, uint8_t seconds, ZbStatus status, uint8_t apsStatus)
{
    ZigbeeEvent event;

    event.type = ZIGBEE_EVENT_PERMIT_BROADCAST;
    event.permit.outcome = outcome;
    event.permit.seconds = seconds;
    event.permit.stackStatus = (uint32_t)status;
    event.permit.apsStatus = apsStatus;
    net->sink(net->sinkContext, &event);
}

/* The broadcast's confirm: a failure counted and told, of the stack or of APS. */
static void zigbeeOnPermitSent(Zigbee *net, const Aps_Confirm *sent)
{
    uint8_t apsStatus = APS_STATUS_SUCCESS;

    /* a status above an octet is the stack's sentinel for none */
    if (sent->apsStatus <= 0xFF)
        apsStatus = (uint8_t)sent->apsStatus;

    if (sent->status == ZB_OK && apsStatus == APS_STATUS_SUCCESS)
        return;

    net->stats.permitsFailed++;
    zigbeeEmitPermit(net, ZIGBEE_PERMIT_OUTCOME_FAILED, 0, sent->status, apsStatus);
}

static void zigbeeOnApsDataConfirm(Zigbee *net, const Aps_Confirm *sent)
{
    ZigbeeApsDataRequest request;

    if (sent->tag == ZIGBEE_REQUESTS_TAG_PERMIT)
    {
        zigbeeOnPermitSent(net, sent);
        return;
    }

    if (!ZigbeeRequests_Confirm(&net->flow, sent->tag, &request))
    {
        net->stats.confirmsUnknown++;
        return;
    }

    if (sent->status == ZB_OK)
    {
        net->stats.apsDelivered++;
        zigbeeEmitApsDataConfirm(net, &request, ZIGBEE_CONFIRM_SUCCESS, sent);
    }
    else
    {
        net->stats.apsFailed++;
        zigbeeEmitApsDataConfirm(net, &request, ZIGBEE_CONFIRM_FAILED, sent);
    }
}

static void zigbeeOnApsDataIndication(Zigbee *net, const Aps_Indication *data)
{
    ZigbeeEvent event;
    ZigbeeApsDataIndication *ind = &event.indication;

    event.type = ZIGBEE_EVENT_APS_DATA_INDICATION;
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

static void zigbeeOnDeviceAnnce(Zigbee *net, const Zb_StackJoined *joined)
{
    ZigbeeEvent event;

    event.type = ZIGBEE_EVENT_DEVICE_ANNCE;
    event.joined.networkAddress = joined->networkAddress;
    event.joined.ieee = joined->ieee;
    event.joined.capability = joined->capability;
    net->sink(net->sinkContext, &event);
}

static void zigbeeOnLeft(Zigbee *net, const Zb_StackLeft *left)
{
    ZigbeeEvent event;

    event.type = ZIGBEE_EVENT_LEFT;
    event.left.networkAddress = left->networkAddress;
    event.left.ieee = left->ieee;
    event.left.rejoin = (uint8_t)left->rejoin;
    event.left.reported = (uint8_t)left->reported;
    net->sink(net->sinkContext, &event);
}

static void zigbeeOnAddress(Zigbee *net, const Zb_StackAddress *address)
{
    ZigbeeEvent event;

    event.type = ZIGBEE_EVENT_ADDRESS;
    event.address.networkAddress = address->networkAddress;
    event.address.ieee = address->ieee;

    if (address->reason == ZB_ADDRESS_LEARNED)
        event.address.reason = ZIGBEE_ADDRESS_LEARNED;
    else if (address->reason == ZB_ADDRESS_CHANGED)
        event.address.reason = ZIGBEE_ADDRESS_CHANGED;
    else
        event.address.reason = ZIGBEE_ADDRESS_CONFLICT;

    net->sink(net->sinkContext, &event);
}

static void zigbeeOnChildPoll(Zigbee *net, const Zb_StackChildPoll *poll)
{
    ZigbeeEvent event;

    event.type = ZIGBEE_EVENT_POLLED;
    event.polled.networkAddress = poll->networkAddress;
    event.polled.ieee = 0;
    event.polled.framePending = (uint8_t)(poll->framePending != 0);

    if (poll->ieeeKnown)
        event.polled.ieee = poll->ieee;

    net->sink(net->sinkContext, &event);
}

/* The RCP is gone or back: only a running network changes state on it. */
static void zigbeeOnRcp(Zigbee *net, const Zb_StackEvent *event)
{
    if (event->type == ZB_EVENT_RCP_LOST && net->state == ZIGBEE_STATE_UP)
    {
        net->stackStatus = event->status;
        zigbeeEmitState(net, ZIGBEE_STATE_LOST);
    }
    else if (event->type == ZB_EVENT_RCP_BACK && net->state == ZIGBEE_STATE_LOST)
    {
        net->stackStatus = 0;
        zigbeeEmitState(net, ZIGBEE_STATE_UP);
    }
    else
    {
        net->stats.eventsIgnored++;
    }
}

static void zigbeeOnStackEvent(Zigbee *net, const Zb_StackEvent *event)
{
    switch (event->type)
    {
    case ZB_EVENT_NETWORK_UP:
        zigbeeOnUp(net, &event->network);
        break;

    case ZB_EVENT_NETWORK_FAILED:
        if (net->state == ZIGBEE_STATE_STARTING)
        {
            net->stackStatus = event->status;
            zigbeeEmitState(net, ZIGBEE_STATE_FAILED);
            zigbeeFlush(net, ZIGBEE_CONFIRM_NOT_UP);
        }
        break;

    case ZB_EVENT_RCP_LOST:
    case ZB_EVENT_RCP_BACK:
        zigbeeOnRcp(net, event);
        break;

    case ZB_EVENT_ENERGY_SCAN:
        zigbeeOnEnergy(net, event);
        break;

    case ZB_EVENT_STOPPED:
        if (net->state == ZIGBEE_STATE_SCANNING)
            zigbeeStartChosen(net);
        else
            zigbeeEmitState(net, ZIGBEE_STATE_STOPPED);
        break;

    case ZB_EVENT_SENT:
        zigbeeOnApsDataConfirm(net, &event->sent);
        break;

    case ZB_EVENT_DATA:
        zigbeeOnApsDataIndication(net, &event->data);
        break;

    case ZB_EVENT_DEVICE_JOINED:
        zigbeeOnDeviceAnnce(net, &event->joined);
        break;

    case ZB_EVENT_DEVICE_LEFT:
        zigbeeOnLeft(net, &event->left);
        break;

    case ZB_EVENT_ADDRESS:
        zigbeeOnAddress(net, &event->address);
        break;

    case ZB_EVENT_CHILD_POLL:
        zigbeeOnChildPoll(net, &event->childPoll);
        break;

    default:
        net->stats.eventsIgnored++;
        break;
    }
}

static void zigbeeApsRequest(const ZigbeeApsDataRequest *request, uint16_t tag, Aps_ApsdeReq *out)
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
static void zigbeeSendQueued(Zigbee *net)
{
    ZigbeeRequestsSlot *slot;
    ZigbeeApsDataRequest request;
    Aps_ApsdeReq aps;
    ZbStatus status;
    uint16_t tag;

    if (net->state != ZIGBEE_STATE_UP)
        return;

    for (;;)
    {
        slot = ZigbeeRequests_NextQueued(&net->flow);

        if (!slot)
            break;

        tag = ZigbeeRequests_FreeTag(&net->flow);
        zigbeeApsRequest(&slot->request, tag, &aps);
        status = Zb_StackApsRequest(&net->stack, &aps);

        if (status == ZB_OK)
        {
            ZigbeeRequests_MarkSent(&net->flow, slot, tag);
            net->stats.apsSent++;
            continue;
        }

        if (status == ZB_ERR_NO_SPACE || status == ZB_ERR_BUSY || status == ZB_ERR_NOT_READY)
            break;

        ZigbeeRequests_Release(&net->flow, slot, &request);
        zigbeeEmitRefused(net, &request, status);
    }
}

/* The routers told to permit joining when it is due; one the stack cannot take now is
   tried again at the next turn. */
static void zigbeeSendPermit(Zigbee *net)
{
    uint8_t asdu[3];
    uint8_t seconds;
    uint8_t sequence;
    Aps_ApsdeReq aps;
    ZbStatus status;

    if (net->state != ZIGBEE_STATE_UP || !ZigbeePermit_Due(&net->permit, net->nowMs, &seconds, &sequence))
        return;

    Dc_memset(&aps, 0, sizeof(aps));
    aps.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    aps.dstAddress = ZIGBEE_BROADCAST_ROUTERS;
    aps.profileId = ZDP_PROFILE;
    aps.clusterId = ZDP_MGMT_PERMIT_JOINING_REQ;
    aps.asdu = asdu;
    aps.asduLength = ZdpCodec_MgmtPermitJoiningReq(sequence, seconds, asdu, sizeof(asdu));
    aps.tag = ZIGBEE_REQUESTS_TAG_PERMIT;
    status = Zb_StackApsRequest(&net->stack, &aps);

    if (status == ZB_ERR_NO_SPACE || status == ZB_ERR_BUSY || status == ZB_ERR_NOT_READY)
        return;

    ZigbeePermit_Sent(&net->permit, net->nowMs);

    if (status != ZB_OK)
    {
        net->stats.permitsRefused++;
        zigbeeEmitPermit(net, ZIGBEE_PERMIT_OUTCOME_REFUSED, seconds, status, 0);
        return;
    }

    net->stats.permitsSent++;
    zigbeeEmitPermit(net, ZIGBEE_PERMIT_OUTCOME_SENT, seconds, status, 0);
}

static void zigbeeExpire(Zigbee *net)
{
    ZigbeeApsDataRequest request;

    while (ZigbeeRequests_PopExpired(&net->flow, net->nowMs, &request))
    {
        net->stats.requestsExpired++;
        zigbeeEmitApsDataConfirm(net, &request, ZIGBEE_CONFIRM_TIMEOUT, 0);
    }
}

static void zigbeeStackEndpoint(const ZigbeeSimpleDesc *from, Af_SimpleDescriptor *to)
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

static int zigbeeIsZero(const uint8_t *octets, uint32_t len)
{
    uint32_t i;

    for (i = 0; i < len; i++)
    {
        if (octets[i] != 0)
            return 0;
    }

    return 1;
}

static int zigbeeConfigValid(const ZigbeeConfig *config)
{
    uint32_t i;

    if (config->endpointCount > ZIGBEE_ENDPOINT_MAX || config->permitSeconds > ZIGBEE_PERMIT_SECONDS_MAX)
        return 0;

    if (!config->saved && zigbeeIsZero(config->linkKeySeed, ZIGBEE_KEY_OCTETS))
        return 0;

    for (i = 0; i < config->endpointCount; i++)
    {
        if (config->endpoints[i].inputClusterCount > ZIGBEE_CLUSTER_MAX ||
            config->endpoints[i].outputClusterCount > ZIGBEE_CLUSTER_MAX)
            return 0;
    }

    return 1;
}

static void zigbeeStackConfig(Zigbee *net, const ZigbeeConfig *config, Zb_StackConfig *cfg)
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
        Dc_memcpy(cfg->linkKeySeed, config->saved->linkKeySeed, ZIGBEE_KEY_OCTETS);
    }
    else
    {
        cfg->channel = config->channel;
        cfg->panId = config->panId;
        cfg->extendedPanId = config->extendedPanId;
        Dc_memcpy(cfg->networkKey, config->networkKey, ZIGBEE_KEY_OCTETS);
        Dc_memcpy(cfg->linkKeySeed, config->linkKeySeed, ZIGBEE_KEY_OCTETS);
    }

    net->channel = cfg->channel;
    Dc_memcpy(net->linkKeySeed, cfg->linkKeySeed, ZIGBEE_KEY_OCTETS);

    for (i = 0; i < config->endpointCount; i++)
        zigbeeStackEndpoint(&config->endpoints[i], &cfg->endpoints[i]);

    if (config->entropy)
    {
        cfg->entropy = zigbeeEntropy;
        cfg->entropyContext = net;
    }
}

void Zigbee_Init(Zigbee *net, ZigbeeSink sink, void *sinkContext)
{
    net->state = ZIGBEE_STATE_IDLE;
    net->stackStatus = 0;
    Dc_memset(&net->info, 0, sizeof(net->info));
    net->info.capacity = ZIGBEE_REQUESTS_CAPACITY;
    net->sink = sink;
    net->sinkContext = sinkContext;
    net->entropy = 0;
    net->entropyContext = 0;
    net->hasOwnRadio = 0;
    net->nowMs = 0;
    ZigbeeRequests_Init(&net->flow);
    ZigbeePermit_Init(&net->permit);
    net->permitOnUpS = 0;
    Dc_memset(&net->stats, 0, sizeof(net->stats));
}

DcStatus Zigbee_Start(Zigbee *net, const ZigbeeConfig *config, uint32_t nowMs)
{
    Zb_StackConfig cfg;

    if (net->state != ZIGBEE_STATE_IDLE)
        return DC_ERR_STATE;

    if (!zigbeeConfigValid(config))
        return DC_ERR_INVALID;

    net->entropy = config->entropy;
    net->entropyContext = config->entropyContext;
    net->hasOwnRadio = config->radio != 0;
    net->nowMs = nowMs;
    net->permitOnUpS = config->permitSeconds;
    zigbeeStackConfig(net, config, &cfg);

    if (!config->saved && config->channel == 0)
    {
        net->pending = cfg;
        net->scan.chosenChannel = ZIGBEE_CHANNEL_DEFAULT;
        net->scan.count = 0;

        if (Zb_StackEnergyScan(&net->stack, &net->pending, ZIGBEE_CHANNEL_MASK, ZIGBEE_SCAN_DURATION) == ZB_OK)
        {
            zigbeeEmitState(net, ZIGBEE_STATE_SCANNING);
            return DC_OK;
        }

        /* a scan that cannot even begin leaves the default channel */
        cfg.channel = ZIGBEE_CHANNEL_DEFAULT;
        net->channel = ZIGBEE_CHANNEL_DEFAULT;
    }

    if (Zb_StackStart(&net->stack, &cfg) != ZB_OK)
        return DC_ERR_INVALID;

    zigbeeEmitState(net, ZIGBEE_STATE_STARTING);
    return DC_OK;
}

DcStatus Zigbee_Capture(Zigbee *net, ZigbeeSaved *out)
{
    if (net->state != ZIGBEE_STATE_UP && net->state != ZIGBEE_STATE_LOST)
        return DC_ERR_STATE;

    if (Zb_StackCapture(&net->stack, 1, &out->state) != ZB_OK)
        return DC_ERR_STATE;

    out->channel = net->channel;
    Dc_memcpy(out->linkKeySeed, net->linkKeySeed, ZIGBEE_KEY_OCTETS);
    return DC_OK;
}

void Zigbee_Stop(Zigbee *net)
{
    if (net->state == ZIGBEE_STATE_IDLE || net->state == ZIGBEE_STATE_STOPPING || net->state == ZIGBEE_STATE_STOPPED)
        return;

    zigbeeFlush(net, ZIGBEE_CONFIRM_STOPPED);
    zigbeeEmitState(net, ZIGBEE_STATE_STOPPING);

    if (Zb_StackStop(&net->stack) != ZB_OK)
        zigbeeEmitState(net, ZIGBEE_STATE_STOPPED);
}

void Zigbee_Turn(Zigbee *net, uint32_t nowMs, uint32_t waitMs)
{
    Zb_StackEvent event;

    if (net->state == ZIGBEE_STATE_IDLE || net->state == ZIGBEE_STATE_STOPPED)
        return;

    net->nowMs = nowMs;

    if (net->hasOwnRadio)
        Zb_StackTurn(&net->stack, nowMs);
    else if (Zb_StackNextEvent(&net->stack, &event, waitMs))
        zigbeeOnStackEvent(net, &event);

    while (Zb_StackPollEvent(&net->stack, &event))
        zigbeeOnStackEvent(net, &event);

    zigbeeSendQueued(net);
    zigbeeSendPermit(net);
    zigbeeExpire(net);
}

int Zigbee_WaitsOnRcp(const Zigbee *net)
{
    if (net->hasOwnRadio || net->state == ZIGBEE_STATE_IDLE || net->state == ZIGBEE_STATE_STOPPED)
        return 0;

    return 1;
}

DcStatus Zigbee_ApsDataRequest(Zigbee *net, const ZigbeeApsDataRequest *request)
{
    DcStatus status;

    if (net->state != ZIGBEE_STATE_SCANNING && net->state != ZIGBEE_STATE_STARTING && net->state != ZIGBEE_STATE_UP &&
        net->state != ZIGBEE_STATE_LOST)
        return DC_ERR_STATE;

    if (request->asduLength > ZIGBEE_ASDU_MAX)
        return DC_ERR_INVALID;

    status = ZigbeeRequests_Queue(&net->flow, request, net->nowMs);

    if (status != DC_OK)
    {
        net->stats.requestsRefused++;
        return status;
    }

    net->stats.requestsTaken++;
    zigbeeSendQueued(net);
    return DC_OK;
}

DcStatus Zigbee_PermitJoin(Zigbee *net, uint8_t seconds)
{
    if (seconds > ZIGBEE_PERMIT_SECONDS_MAX)
        return DC_ERR_INVALID;

    if (net->state != ZIGBEE_STATE_UP)
        return DC_ERR_STATE;

    if (Zb_StackPermitJoining(&net->stack, seconds) != ZB_OK)
        return DC_ERR_IO;

    ZigbeePermit_Set(&net->permit, seconds, net->nowMs);
    zigbeeEmitPermitJoining(net, seconds);
    zigbeeSendPermit(net);
    return DC_OK;
}

DcStatus Zigbee_ForgetLinkKey(Zigbee *net, uint64_t ieee)
{
    ZbStatus status;

    if (net->state != ZIGBEE_STATE_UP)
        return DC_ERR_STATE;

    status = Zb_CoreForgetLinkKey(Zb_StackCore(&net->stack), ieee);

    if (status == ZB_ERR_NOT_FOUND)
        return DC_ERR_NOT_FOUND;

    if (status != ZB_OK)
        return DC_ERR_IO;

    return DC_OK;
}

ZigbeeState Zigbee_State(const Zigbee *net)
{
    return net->state;
}

const ZigbeeStats *Zigbee_Stats(const Zigbee *net)
{
    return &net->stats;
}

uint32_t Zigbee_Outstanding(const Zigbee *net)
{
    return ZigbeeRequests_Count(&net->flow);
}
