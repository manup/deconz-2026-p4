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
#include "sim.h"

#define SIM_RSSI_DBM -60
#define SIM_LQI 200

#define SIM_ENTROPY_SEED 0x51D0C0DEu

static uint32_t s_entropy = SIM_ENTROPY_SEED;

void Sim_InitNode(SimNode *node, uint64_t ieee)
{
    uint8_t octets[RADIO_ADDR_LEN];
    Radio_Caps caps;
    uint32_t i;

    /* what both measured RCPs report */
    Dc_memset(&caps, 0, sizeof(caps));
    caps.hasTransmit = 1;
    caps.psduIncludesFcs = 1;
    caps.handlesAckTimeout = 1;
    caps.hasEnergyScan = 1;
    LoopbackRadio_Init(&node->radio, &caps);

    for (i = 0; i < RADIO_ADDR_LEN; i++)
        octets[i] = (uint8_t)(ieee >> (8 * i));

    LoopbackRadio_SetFactoryAddress(&node->radio, octets);
    node->seen = RADIO_HANDLE_NONE;
}

void Sim_InitAir(SimAir *air)
{
    air->count = 0;
    air->carried = 0;
    s_entropy = SIM_ENTROPY_SEED;
}

void Sim_AddNode(SimAir *air, SimNode *node)
{
    if (air->count < SIM_NODE_MAX)
    {
        air->nodes[air->count] = node;
        air->count++;
    }
}

/* What from sent since its last carry, as frames for the other radios. */
static uint32_t simCollect(SimNode *from, Loopback_Sent *sent, Loopback_FrameSpec *spec)
{
    Radio_Handle newest = from->seen;
    uint32_t got;
    uint32_t count = 0;
    uint32_t i;

    got = LoopbackRadio_Sent(&from->radio, sent, LOOPBACK_TX_MAX);

    for (i = 0; i < got; i++)
    {
        if (sent[i].handle == RADIO_HANDLE_NONE || sent[i].handle <= from->seen)
            continue;

        Dc_memset(&spec[count], 0, sizeof(spec[count]));
        spec[count].len = sent[i].len;
        spec[count].bytes = sent[i].bytes;
        spec[count].rssiDbm = SIM_RSSI_DBM;
        spec[count].lqi = SIM_LQI;
        spec[count].stampTicks = 2;
        count++;

        if (sent[i].handle > newest)
            newest = sent[i].handle;
    }

    from->seen = newest;
    return count;
}

void Sim_Pump(SimAir *air, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; i < air->count; i++)
        LoopbackRadio_Pump(&air->nodes[i]->radio, nowMs);
}

void Sim_Cross(SimAir *air)
{
    Loopback_Sent sent[LOOPBACK_TX_MAX];
    Loopback_FrameSpec spec[LOOPBACK_TX_MAX];
    uint32_t count;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < air->count; i++)
    {
        count = simCollect(air->nodes[i], sent, spec);

        if (count == 0)
            continue;

        for (j = 0; j < air->count; j++)
        {
            if (j != i)
                LoopbackRadio_Inject(&air->nodes[j]->radio, spec, count);
        }

        air->carried += count;
    }
}

DcStatus Sim_Entropy(void *context, uint8_t *out, uint32_t len)
{
    uint32_t i;

    (void)context;

    for (i = 0; i < len; i++)
    {
        /* xorshift32 */
        s_entropy ^= s_entropy << 13;
        s_entropy ^= s_entropy >> 17;
        s_entropy ^= s_entropy << 5;
        out[i] = (uint8_t)s_entropy;
    }

    return DC_OK;
}

static ZbStatus simStackEntropy(void *context, uint8_t *out, uint32_t len)
{
    Sim_Entropy(context, out, len);
    return ZB_OK;
}

DcStatus Sim_StartRouter(SimDevice *device, SimAir *air, uint64_t ieee, uint32_t channel)
{
    Zb_StackConfig cfg;

    Dc_memset(device, 0, sizeof(*device));
    Sim_InitNode(&device->node, ieee);
    Sim_AddNode(air, &device->node);

    Zb_StackRouterDefaults(&cfg);
    cfg.channelMask = (uint32_t)1 << channel;
    cfg.scanAttempts = 1;
    cfg.radio = LoopbackRadio_Seam(&device->node.radio);
    cfg.entropy = simStackEntropy;

    if (Zb_StackStart(&device->stack, &cfg) != ZB_OK)
        return DC_ERR_INVALID;

    return DC_OK;
}

void Sim_TurnDevice(SimDevice *device, uint32_t nowMs)
{
    Zb_StackEvent event;

    Zb_StackTurn(&device->stack, nowMs);

    while (Zb_StackPollEvent(&device->stack, &event))
    {
        if (event.type == ZB_EVENT_NETWORK_UP)
        {
            device->isUp = 1;
            device->networkAddress = event.network.networkAddress;
        }
        else if (event.type == ZB_EVENT_NETWORK_FAILED)
        {
            device->hasFailed = 1;
        }
        else if (event.type == ZB_EVENT_DATA)
        {
            device->indications++;
        }
    }
}
