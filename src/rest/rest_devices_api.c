/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "device.h"
#include "dc_mem.h"
#include "model_uid.h"
#include "pl.h"
#include "rest_devices.h"
#include "u_sstream_ex.h"
#include "rest_devices_api.h"

static RestDevicesCommands s_commands;         /* a POST's, read */

/* A request refused whole (DeviceRefusal), as deCONZ v2's errors: the command refused and why. */
static void restRefused(RestAnswer *answer, const RestRoute *route, DeviceRefusal refusal, uint32_t refused)
{
    static const char *const why[] = {
        "", "no such device", "no such sub-device", "an item it has not", "an item that is not writable",
        "a value it does not take", "no command, or more than one request takes", "too many requests open",
        "a command it is not offered", "a parameter it has not, or one missing or out of range",
        "a value it reads is not known yet", "a command with nothing to do", "a command that cannot be sent",
        "a frame the network did not take"
    };
    uint32_t type = REST_ERR_INVALID_VALUE;
    uint16_t status = 400;
    char text[160];
    U_SStream ss;

    if (refusal == DEVICE_REFUSED_NO_COMMAND || refusal == DEVICE_REFUSED_NO_PARAM)
        type = REST_ERR_PARAMETER_NOT_AVAILABLE;
    else if (refusal == DEVICE_REFUSED_COUNT)
        type = REST_ERR_TOO_MANY_ITEMS;
    else if (refusal == DEVICE_REFUSED_FULL)
        type = REST_ERR_BRIDGE_BUSY;

    if (refusal == DEVICE_REFUSED_FULL)
        status = 503;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "command ");
    U_sstream_put_ulonglong(&ss, refused);
    U_sstream_put_str(&ss, ": ");

    if ((uint32_t)refusal < sizeof(why) / sizeof(why[0]))
        U_sstream_put_str(&ss, why[refusal]);

    RestApi_Error(answer, status, type, route->path.address, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* …/subdevices/<uniqueid>/commands: its listing, or a request of the POST's commands */
static void restCommands(const RestCall *call, const RestDevicesRoute *path)
{
    const ApiWriteSink *sink = call->in->sink;
    const Model *model = call->in->state.model;
    const ModelDevice *device = RestDevices_Find(model, path->device);
    RestAnswer *answer = call->answer;
    DeviceRefusal refusal = DEVICE_REFUSED_NONE;
    uint32_t refused = 0;
    uint32_t resource;
    uint32_t id;

    if (!device || !RestDevices_SubDevice(model, device, path->subDevice, &resource))
    {
        RestApi_NotAvailableResource(answer, call->route);
        return;
    }

    if (Http_IsGet(call->method))
    {
        answer->status = 200;
        RestDevices_Commands(call->in->state.devices, device, resource, &answer->json);
        return;
    }

    if (RestDevices_ParseCommands(call->body, &s_commands, &refused) != DC_OK)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, call->route->path.address,
                      DC_STR("body contains invalid JSON: a list of {\"command\", \"params\"} is due"));
        return;
    }

    id = sink->requestCommands(sink->context, device->ieee, resource, s_commands.commands, s_commands.count, &refusal,
                               &refused);

    if (id == 0)
    {
        restRefused(answer, call->route, refusal, refused);
        return;
    }

    RestApi_SuccessId(answer, id);
}

/* …/position: the device's place on the map, or a PUT's, kept */
static void restPosition(const RestCall *call, const RestDevicesRoute *path)
{
    const Model *model = call->in->state.model;
    uint64_t ieee = RestDevices_Placeable(model, path->device);
    RestAnswer *answer = call->answer;
    const char *fault;
    RestDevicesPosition position;
    char address[96];
    char text[64];
    U_SStream ss;

    if (ieee == 0)
    {
        RestApi_NotAvailableResource(answer, call->route);
        return;
    }

    if (Http_IsGet(call->method))
    {
        answer->status = 200;
        RestDevices_Position(model, ieee, &answer->json);
        return;
    }

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_strn(&ss, call->route->path.address.text, call->route->path.address.length);

    if (!RestDevices_ParsePosition(call->body, &position, &fault))
    {
        if (!fault)
        {
            RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, call->route->path.address,
                          DC_STR("body contains invalid JSON"));
        }
        else if (fault[0] == '\0')
        {
            RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, call->route->path.address,
                          DC_STR("missing parameters in body"));
        }
        else
        {
            U_sstream_put_str(&ss, "/");
            U_sstream_put_str(&ss, fault);
            U_sstream_init(&ss, text, sizeof(text));
            U_sstream_put_str(&ss, "invalid value for parameter, ");
            U_sstream_put_str(&ss, fault);
            RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                          DcStr_Make(text, U_sstream_pos(&ss)));
        }

        return;
    }

    if (call->in->sink->pin(call->in->sink->context, ieee, position.isPinned, position.x, position.y) != DC_OK)
    {
        RestApi_Error(answer, 500, REST_ERR_INTERNAL, call->route->path.address, DC_STR("the place was not taken"));
        return;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    RestApi_SuccessBegin(&answer->json, DcStr_Make(address, U_sstream_pos(&ss)));
    RestDevices_Position(model, ieee, &answer->json);
    RestApi_SuccessEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

/* DELETE /devices/<uniqueid>, p4's own: the device asked to leave, deleted and its link key
   forgotten, or one the network alone knows forgotten there; [{"success": {"id": <uniqueid>}}]
   as deCONZ v2 answers its deletes. */
static void restDelete(const RestCall *call, const RestDevicesRoute *path)
{
    RestAnswer *answer = call->answer;
    DcStatus status = DC_ERR_NOT_FOUND;
    uint64_t ieee;

    if (ModelUid_DeviceOf(path->device, &ieee) == DC_OK && ieee != call->in->state.model->coordinator)
        status = call->in->sink->deleteDevice(call->in->sink->context, ieee);

    if (status == DC_ERR_NOT_FOUND)
    {
        RestApi_NotAvailableResource(answer, call->route);
        return;
    }

    if (status != DC_OK)
    {
        RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, call->route->path.address, DC_STR("too many deletes at once"));
        return;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    RestApi_SuccessBegin(&answer->json, DC_STR("id"));
    JsonWrite_String(&answer->json, path->device);
    RestApi_SuccessEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

/* /devices/requests/<id>: an open request's state, or cancelled */
static void restGetRequest(const RestCall *call, const RestDevicesRoute *path)
{
    const DeviceRequest *request = 0;
    RestAnswer *answer = call->answer;
    unsigned long long id;
    U_SStream ss;

    U_sstream_init_read(&ss, path->requestId.text, path->requestId.length);
    id = U_sstream_get_u64(&ss, 10);

    if (ss.status == U_SSTREAM_OK && U_sstream_at_end(&ss) && id > 0 && id <= 0xffffffffu)
        request = Device_RequestOf(call->in->state.devices, (uint32_t)id);

    /* forgotten once handled: an id not open is no resource */
    if (!request)
    {
        RestApi_NotAvailableResource(answer, call->route);
        return;
    }

    if (call->method == HTTP_METHOD_DELETE)
    {
        if (call->in->sink->cancelRequest(call->in->sink->context, (uint32_t)id) != DC_OK)
            RestApi_NotAvailableResource(answer, call->route);
        else
            RestApi_SuccessId(answer, (uint32_t)id);

        return;
    }

    answer->status = 200;
    RestDevices_Request(call->in->state.model, request, &answer->json);
}

RestCallResult RestDevicesApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    RestDevicesRoute path;

    RestDevices_Route(call->route, call->method, &path);

    if (path.kind == REST_DEVICES_NONE)
        return REST_CALL_NO_PATH;

    if (!path.isMethodKnown)
        return REST_CALL_NO_METHOD;

    if (path.kind == REST_DEVICES_LIST)
    {
        answer->status = 200;
        RestDevices_List(call->in->state.model, &answer->json);
    }
    else if (path.kind == REST_DEVICES_DEVICE && call->method == HTTP_METHOD_DELETE)
    {
        restDelete(call, &path);
    }
    else if (path.kind == REST_DEVICES_DEVICE)
    {
        /* deCONZ v2's getDevice: a device not known is a 404 of no body */
        answer->status = 404;
        answer->isEmpty = !RestDevices_Device(call->in->state.model, RestDevices_Find(call->in->state.model, path.device),
                                              (uint32_t)Pl_MonotonicMs(), Pl_WallClockMs(), &answer->json);

        if (!answer->isEmpty)
            answer->status = 200;
    }
    else if (path.kind == REST_DEVICES_NEIGHBORS)
    {
        answer->status = 404;
        answer->isEmpty = !RestDevices_Neighbors(call->in->state.model, path.device, &answer->json);

        if (!answer->isEmpty)
            answer->status = 200;
    }
    else if (path.kind == REST_DEVICES_POSITION)
    {
        restPosition(call, &path);
    }
    else if (path.kind == REST_DEVICES_COMMANDS)
    {
        restCommands(call, &path);
    }
    else if (path.kind == REST_DEVICES_INTROSPECT)
    {
        /* deCONZ v2's: of any device, known or not */
        answer->status = 200;
        JsonWrite_Raw(&answer->json, DC_STR("{\"introspect\": false}"));
    }
    else if (path.kind == REST_DEVICES_ITEM_INTROSPECT)
    {
        /* a sub-device or an item not known: a 404 of no body */
        answer->status = 404;
        answer->isEmpty = !RestDevices_Introspect(call->in->state.model, call->in->state.devices, path.device, path.item,
                                                  &answer->json);

        if (!answer->isEmpty)
            answer->status = 200;
    }
    else if (path.kind == REST_DEVICES_REQUEST)
    {
        restGetRequest(call, &path);
    }
    else
    {
        /* /devices/requests, its WebSocket's path: no list of the open requests */
        RestApi_NotAvailableResource(answer, call->route);
    }

    return REST_CALL_ANSWERED;
}

uint8_t RestDevicesApi_Stream(const RestRoute *route)
{
    RestDevicesRoute path;

    RestDevices_Route(route, HTTP_METHOD_GET, &path);

    if (path.kind != REST_DEVICES_REQUESTS)
        return 0;

    return REST_DEVICES_STREAM_REQUESTS;
}
