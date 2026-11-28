/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The core's sink: every entry a write may reach is set, so no write meets an empty one. */

#include "harness.h"
#include "core_action.h"

static void testEverySet(void)
{
    const RuleActionSink *sink = CoreAction_Sink();

    CHECK(sink->requestLight && sink->actGroup && sink->makeGroup && sink->setGroupText &&
              sink->setGroupHidden && sink->addLight && sink->removeLight && sink->deleteGroup,
          "the lights' and the groups' calls");
    CHECK(sink->makeScene && sink->storeScene && sink->recallScene && sink->nameScene && sink->deleteScene,
          "the scenes' calls");
    CHECK(sink->requestItems && sink->setItem && sink->setVirtual && sink->nameVirtual && sink->addVirtual &&
              sink->deleteVirtual && sink->hideSensor && sink->deleteDevice,
          "the sensors' and the devices' calls");
    CHECK(sink->permitJoin && sink->unlock && sink->search, "the gateway's calls");
    CHECK(sink->makeRule && sink->setRule && sink->deleteRule && sink->makeSchedule && sink->setSchedule &&
              sink->deleteSchedule,
          "the rules' and the schedules' calls");
}

int main(void)
{
    testEverySet();
    return Harness_Finish("core_action");
}
