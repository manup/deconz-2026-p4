/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model.h"
#include "dc_mem.h"
#include "model_parse.h"
#include "model_tag.h"
#include "model_inner.h"

#define MODEL_ITEM_TEXT_CAP 160         /* an item's value as text, ModelItem_Text's */

/* Requests: their state changes, a device's sent one at a time. */

static uint32_t modelSlotOf(const Model *model, const ModelRequest *request)
{
    return (uint32_t)(request - model->requests);
}

static ModelResource *modelRequestResource(Model *model, const ModelRequest *request)
{
    const ModelDevice *device = &model->devices[request->device];

    return &model->resources[device->firstResource + request->resource];
}

static ModelItem *modelRequestItem(Model *model, const ModelRequest *request, uint32_t target)
{
    return &model->items[modelRequestResource(model, request)->firstItem + request->items[target]];
}

/* Two items at the same value: their values as the log writes them, which is what a
   QVariant's comparison in legacy's verifyItemChange comes to for the types items have. */
static int modelItemEquals(const ModelItem *a, const ModelItem *b)
{
    char textA[MODEL_ITEM_TEXT_CAP];
    char textB[MODEL_ITEM_TEXT_CAP];
    uint32_t lengthA = ModelItem_Text(a, textA, sizeof(textA));
    uint32_t lengthB = ModelItem_Text(b, textB, sizeof(textB));

    return a->type == b->type && lengthA == lengthB && Dc_memcmp(textA, textB, lengthA) == 0;
}

/* The request's end, counted and told; then it is forgotten. */
static void modelRequestDone(Model *model, ModelRequest *request)
{
    ModelDevice *device = &model->devices[request->device];
    ModelEvent event;

    if (device->changeSending == modelSlotOf(model, request) + 1)
        device->changeSending = 0;

    if (request->change.result == MODEL_CHANGE_FINISHED)
        model->stats.requestsFinished++;
    else if (request->change.result == MODEL_CHANGE_CANCELLED)
        model->stats.requestsCancelled++;
    else if (request->change.result == MODEL_CHANGE_REPLACED)
        model->stats.requestsReplaced++;
    else
        model->stats.requestsFailed++;

    if (model->sink.event)
    {
        Dc_memset(&event, 0, sizeof(event));
        event.type = MODEL_EVENT_REQUEST_HANDLED;
        event.device = device;
        event.ieee = device->ieee;
        event.request = request;
        model->sink.event(model->sink.context, &event);
    }

    Dc_memset(request, 0, sizeof(*request));
}

static void modelChangeApply(Model *model, ModelRequest *request, const ModelChangeEvent *event);

void ModelRequests_Event(Model *model, ModelRequest *request, ModelChangeEventType type, uint32_t nowMs)
{
    ModelChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = nowMs;
    modelChangeApply(model, request, &event);
}

static void modelChangeEnd(Model *model, ModelRequest *request, ModelChangeResult result, uint32_t nowMs)
{
    ModelChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_CHANGE_EV_END;
    event.nowMs = nowMs;
    event.result = result;
    modelChangeApply(model, request, &event);
}

/* A command's frame, as legacy's ZCL_SendCommand sends one: without an APS acknowledgement. */
static void modelChangeSendFrame(Model *model, ModelRequest *request, uint32_t index, uint32_t nowMs)
{
    ModelDevice *device = &model->devices[request->device];
    ModelSend *send = &request->sends[index];
    NetDataRequest net;

    device->changeStep++;
    Dc_memset(&net, 0, sizeof(net));
    net.tag = ModelTag_Make(request->device, MODEL_TAG_CHANGE, device->changeStep);
    net.dstAddrMode = NET_ADDR_MODE_NWK;
    net.dstAddress = device->networkAddress;
    net.dstEndpoint = send->endpoint;
    net.srcEndpoint = MODEL_ENDPOINT;
    net.profileId = MODEL_PROFILE_HA;
    net.clusterId = send->cluster;
    send->sequence = ModelInner_NextSequence(model);
    net.asduLength = (uint16_t)ModelZcl_Command(send->frameControl, send->mf, (uint8_t)send->sequence,
                                                send->command, send->payload, send->length, net.asdu, NET_ASDU_MAX);

    if (net.dstEndpoint != DDF_EP_AUTO && net.dstEndpoint != DDF_EP_ANY && net.asduLength > 0 &&
        ModelInner_Request(model, &net) == DC_OK)
    {
        device->changeSending = modelSlotOf(model, request) + 1;
        model->stats.commandsSent++;
        return;
    }

    model->stats.requestsRefused++;
    ModelRequests_Event(model, request, MODEL_CHANGE_EV_NOT_SENT, nowMs);
}

/* A target's write, as legacy's ZCL_WriteAttribute sends one: APS acknowledged, to its
   function's endpoint, the sub-device's when it names none; or its read, as a read's. */
static void modelChangeSend(Model *model, ModelRequest *request, const ModelChangeAction *action, uint32_t nowMs)
{
    ModelDevice *device = &model->devices[request->device];
    ModelResource *resource = modelRequestResource(model, request);
    ModelItem *item = modelRequestItem(model, request, action->target);
    const DdfFunction *fn = &item->ddf->write;
    uint8_t value[MODEL_ZCL_VALUE_MAX];
    uint32_t length = 0;
    NetDataRequest net;
    uint16_t mf = 0;

    if (action->type == MODEL_CHANGE_ACT_READ)
        fn = &item->ddf->read;

    device->changeStep++;
    Dc_memset(&net, 0, sizeof(net));
    net.tag = ModelTag_Make(request->device, MODEL_TAG_CHANGE, device->changeStep);
    net.dstAddrMode = NET_ADDR_MODE_NWK;
    net.dstAddress = device->networkAddress;
    net.dstEndpoint = DDF_EP_AUTO;
    net.srcEndpoint = MODEL_ENDPOINT;
    net.profileId = MODEL_PROFILE_HA;
    net.clusterId = fn->cluster;

    if (fn->hasEp)
        net.dstEndpoint = fn->ep;

    if (net.dstEndpoint == DDF_EP_AUTO)
        net.dstEndpoint = resource->endpoint;

    if (fn->hasMf)
        mf = fn->mf;

    if (action->type == MODEL_CHANGE_ACT_WRITE)
    {
        /* the items its eval reads may have changed since the request was checked */
        if (ModelParse_WriteValue(model, device, resource, &request->targets[action->target], fn, value,
                                  sizeof(value), &length) != DC_OK)
        {
            model->stats.writesRefused++;
            modelChangeEnd(model, request, MODEL_CHANGE_REFUSED, nowMs);
            return;
        }

        net.txOptions = MODEL_TX_ACK;
        request->sequences[action->target] = ModelInner_NextSequence(model);
        net.asduLength = (uint16_t)ModelZcl_WriteAttribute((uint8_t)request->sequences[action->target], mf,
                                                           fn->at[0], fn->dt, value, length, net.asdu, NET_ASDU_MAX);
    }
    else
    {
        net.asduLength = (uint16_t)ModelZcl_ReadItem(ModelInner_NextSequence(model), mf, fn->at, fn->atCount, net.asdu,
                                                     NET_ASDU_MAX);
    }

    if (net.dstEndpoint != DDF_EP_AUTO && net.dstEndpoint != DDF_EP_ANY && net.asduLength > 0 &&
        ModelInner_Request(model, &net) == DC_OK)
    {
        device->changeSending = modelSlotOf(model, request) + 1;

        if (action->type == MODEL_CHANGE_ACT_WRITE)
            model->stats.writesSent++;

        return;
    }

    model->stats.requestsRefused++;
    ModelRequests_Event(model, request, MODEL_CHANGE_EV_NOT_SENT, nowMs);
}

static void modelChangeApply(Model *model, ModelRequest *request, const ModelChangeEvent *event)
{
    ModelDevice *device = &model->devices[request->device];
    ModelChangeAction action;

    ModelChange_Handle(&request->change, event, &action);

    /* a send's confirm no longer waited for: by its deadline, or its change's end */
    if (!ModelChange_IsSending(&request->change) && device->changeSending == modelSlotOf(model, request) + 1)
        device->changeSending = 0;

    if (action.isDone)
    {
        modelRequestDone(model, request);
        return;
    }

    if (action.type == MODEL_CHANGE_ACT_SEND)
        modelChangeSendFrame(model, request, action.target, event->nowMs);
    else if (action.type != MODEL_CHANGE_ACT_NONE)
        modelChangeSend(model, request, &action, event->nowMs);
}

/* The network takes a frame for the device: it is up, fewer requests wait than legacy
   allows, none of the device's own is out, and the device listens: its receiver on and
   reachable, or a sleeper heard within MODEL_AWAKE_MS. */
static int modelMaySend(const Model *model, const ModelDevice *device, uint32_t nowMs)
{
    if (!model->hasReadTick || model->requestsOut >= MODEL_REQUESTS_OUT_MAX || device->changeSending != 0 ||
        device->resourceCount == 0)
        return 0;

    if ((device->capability & MODEL_CAPABILITY_RX_ON) != 0)
        return !device->isUnreachable;

    return device->isHeard && nowMs - device->heardMs < MODEL_AWAKE_MS;
}

/* The device's oldest request that wants to send, sent, when the device may be sent to. */
void ModelRequests_Turn(Model *model, ModelDevice *device, uint32_t nowMs)
{
    uint32_t index = ModelInner_IndexOf(model, device);
    ModelRequest *oldest = 0;
    ModelRequest *request;
    uint32_t i;

    if (!modelMaySend(model, device, nowMs))
        return;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        if (request->id != 0 && request->device == index && ModelChange_WantsTurn(&request->change) &&
            (!oldest || request->id < oldest->id))
            oldest = request;
    }

    if (oldest)
        ModelRequests_Event(model, oldest, MODEL_CHANGE_EV_TURN, nowMs);
}

void ModelRequests_Tick(Model *model, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed)
            ModelRequests_Turn(model, &model->devices[i], nowMs);
    }
}

void ModelRequests_Confirm(Model *model, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs)
{
    ModelRequest *request;
    ModelChangeEventType type = MODEL_CHANGE_EV_NOT_SENT;

    /* one of a request cancelled, or of a send whose confirm was given up on */
    if (device->changeSending == 0 || !ModelTag_IsStep(confirm->tag, device->changeStep))
        return;

    request = &model->requests[device->changeSending - 1];
    device->changeSending = 0;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        type = MODEL_CHANGE_EV_CONFIRMED;

    ModelRequests_Event(model, request, type, nowMs);
    ModelRequests_Turn(model, device, nowMs);
}

/* The device's items set from it since a request looked last: each a verdict on its target. */
void ModelRequests_Heard(Model *model, ModelDevice *device, uint32_t nowMs)
{
    uint32_t index = ModelInner_IndexOf(model, device);
    ModelChangeEvent event;
    ModelRequest *request;
    ModelItem *item;
    uint32_t i;
    uint32_t t;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == index && t < request->count; t++)
        {
            item = modelRequestItem(model, request, t);

            if (item->heardCount == request->heardCounts[t])
                continue;

            request->heardCounts[t] = item->heardCount;
            Dc_memset(&event, 0, sizeof(event));
            event.type = MODEL_CHANGE_EV_HEARD;
            event.nowMs = nowMs;
            event.target = t;
            event.isSynced = modelItemEquals(item, &request->targets[t]);
            modelChangeApply(model, request, &event);
        }
    }
}

/* A Write Attributes Response, or a Default Response to a Write Attributes, of a
   target's cluster and its last write's sequence number: the device's status for it. */
void ModelRequests_Answer(Model *model, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    uint32_t index = ModelInner_IndexOf(model, device);
    ModelChangeEvent event;
    ModelZclHeader header;
    ModelRequest *request;
    const DdfFunction *fn;
    const uint8_t *payload;
    uint32_t length;
    uint8_t status;
    uint32_t i;
    uint32_t t;

    if (indication->profileId != MODEL_PROFILE_HA ||
        ModelZcl_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        (header.frameControl & MODEL_ZCL_FC_CLUSTER) != 0)
        return;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    /* a command's: of its frame's cluster, sequence number and command */
    for (i = 0; header.command == MODEL_ZCL_DEFAULT_RESPONSE && length >= 2 && i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == index && t < request->sendCount; t++)
        {
            if (request->sends[t].cluster != indication->clusterId ||
                request->sends[t].sequence != header.sequence || request->sends[t].command != payload[0])
                continue;

            request->sends[t].sequence = 0xffff;
            Dc_memset(&event, 0, sizeof(event));
            event.type = MODEL_CHANGE_EV_SEND_STATUS;
            event.nowMs = nowMs;
            event.target = t;
            event.status = payload[1];
            modelChangeApply(model, request, &event);
        }
    }

    if (header.command != MODEL_ZCL_WRITE_ATTRIBUTES_RESPONSE &&
        (header.command != MODEL_ZCL_DEFAULT_RESPONSE || length < 2 || payload[0] != MODEL_ZCL_WRITE_ATTRIBUTES))
        return;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == index && t < request->count; t++)
        {
            fn = &modelRequestItem(model, request, t)->ddf->write;

            /* a target a command's frame sets is never written: its sequence number is none */
            if (fn->cluster != indication->clusterId || request->sequences[t] != header.sequence ||
                request->change.targets[t].isBySend)
                continue;

            status = payload[1];

            if (header.command == MODEL_ZCL_WRITE_ATTRIBUTES_RESPONSE &&
                ModelZcl_WriteStatus(payload, length, fn->at[0], &status) != DC_OK)
                continue;

            request->sequences[t] = 0xffff;
            Dc_memset(&event, 0, sizeof(event));
            event.type = MODEL_CHANGE_EV_WRITTEN;
            event.nowMs = nowMs;
            event.target = t;
            event.status = status;
            modelChangeApply(model, request, &event);
        }
    }
}

/* Every open request of the device ended with result. */
void ModelRequests_EndAll(Model *model, ModelDevice *device, ModelChangeResult result, uint32_t nowMs)
{
    uint32_t index = ModelInner_IndexOf(model, device);
    uint32_t i;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id != 0 && model->requests[i].device == index)
            modelChangeEnd(model, &model->requests[i], result, nowMs);
    }
}

/* An item a request may set: its write a zcl:attr of one attribute with a dt and an eval,
   as legacy's writeZclAttribute takes no other. */
static int modelIsWritable(const ModelItem *item)
{
    const DdfFunction *fn = &item->ddf->write;

    return fn->fn == DDF_FN_ZCL_ATTR && fn->hasCluster && fn->atCount == 1 && fn->hasDt && fn->program != 0;
}

static int modelItemIndexNamed(const Model *model, const ModelResource *resource, const char *name, uint32_t *index)
{
    DcAtom atom;
    uint32_t i;

    if (!name || DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK ||
        atom == 0)
        return 0;

    for (i = 0; i < resource->itemCount; i++)
    {
        if (model->items[resource->firstItem + i].ddf->name == atom)
        {
            *index = i;
            return 1;
        }
    }

    return 0;
}

static int modelIsSameRequest(const ModelRequest *a, const ModelRequest *b)
{
    uint32_t t;

    if (a->device != b->device || a->resource != b->resource || a->count != b->count)
        return 0;

    for (t = 0; t < a->count; t++)
    {
        if (a->items[t] != b->items[t])
            return 0;
    }

    return 1;
}

/* The request's targets checked, each against its item and its write; *refusal when one
   is refused. */
static ModelRefusal modelRequestCheck(Model *model, ModelDevice *device, ModelResource *resource,
                                      const ModelTarget *targets, uint32_t count, ModelRequest *made,
                                      uint32_t *refused)
{
    uint8_t value[MODEL_ZCL_VALUE_MAX];
    const ModelItem *item;
    uint32_t length;
    uint32_t index;
    uint32_t i;
    uint32_t t;

    for (i = 0; i < count; i++)
    {
        *refused = i;

        if (!modelItemIndexNamed(model, resource, targets[i].name, &index))
            return MODEL_REFUSED_NO_ITEM;

        item = &model->items[resource->firstItem + index];

        if (!modelIsWritable(item))
            return MODEL_REFUSED_NOT_WRITABLE;

        /* a later target of the same item takes the earlier's place */
        for (t = 0; t < made->count && made->items[t] != index; t++)
        {
        }

        if (t == made->count)
            made->count++;

        made->items[t] = index;
        made->targets[t] = *item;
        made->heardCounts[t] = item->heardCount;
        made->sequences[t] = 0xffff;

        if (ModelItem_Set(&made->targets[t], &targets[i].value) == MODEL_ITEM_REFUSED ||
            ModelParse_WriteValue(model, device, resource, &made->targets[t], &item->ddf->write, value, sizeof(value),
                                  &length) != DC_OK)
            return MODEL_REFUSED_INVALID_VALUE;
    }

    return MODEL_REFUSED_NONE;
}

#define MODEL_SUB_ITEMS_MAX 128         /* a sub-device's items a command's expressions see as they are to be */

/* Commands: the generic ones a sub-device is offered, as its DDF changes them (ddf-commands.md §6). */

static const DdfCommand *modelEntryOf(const DdfSubDevice *sub, DcAtom name)
{
    uint32_t i;

    for (i = 0; i < sub->commandCount; i++)
    {
        if (sub->commands[i].name == name)
            return &sub->commands[i];
    }

    return 0;
}

static int modelHasItem(const DdfSubDevice *sub, DcAtom name)
{
    uint32_t i;

    for (i = 0; i < sub->itemCount; i++)
    {
        if (sub->items[i].name == name)
            return 1;
    }

    return 0;
}

/* The generic command, each field the entry gives taking its place whole. */
static void modelCommandMerge(const DdfCommand *generic, const DdfCommand *entry, DdfCommand *out)
{
    Dc_memset(out, 0, sizeof(*out));

    if (generic)
        *out = *generic;

    if (!entry)
        return;

    out->name = entry->name;
    out->isDisabled = entry->isDisabled;

    if (entry->description)
        out->description = entry->description;

    if (entry->hasParams)
    {
        out->hasParams = 1;
        out->paramCount = entry->paramCount;
        Dc_memcpy(out->params, entry->params, sizeof(out->params));
    }

    if (entry->hasTargets)
    {
        out->hasTargets = 1;
        out->targetCount = entry->targetCount;
        Dc_memcpy(out->targets, entry->targets, sizeof(out->targets));
    }

    if (entry->hasRequires)
    {
        out->hasRequires = 1;
        out->requiresCount = entry->requiresCount;
        Dc_memcpy(out->requires, entry->requires, sizeof(out->requires));
    }

    if (entry->hasSend)
    {
        out->hasSend = 1;
        out->send = entry->send;
        out->payload = entry->payload;
    }

    if (entry->hasStateTimeout)
    {
        out->hasStateTimeout = 1;
        out->stateTimeout = entry->stateTimeout;
    }

    if (entry->hasChangeTimeout)
    {
        out->hasChangeTimeout = 1;
        out->changeTimeout = entry->changeTimeout;
    }
}

/* A generic command is offered when the sub-device has its required items, its targets'
   when it names none; one the DDF names, unless it takes it away. */
static int modelIsOffered(const DdfSubDevice *sub, const DdfCommand *command, int isNamed)
{
    uint32_t i;

    if (command->isDisabled)
        return 0;

    if (isNamed)
        return 1;

    for (i = 0; command->hasRequires && i < command->requiresCount; i++)
    {
        if (!modelHasItem(sub, command->requires[i]))
            return 0;
    }

    for (i = 0; !command->hasRequires && i < command->targetCount; i++)
    {
        if (!modelHasItem(sub, command->targets[i].item))
            return 0;
    }

    return 1;
}

static const DdfSubDevice *modelSubDeviceOf(const Model *model, const ModelDevice *device, uint32_t resource)
{
    if (!device || resource >= device->resourceCount)
        return 0;

    return model->resources[device->firstResource + resource].ddf;
}

int Model_CommandAt(const Model *model, const ModelDevice *device, uint32_t resource, uint32_t index,
                    DdfCommand *out)
{
    const DdfSubDevice *sub = modelSubDeviceOf(model, device, resource);
    const DdfCommand *entry;
    uint32_t n = 0;
    uint32_t i;

    if (!sub)
        return 0;

    for (i = 0; model->generic && i < model->generic->commandCount; i++)
    {
        entry = modelEntryOf(sub, model->generic->commands[i].name);
        modelCommandMerge(&model->generic->commands[i], entry, out);

        if (!modelIsOffered(sub, out, entry != 0))
            continue;

        if (n == index)
            return 1;

        n++;
    }

    /* the DDF's own, of names no generic command has */
    for (i = 0; i < sub->commandCount; i++)
    {
        if (model->generic && DdfGeneric_Command(model->generic, sub->commands[i].name))
            continue;

        modelCommandMerge(0, &sub->commands[i], out);

        if (!modelIsOffered(sub, out, 1))
            continue;

        if (n == index)
            return 1;

        n++;
    }

    return 0;
}

int Model_CommandOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name,
                    DdfCommand *out)
{
    const DdfSubDevice *sub = modelSubDeviceOf(model, device, resource);
    const DdfCommand *generic = 0;
    const DdfCommand *entry;
    DcAtom atom;

    if (!sub || !name || DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK ||
        atom == 0)
        return 0;

    if (model->generic)
        generic = DdfGeneric_Command(model->generic, atom);

    entry = modelEntryOf(sub, atom);

    if (!generic && !entry)
        return 0;

    modelCommandMerge(generic, entry, out);
    return modelIsOffered(sub, out, entry != 0);
}

/* What a request asks: its items' targets, or its commands. */
typedef struct ModelAsk
{
    const ModelTarget *targets;
    const ModelCommandIn *commands;
    uint32_t count;
    int isVerifyFirst;
} ModelAsk;

/* Each item of the sub-device as it is to be: the target of its newest open request. */
static void modelExpected(Model *model, const ModelRequest *made, ModelItem **expected, uint32_t count)
{
    uint32_t ids[MODEL_SUB_ITEMS_MAX];
    ModelRequest *request;
    uint32_t index;
    uint32_t i;
    uint32_t t;

    Dc_memset(expected, 0, count * sizeof(expected[0]));
    Dc_memset(ids, 0, sizeof(ids));

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == made->device && request->resource == made->resource &&
                    t < request->count; t++)
        {
            index = request->items[t];

            if (index < count && request->id > ids[index])
            {
                ids[index] = request->id;
                expected[index] = &request->targets[t];
            }
        }
    }
}

/* Its parameters' values, in the command's order: the request's, or else their defaults,
   each of its type and in its range. */
static ModelRefusal modelCommandParams(Model *model, const DdfCommand *command, const ModelCommandIn *in,
                                       JsValue *values)
{
    const DdfParam *param;
    const char *type;
    uint8_t isGiven[DDF_COMMAND_PARAM_MAX];
    uint32_t i;
    uint32_t j;

    Dc_memset(isGiven, 0, sizeof(isGiven));

    for (i = 0; i < in->paramCount; i++)
    {
        for (j = 0; j < command->paramCount; j++)
        {
            if (in->params[i].name &&
                Dc_streq(DcAtoms_Text(model->atoms, command->params[j].name).text, in->params[i].name))
                break;
        }

        if (j == command->paramCount)
            return MODEL_REFUSED_NO_PARAM;

        isGiven[j] = 1;
        values[j] = in->params[i].value;
    }

    for (j = 0; j < command->paramCount; j++)
    {
        param = &command->params[j];
        type = DcAtoms_Text(model->atoms, param->datatype).text;

        if (!isGiven[j] && param->defaultValue.kind == DDF_VALUE_BOOL)
            values[j] = Js_Bool(param->defaultValue.number != 0);
        else if (!isGiven[j] && param->defaultValue.kind == DDF_VALUE_NUMBER)
            values[j] = Js_Number((double)param->defaultValue.number);
        else if (!isGiven[j] && param->defaultValue.kind == DDF_VALUE_STRING)
            values[j] = Js_StaticString(param->defaultValue.text, Dc_strnlen(param->defaultValue.text, 0xffffu));
        else if (!isGiven[j])
            return MODEL_REFUSED_NO_PARAM;

        if (Dc_streq(type, "Bool"))
        {
            if (values[j].type != JS_BOOL)
                return MODEL_REFUSED_NO_PARAM;
        }
        else if (Dc_streq(type, "String") || Dc_streq(type, "TimePattern"))
        {
            if (values[j].type != JS_STRING)
                return MODEL_REFUSED_NO_PARAM;
        }
        else if (values[j].type != JS_NUMBER || Js_IsNaN(values[j].number) ||
                 (!Dc_streq(type, "Double") && values[j].number != (double)(int64_t)values[j].number) ||
                 (param->hasRange && (values[j].number < (double)param->rangeMin ||
                                      values[j].number > (double)param->rangeMax)))
        {
            return MODEL_REFUSED_NO_PARAM;
        }
    }

    return MODEL_REFUSED_NONE;
}

/* A command's send as a frame of the request's, its payload made now. */
static ModelRefusal modelCommandSend(Model *model, ModelDevice *device, ModelResource *resource,
                                     const DdfCommand *command, ModelCommandScope *scope, ModelSend *send)
{
    const DdfFunction *fn = &command->send;
    uint32_t length = 0;
    DcStatus status;

    if (fn->fn != DDF_FN_ZCL_CMD || !fn->hasCluster || !fn->hasCmd || fn->cmd == DDF_CMD_ANY)
        return MODEL_REFUSED_NO_SEND;

    status = ModelParse_CommandPayload(model, device, resource, scope, send->payload, sizeof(send->payload),
                                       &length);

    if (status == DC_ERR_NOT_FOUND)
        return MODEL_REFUSED_NOT_KNOWN;

    if (status != DC_OK)
        return MODEL_REFUSED_INVALID_VALUE;

    send->length = (uint8_t)length;
    send->cluster = fn->cluster;
    send->command = (uint8_t)fn->cmd;
    send->sequence = 0xffff;
    send->endpoint = resource->endpoint;

    if (fn->hasEp && fn->ep != DDF_EP_AUTO)
        send->endpoint = fn->ep;

    if (fn->hasMf)
        send->mf = fn->mf;

    /* as legacy's ZCL_SendCommand: the cluster's own, no default response asked for, or the DDF's own */
    send->frameControl = MODEL_ZCL_FC_CLUSTER | MODEL_ZCL_FC_NO_DEFAULT_RESPONSE;

    if (fn->hasMf && fn->mf != 0)
        send->frameControl |= MODEL_ZCL_FC_MANUFACTURER;

    if (fn->hasFc)
        send->frameControl = fn->fc;

    return MODEL_REFUSED_NONE;
}

/* A request's commands checked and made: their targets, from the items as they are to
   be, and their frames; *spec what its change is made of. */
static ModelRefusal modelCommandsCheck(Model *model, ModelDevice *device, ModelResource *resource,
                                       const ModelAsk *ask, ModelRequest *made, ModelChangeSpec *spec,
                                       uint32_t *refused)
{
    ModelItem *expected[MODEL_SUB_ITEMS_MAX];
    JsValue params[DDF_COMMAND_PARAM_MAX];
    ModelCommandScope scope;
    DdfCommand command;
    ModelItem value;
    const ModelItem *item;
    ModelRefusal refusal;
    DcStatus status;
    uint32_t expectedCount = resource->itemCount;
    uint32_t index;
    uint32_t i;
    uint32_t k;
    uint32_t t;

    if (expectedCount > MODEL_SUB_ITEMS_MAX)
        expectedCount = MODEL_SUB_ITEMS_MAX;

    modelExpected(model, made, expected, expectedCount);

    for (i = 0; i < ask->count; i++)
    {
        *refused = i;

        if (!Model_CommandOf(model, device, made->resource, ask->commands[i].name, &command))
            return MODEL_REFUSED_NO_COMMAND;

        if (command.targetCount == 0)
            return MODEL_REFUSED_NO_TARGETS;

        refusal = modelCommandParams(model, &command, &ask->commands[i], params);

        if (refusal != MODEL_REFUSED_NONE)
            return refusal;

        Dc_memset(&scope, 0, sizeof(scope));
        scope.command = &command;
        scope.params = params;
        scope.expected = expected;
        scope.expectedCount = expectedCount;

        for (k = 0; k < command.targetCount; k++)
        {
            for (index = 0; index < resource->itemCount &&
                            model->items[resource->firstItem + index].ddf->name != command.targets[k].item; index++)
            {
            }

            if (index == resource->itemCount)
                return MODEL_REFUSED_NO_ITEM;

            item = &model->items[resource->firstItem + index];

            if (!command.hasSend && !modelIsWritable(item))
                return MODEL_REFUSED_NOT_WRITABLE;

            /* a later command's target of the same item takes the earlier's place; this
           request's targets are what its later commands and its send see */
            for (t = 0; t < made->count && made->items[t] != index; t++)
            {
            }

            if (t == MODEL_CHANGE_TARGET_MAX)
                return MODEL_REFUSED_COUNT;

            value = *item;
            status = ModelParse_CommandTarget(model, device, resource, index, &command.targets[k], &scope, &value);

            if (status == DC_ERR_NOT_FOUND)
                return MODEL_REFUSED_NOT_KNOWN;

            if (status != DC_OK)
                return MODEL_REFUSED_INVALID_VALUE;

            if (t == made->count)
                made->count++;

            made->items[t] = index;
            made->targets[t] = value;
            made->heardCounts[t] = item->heardCount;
            made->sequences[t] = 0xffff;
            spec->isBySend[t] = command.hasSend;

            if (k == 0)
                scope.sendItem = index;

            if (index < expectedCount)
                expected[index] = &made->targets[t];
        }

        if (command.hasSend)
        {
            if (made->sendCount == MODEL_CHANGE_SEND_MAX)
                return MODEL_REFUSED_COUNT;

            refusal = modelCommandSend(model, device, resource, &command, &scope, &made->sends[made->sendCount]);

            if (refusal != MODEL_REFUSED_NONE)
                return refusal;

            made->sendCount++;
        }

        /* the longest timeouts of its commands, as of a request's items */
        if (command.hasStateTimeout && command.stateTimeout * 1000u > spec->stateMs)
            spec->stateMs = command.stateTimeout * 1000u;

        if (command.hasChangeTimeout && command.changeTimeout * 1000u > spec->changeMs)
            spec->changeMs = command.changeTimeout * 1000u;
    }

    spec->sendCount = made->sendCount;
    return MODEL_REFUSED_NONE;
}

static uint32_t modelRequestMake(Model *model, uint64_t ieee, uint32_t resourceIndex, const ModelAsk *ask,
                                 uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused)
{
    ModelRequest made;
    ModelChangeSpec spec;
    ModelDevice *device = ModelInner_ByIeee(model, ieee);
    ModelResource *resource;
    const ModelItem *item;
    uint32_t slot = MODEL_REQUEST_MAX;
    uint32_t max = MODEL_CHANGE_TARGET_MAX;
    uint32_t i;
    uint32_t t;

    *refusal = MODEL_REFUSED_NONE;
    *refused = 0;

    if (ask->commands)
        max = MODEL_REQUEST_COMMAND_MAX;

    if (!device || device->resourceCount == 0)
        *refusal = MODEL_REFUSED_NO_DEVICE;
    else if (resourceIndex >= device->resourceCount)
        *refusal = MODEL_REFUSED_NO_RESOURCE;
    else if (ask->count == 0 || ask->count > max)
        *refusal = MODEL_REFUSED_COUNT;

    if (*refusal != MODEL_REFUSED_NONE)
    {
        model->stats.requestsInvalid++;
        return 0;
    }

    resource = &model->resources[device->firstResource + resourceIndex];
    Dc_memset(&made, 0, sizeof(made));
    Dc_memset(&spec, 0, sizeof(spec));
    made.device = ModelInner_IndexOf(model, device);
    made.resource = resourceIndex;

    if (ask->commands)
        *refusal = modelCommandsCheck(model, device, resource, ask, &made, &spec, refused);
    else
        *refusal = modelRequestCheck(model, device, resource, ask->targets, ask->count, &made, refused);

    if (*refusal != MODEL_REFUSED_NONE)
    {
        model->stats.requestsInvalid++;
        return 0;
    }

    /* an open request of the same items in the same order gives way, as legacy's equal state change */
    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id != 0 && modelIsSameRequest(&model->requests[i], &made))
            modelChangeEnd(model, &model->requests[i], MODEL_CHANGE_REPLACED, nowMs);
    }

    for (i = 0; i < MODEL_REQUEST_MAX && slot == MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id == 0)
            slot = i;
    }

    if (slot == MODEL_REQUEST_MAX)
    {
        *refusal = MODEL_REFUSED_FULL;
        model->stats.requestsInvalid++;
        return 0;
    }

    /* the longest of its written targets' timeouts, each its write function's or legacy's */
    for (t = 0; t < made.count; t++)
    {
        item = &model->items[resource->firstItem + made.items[t]];
        spec.isReadable[t] = item->ddf->read.fn == DDF_FN_ZCL_ATTR && item->ddf->read.hasCluster &&
                             item->ddf->read.atCount > 0;

        if (!spec.isBySend[t] && item->ddf->write.stateTimeout * 1000u > spec.stateMs)
            spec.stateMs = item->ddf->write.stateTimeout * 1000u;

        if (!spec.isBySend[t] && item->ddf->write.changeTimeout * 1000u > spec.changeMs)
            spec.changeMs = item->ddf->write.changeTimeout * 1000u;
    }

    model->requestId++;

    if (model->requestId == 0)
        model->requestId++;

    made.id = model->requestId;
    made.madeMs = nowMs;
    spec.targetCount = made.count;
    spec.isVerifyFirst = ask->isVerifyFirst;
    ModelChange_Start(&made.change, &spec, nowMs);
    model->requests[slot] = made;
    model->stats.requestsMade++;
    ModelRequests_Turn(model, device, nowMs);
    return made.id;
}

uint32_t Model_Request(Model *model, uint64_t ieee, uint32_t resource, const ModelTarget *targets, uint32_t count,
                       uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused)
{
    ModelAsk ask;

    Dc_memset(&ask, 0, sizeof(ask));
    ask.targets = targets;
    ask.count = count;
    return modelRequestMake(model, ieee, resource, &ask, nowMs, refusal, refused);
}

uint32_t Model_RequestCommands(Model *model, uint64_t ieee, uint32_t resource, const ModelCommandIn *commands,
                               uint32_t count, uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused)
{
    ModelAsk ask;

    Dc_memset(&ask, 0, sizeof(ask));
    ask.commands = commands;
    ask.count = count;
    return modelRequestMake(model, ieee, resource, &ask, nowMs, refusal, refused);
}

const ModelRequest *Model_RequestOf(const Model *model, uint32_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id == id)
            return &model->requests[i];
    }

    return 0;
}

DcStatus Model_Cancel(Model *model, uint32_t id, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; id != 0 && i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id == id)
        {
            modelChangeEnd(model, &model->requests[i], MODEL_CHANGE_CANCELLED, nowMs);
            return DC_OK;
        }
    }

    return DC_ERR_NOT_FOUND;
}
