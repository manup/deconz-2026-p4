/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef SIM_H
#define SIM_H

/* A simulated Zigbee network for the sim suites.

   Each node is a phoscon_zbstack loopback radio; the air carries every frame a node
   sends to every other node before the next turn, the way phoscon_zbstack's own
   two-stack suite does (test/stack/cases_events.c there). A simulated device is a
   real Zb_Stack, a router, on such a radio. Everything runs on one thread on the
   suite's own time, so a run is the same every time. */

#include <stdint.h>
#include "loopback_radio.h"
#include "zb_stack.h"
#include "dc_status.h"

#define SIM_NODE_MAX 6
#define SIM_TURN_MS 10

typedef struct SimNode
{
    Loopback_Radio radio;
    Radio_Handle seen;          /* the newest transmit already carried */
} SimNode;

typedef struct SimAir
{
    SimNode *nodes[SIM_NODE_MAX];
    uint32_t count;
    uint32_t carried;
} SimAir;

typedef struct SimDevice
{
    SimNode node;
    Zb_Stack stack;
    int isUp;
    int hasFailed;
    uint16_t networkAddress;
    uint32_t indications;       /* frames for its endpoints */
} SimDevice;

/* A radio with ieee as its factory address, as the RCPs report one, and an energy scan. */
void Sim_InitNode(SimNode *node, uint64_t ieee);
/* An empty air, and the suite's entropy from its start, so a case runs the same whatever ran before. */
void Sim_InitAir(SimAir *air);
void Sim_AddNode(SimAir *air, SimNode *node);
/* Every frame a node sent since the last call arrives in front of every other node. */
void Sim_Cross(SimAir *air);
/* Advances every node's radio, which is when a dwell of an energy scan answers. */
void Sim_Pump(SimAir *air, uint32_t nowMs);

/* The suite's entropy: a fixed sequence, so a run is repeatable. Never a secure source. */
DcStatus Sim_Entropy(void *context, uint8_t *out, uint32_t len);

/* A router that joins the network on channel; its node is put on air. */
DcStatus Sim_StartRouter(SimDevice *device, SimAir *air, uint64_t ieee, uint32_t channel);
void Sim_TurnDevice(SimDevice *device, uint32_t nowMs);

#endif /* SIM_H */
