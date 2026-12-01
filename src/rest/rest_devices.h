/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_DEVICES_H
#define REST_DEVICES_H

/* /devices' answers as legacy's rest_devices.cpp writes them, from the model. Pure: the model and the clocks are
   the caller's, on the thread that owns the model. */

#include <stdint.h>
#include "json_parse.h"
#include "json_write.h"
#include "device.h"
#include "rest_route.h"

#define REST_COMMANDS_TEXT_MAX 2048     /* a request's parameters' strings */
#define REST_COMMANDS_TOKENS_MAX 512

/* A POST of commands read: each its name and its parameters, views
   and values into this struct's own text. */
typedef struct RestDevicesCommands
{
    uint32_t count;
    DeviceCommandIn commands[DEVICE_REQUEST_COMMAND_MAX];
    DeviceTarget params[DEVICE_REQUEST_COMMAND_MAX * DDF_COMMAND_PARAM_MAX];
    uint32_t paramCount;
    char text[REST_COMMANDS_TEXT_MAX];
    uint32_t textUsed;
    JsonParseToken tokens[REST_COMMANDS_TOKENS_MAX];
} RestDevicesCommands;

typedef enum RestDevicesKind
{
    REST_DEVICES_NONE = 0,          /* no path of /devices */
    REST_DEVICES_LIST = 1,          /* GET /devices */
    REST_DEVICES_DEVICE = 2,        /* GET, DELETE /devices/<uniqueid> */
    REST_DEVICES_COMMANDS = 3,      /* GET, POST /devices/<uniqueid>/subdevices/<uniqueid>/commands */
    REST_DEVICES_REQUEST = 4,       /* GET, DELETE /devices/requests/<id> */
    REST_DEVICES_REQUESTS = 5,      /* GET /devices/requests: the WebSocket of their handled events */
    REST_DEVICES_NEIGHBORS = 6,     /* GET /devices/<uniqueid>/neighbors, the coordinator's too */
    REST_DEVICES_POSITION = 7,      /* GET, PUT /devices/<uniqueid>/position */
    REST_DEVICES_INTROSPECT = 8,    /* GET /devices/<uniqueid>/introspect */
    REST_DEVICES_ITEM_INTROSPECT = 9 /* GET /devices/<uniqueid>/<item>/introspect, the item's name of any parts */
} RestDevicesKind;

/* What a path under /devices names, as legacy's and this tree's extension have it; views into the path. */
typedef struct RestDevicesRoute
{
    RestDevicesKind kind;
    int isMethodKnown;              /* the path has the request's method */
    DcStr device;                   /* a device's uniqueid */
    DcStr subDevice;                /* a sub-device's */
    DcStr requestId;
    DcStr item;                     /* an introspect's item, "state/buttonevent" */
} RestDevicesRoute;

/* What route, a path of /devices, names for method; *out always written. */
void RestDevices_Route(const RestRoute *route, HttpMethod method, RestDevicesRoute *out);

/* GET /devices: every device's uniqueid. */
void RestDevices_List(const Model *model, JsonWrite *out);

/* GET /devices/<uniqueid> as legacy's getDevice: the device's names at the top, then each
   sub-device's public items of two parts: an attr/ one by its name, any other under its
   prefix as {"lastupdated", "value"}; lastupdated when it was last heard, by the wall
   clock, nowMs the model's clock now and wallMs the wall's. 0 for no such device. */
int RestDevices_Device(const Model *model, const ModelDevice *device, uint32_t nowMs, uint64_t wallMs, JsonWrite *out);

/* The device of a uniqueid's text, a mac; 0 for none. */
const ModelDevice *RestDevices_Find(const Model *model, DcStr uniqueId);

/* GET /devices/<uniqueid>/neighbors, p4's own and a draft for comment: the neighbour table the
   device's last read gave, {"lastread", "neighbors": [{"uniqueid", "nwk", "type",
   "relationship", "rxonwhenidle", "lqi"}]}, lastread null and the list empty before the first
   read. The coordinator's by its uniqueid, which /devices does not list. 0 when uniqueId is
   neither. */
int RestDevices_Neighbors(const Model *model, DcStr uniqueId, JsonWrite *out);

/* The IEEE address of uniqueId's device, or of the coordinator's uniqueid, which /devices does
   not list: what …/position places; 0 for neither. */
uint64_t RestDevices_Placeable(const Model *model, DcStr uniqueId);

/* GET /devices/<uniqueid>/position, p4's own and a draft for comment: the place on the web
   app's map of ieee, a device or the coordinator (RestDevices_Placeable), kept in zll.db's
   device_gui, {"pinned": true, "x", "y"} in the map's units, or {"pinned": false} where the
   map places it itself. */
void RestDevices_Position(const Model *model, uint64_t ieee, JsonWrite *out);

/* A PUT of …/position read: {"x", "y"}, whole numbers within MODEL_KEEP_PIN_MAX, pins
   it there, {"pinned": true} beside them too; {"pinned": false} lets it go. 1 and *out,
   else 0 and *fault: the member at fault, "pinned", "x" or "y"; "" for an object that
   holds none of them; 0 for a body that is no JSON object. */
typedef struct RestDevicesPosition
{
    int isPinned;
    int32_t x;
    int32_t y;
} RestDevicesPosition;

int RestDevices_ParsePosition(DcStr body, RestDevicesPosition *out, const char **fault);

/* The index of device's sub-device whose uniqueid is subDevice; 1 and *index, or 0. */
int RestDevices_SubDevice(const Model *model, const ModelDevice *device, DcStr subDevice, uint32_t *index);

/* GET …/subdevices/<uniqueid>/commands: what the sub-device is offered, by name: each
   its description, where it comes from (generic, ddf, own), its parameters by name with
   their datatype, default and range, and its targets' items. */
void RestDevices_Commands(const Devices *devices, const ModelDevice *device, uint32_t resource, JsonWrite *out);

/* GET /devices/requests/<id>: an open request's id, its state and each target's item,
   value and verdict. */
void RestDevices_Request(const Model *model, const DeviceRequest *request, JsonWrite *out);

/* A request's handled event, for the WebSocket of /devices/requests: {"e": "handled",
   "id", "r": "requests", "result" (finished, failed, refused, cancelled, replaced, gone),
   "t": "event", "targets" as RestDevices_Request's, "uniqueid" its sub-device's}; device
   the request's, 0 to leave out the uniqueid. */
void RestDevices_Handled(const Model *model, const ModelDevice *device, const DeviceRequest *request, JsonWrite *out);

/* A POST's body, a list of {"command": name, "params": {name: value}}, into out:
   DC_ERR_INVALID with *bad the index of the first element that is no such object, or
   ~0 when the body is no list; DC_ERR_NO_SPACE for more than out holds. */
DcStatus RestDevices_ParseCommands(DcStr body, RestDevicesCommands *out, uint32_t *bad);

/* GET /devices/<uniqueid>/<item>/introspect as deCONZ v2's: the item's type and the range of
   deCONZ v2's built-in descriptor, and for state/buttonevent the buttons and values of the first
   sub-device of the device's DDF that lists buttonevents, each button "Button <n>", in a QMap's
   order; 0, a 404, for a sub-device or an item not known, a light's and a sensor deleted alone,
   which deCONZ v2 finds none of. */
int RestDevices_Introspect(const Model *model, const Devices *devices, DcStr uniqueId, DcStr item, JsonWrite *out);

#endif /* REST_DEVICES_H */
