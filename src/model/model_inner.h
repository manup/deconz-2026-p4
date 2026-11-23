/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_INNER_H
#define MODEL_INNER_H

/* What the model's own files share, and no file of src/ outside the model layer includes
   (the source audit fails on one): the model is one module, model.h its face, in several
   files, each of one concern:
   - model.c: the device table, the interview, frames and confirms routed to their
     machines, the turn;
   - model_requests.c: requests, their state changes and commands;
   - model_restore.c: the devices, items and groups kept in zll.db given back, and what
     is due to be kept chosen (keep-parity.md).
   Each part's functions carry its file's name (ModelRequests_), the table's ModelInner_. */

#include <stdint.h>
#include "dc_status.h"
#include "model.h"

#define MODEL_TX_ACK 0x04               /* APS acknowledged (Table 2-2's TxOptions) */
#define MODEL_PROFILE_HA 0x0104

/* model.c */

uint32_t ModelInner_IndexOf(const Model *model, const ModelDevice *device);
ModelDevice *ModelInner_ByIeee(Model *model, uint64_t ieee);
/* The next ZCL sequence number of a read or a request's frame. */
uint8_t ModelInner_NextSequence(Model *model);
/* request handed to the model's sink, counted until its confirm; DC_ERR_NO_SPACE when the sink refuses it. */
DcStatus ModelInner_Request(Model *model, const NetDataRequest *request);
/* A device of ieee added to the table; 0 when it is full. */
ModelDevice *ModelInner_Add(Model *model, uint64_t ieee);
/* The model's event of type for the device, handed to its sink. */
void ModelInner_Tell(Model *model, ModelEventType type, const ModelDevice *device, uint64_t ieee);
/* A node known though the table holds no device of it; one that finds no room ends the
   removal of bindings to unknown nodes. */
void ModelInner_Learn(Model *model, uint64_t ieee);
/* A name as the atom it is; none when the table refuses it, counted. */
DcAtom ModelInner_Name(Model *model, DcStr text);
/* 1 when the endpoint serves the Basic cluster. */
int ModelInner_ServesBasic(const ModelSimpleDesc *desc);
/* The DDFs asked for the device's manufacturer and model, when it named both, each
   matchexpr evaluated against the device as it is now. */
void ModelInner_Match(Model *model, ModelDevice *device);
/* The resources of a device matched without doubt, one a sub-device, packed after the
   others'; kept the device as zll.db has it, or 0. */
void ModelInner_MakeResources(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs);
/* Each sub-device's config/group, kept or its default, allocated as legacy's
   DEV_AllocateGroup does. */
void ModelInner_AllocateGroups(Model *model, ModelDevice *device, const ModelKeptDevice *kept);
/* A first round of bindings for a device with resources, once the coordinator is known. */
void ModelInner_BindStart(Model *model, ModelDevice *device, uint32_t nowMs);

/* model_requests.c */

/* A request's change machine given an event. */
void ModelRequests_Event(Model *model, ModelRequest *request, ModelChangeEventType type, uint32_t nowMs);
/* The device's oldest request that wants to send, sent, when the device may be sent to. */
void ModelRequests_Turn(Model *model, ModelDevice *device, uint32_t nowMs);
/* Each device's requests given their turn. */
void ModelRequests_Tick(Model *model, uint32_t nowMs);
/* The confirm of a request's frame. */
void ModelRequests_Confirm(Model *model, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs);
/* The device's items set from it since a request looked last: each a verdict on its target. */
void ModelRequests_Heard(Model *model, ModelDevice *device, uint32_t nowMs);
/* A Write Attributes Response, or a Default Response to a Write Attributes, of a
   target's cluster and its last write's sequence number: the device's status for it. */
void ModelRequests_Answer(Model *model, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs);
/* Every open request of the device ended with result. */
void ModelRequests_EndAll(Model *model, ModelDevice *device, ModelChangeResult result, uint32_t nowMs);

/* model_restore.c */

/* 1 when the item is one legacy keeps: of a type it writes as text, and not one it skips
   (state/presence, attr/mode in scenes mode); config/group is the device save's. */
int ModelRestore_IsKeptType(const Model *model, const ModelItem *item);
/* The kept items' values given back, as legacy's DEV_InitDeviceDescriptionItem gives
   them, each as heard at its row's time. */
void ModelRestore_Items(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs);

#endif /* MODEL_INNER_H */
