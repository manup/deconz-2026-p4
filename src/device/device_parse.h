/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEVICE_PARSE_H
#define DEVICE_PARSE_H

/* The DDF scripts' host for a device: a ZCL frame from a device with resources through each
   of its items' parse function (zcl:attr and zcl:cmd alike, ias:zonestatus, every scripted
   function; the others skipped), a matchexpr, a write's value, and a command's targets and
   payload. What a run makes lives in Devices.scratch, rewound after it. */

#include <stdint.h>
#include "dc_status.h"
#include "js_value.h"
#include "device.h"
#include "zigbee_types.h"

/* 1 when the frame set an item its DDF marks awake: the device is awake. *stateSet the
   device's resources whose state/ items it set, a bit each by its index among them, the
   first 32; *isTaken 1 when an item's parse ran on it, for its Default Response. */
int DeviceParse_Indication(Devices *devices, ModelDevice *device, const ZigbeeApsDataIndication *indication, uint32_t nowMs,
                           uint32_t *stateSet, int *isTaken);

/* 1 when a DDF's matchexpr is true of the device: R the device's own resource, its active
   endpoints, the server clusters of its simple descriptors and its own items
   (attr/otaversion, attr/zonetype when it serves IAS Zone or one is kept, ...), no Item.
   0 when it is false, when it throws, and when the program is 0 (it did not compile). */
int DeviceParse_MatchExpr(Devices *devices, ModelDevice *device, const JsProgram *program);

/* A script's value as the model takes it (ModelItem_Set): a bool, a number or a string,
   its octets the value's; 0 for another, which no item takes. */
int DeviceParse_ValueOf(const JsValue *value, ModelValue *out);
/* item = a script's value: refused for one no item takes. */
ModelItemResult DeviceParse_Set(ModelItem *item, const JsValue *value);
/* Item.val: a bool, a number, a 64-bit integer as its decimal digits, a string, a time as
   its text, in arena; DC_ERR_INVALID for a Double and the rest. */
DcStatus DeviceParse_Get(const ModelItem *item, Arena *arena, JsValue *out);

/* Attr.val of a value of a ZCL type; a string in arena. Undefined for any other type. */
DcStatus DeviceParse_AttrValue(uint8_t type, const uint8_t *value, uint32_t length, Arena *arena, JsValue *out);

/* A zcl:cmd frame's payload: none without an eval or a script; else its result as text,
   read as hex, Item the item (a write's copy at its target), R.item() the sub-device's.
   DC_ERR_INVALID when it has an eval that did not compile, or the payload does not fit cap;
   the script's own failure else. */
DcStatus DeviceParse_CommandText(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                 const DdfFunction *fn, uint8_t *out, uint32_t cap, uint32_t *length);
/* A scripted function's payloads. A write's: the item's own eval or script on Item, the copy
   at its target; then its function file's write script, Param the function's fields, value
   that result and sequence the frame's ZCL sequence number, its result read as hex. A
   read's: its file's read script, Param the same but for value, else none. DC_ERR_INVALID
   when a script gives no payload or one too long for cap; the script's own failure else. */
DcStatus DeviceParse_ScriptedWrite(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *target,
                                   const DdfFunction *fn, const DdfFunction *frame, uint8_t sequence, uint8_t *out,
                                   uint32_t cap, uint32_t *length);
DcStatus DeviceParse_ScriptedRead(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                  const DdfFunction *fn, const DdfFunction *frame, uint8_t sequence, uint8_t *out,
                                  uint32_t cap, uint32_t *length);
/* A write function's value for target, a copy of an item of resource set to its target:
   the function's eval or script run, Item the copy, R.item() the sub-device's, and its
   result written as a value of the function's dt into out; its length in *length.
   DC_ERR_INVALID when the function has no program or no dt, or the result is no value of
   dt; the script's own failure else. */
DcStatus DeviceParse_WriteValue(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *target,
                               const DdfFunction *fn, uint8_t *out, uint32_t cap, uint32_t *length);

/* What a command's expressions see: its parameters, and each item of the sub-device as it
   is to be, an open request's target for it where one is, this request's where it has
   computed one; its send's Item is its first target, the state change's copy at its value.
   A run that reads an item neither heard in this run, nor static, nor the target of an open
   request is refused: its value is not known. */
typedef struct DeviceCommandScope
{
    const DdfCommand *command;
    const JsValue *params;          /* each of command->params' values, in its order */
    ModelItem *const *expected;     /* by the item's index in the sub-device, its target; 0: none */
    uint32_t expectedCount;
    uint32_t sendItem;              /* the send's Item: its first target, by its index in the sub-device */
    int isUnknownRead;              /* set by a run that read an item whose value is not known */
} DeviceCommandScope;

/* A target's value: its expression run, Item the target's item as it is to be, and the
   result set on out, a copy of the item. DC_ERR_NOT_FOUND when it read a value not known
   (scope->isUnknownRead), DC_ERR_INVALID when the item does not take the result, the
   script's own failure else. */
DcStatus DeviceParse_CommandTarget(Devices *devices, ModelDevice *device, ModelResource *resource, uint32_t itemIndex,
                                  const DdfTarget *target, DeviceCommandScope *scope, ModelItem *out);

/* The command's send's payload into out: its eval's result, else its static payload, read
   as hex, other characters skipped; none, length 0.
   DC_ERR_NO_SPACE for more than cap octets; errors as DeviceParse_CommandTarget's. */
DcStatus DeviceParse_CommandPayload(Devices *devices, ModelDevice *device, ModelResource *resource,
                                   DeviceCommandScope *scope, uint8_t *out, uint32_t cap, uint32_t *length);

#endif /* DEVICE_PARSE_H */
