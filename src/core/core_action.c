/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_actor.h"

static CoreActorRunner s_runner;
static void *s_runnerContext;

static uint32_t coreActionLight(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                                uint32_t count)
{
    DeviceRefusal refusal;
    uint32_t refused;

    (void)context;
    return CoreActor_RequestCommands(ieee, resource, commands, count, &refusal, &refused);
}

static DeviceRefusal coreActionGroup(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                                     uint32_t transitionMs, const ModelGroupAction *action)
{
    (void)context;
    return CoreActor_GroupAction(address, commands, count, transitionMs, action);
}

/* a write rule_action has not mapped, through the REST actor's routes */
static int coreActionRun(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    return s_runner && s_runner(s_runnerContext, address, method, body);
}

static const RuleActionSink s_sink = { coreActionLight, coreActionGroup, coreActionRun, 0 };

const RuleActionSink *CoreActor_ActionSink(void)
{
    return &s_sink;
}

void CoreActor_SetRunner(CoreActorRunner runner, void *context)
{
    s_runner = runner;
    s_runnerContext = context;
}
