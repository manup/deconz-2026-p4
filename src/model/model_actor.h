/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_ACTOR_H
#define MODEL_ACTOR_H

/* The model's actor: a Model (model.h) on the core queue beside the supervisor, a
   component of it (lifecycle.h), and network 0's client: the network's messages come
   in (net_msg.h), its requests go out to it. One timer on the timer actor is armed
   for the model's next deadline. What the model learns of a device is logged; no key
   is ever among it. One per process: its state is a file-scope struct. */

#include "actor/plugin.h"
#include "dc_status.h"
#include "model.h"

/* Registers the actor on the core queue, which main.c creates and serves; ddf, 0 for
   none, is read-only from then on and outlives the actor, as atoms, the process's
   table the index is of, does. */
DcStatus ModelActor_Init(const DdfIndex *ddf, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms);

/* The model, for a test that has stopped the runtime; its devices and counters. Also
   for an actor beside it on the core queue, the REST API's, which reads it there. */
const Model *ModelActor_Model(void);

/* On the core queue, for the REST API's actor: Model_RequestCommands and Model_Cancel
   on the actor's model, its timer armed again for what they changed. */
uint32_t ModelActor_RequestCommands(uint64_t ieee, uint32_t resource, const ModelCommandIn *commands, uint32_t count,
                                    ModelRefusal *refusal, uint32_t *refused);
DcStatus ModelActor_Cancel(uint32_t id);

/* The model's every event, told to watch as the model tells it, on the core queue: for
   the REST API's actor, which sends a request's handled event to its WebSocket. The
   event's pointers hold while it is told. One watcher; set before the runtime runs. */
typedef void (*ModelActorWatch)(void *context, const ModelEvent *event);
void ModelActor_Watch(ModelActorWatch watch, void *context);

#endif /* MODEL_ACTOR_H */
