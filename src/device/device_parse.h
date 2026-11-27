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

/* A ZCL frame from a device with resources, through each of its items' parse function,
   as legacy deCONZ's parseZclAttribute takes one: zcl:attr and zcl:cmd (legacy parses it
   as zcl:attr), ias:zonestatus, and every scripted function, the vendors' among them
   (docs/internal/ddf-function-scripts.md); the other functions are skipped.

   A zcl:attr item takes a first frame through a stricter gate (its command, or a Read Attributes
   Response or a Report; its manufacturer code; its endpoint resolved) and from then on
   only the cluster, manufacturer code and endpoint are checked, as legacy latches the
   function with setParseFunction. An item with attributes runs its script once for each
   attribute of the frame it names; one without, once for the frame. A scripted function's
   file runs its parse script on the frame first, ZclFrame and Param the function's fields;
   when it finds the item's value it sets Attr, and the item's script runs on that. The
   item's script runs with legacy's host (DeviceJs): Item is the item, Attr the attribute,
   ZclFrame the frame, R.item() an item of the same sub-device or else the item itself,
   SrcEp and ClusterId the frame's. Its result is not used: the work is the setter's. */

#include <stdint.h>
#include "dc_status.h"
#include "js_value.h"
#include "device.h"
#include "net_types.h"

/* 1 when the frame set an item its DDF marks awake: the device is awake, as legacy takes it.
   *stateSet the device's resources whose state/ items it set, a bit each by its index
   among them, the first 32 (a DDF has 12 at most); *isTaken 1 when an item's parse ran on
   it, for its Default Response. */
int DeviceParse_Indication(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs,
                           uint32_t *stateSet, int *isTaken);

/* 1 when a DDF's matchexpr is true of the device, as legacy's DeviceDescriptions::get
   evaluates one: R the device's own resource, its active endpoints, the server clusters
   of its simple descriptors and its own items (attr/otaversion, attr/zonetype when it
   serves IAS Zone or one is kept, ...), no Item; the result true as a QVariant of it is.
   0 when it is false, when it throws, and when the program is 0 (it did not compile). */
int DeviceParse_MatchExpr(Devices *devices, ModelDevice *device, const JsProgram *program);

/* Attr.val of a value of a ZCL type, as legacy's DJS_GetAttributeValue gives it; a
   string in arena. Undefined for a type it gives none of here (the deCONZ library's
   toString of an octet string and of the types it does not list is not known). */
/* A script's value as the model takes it (ModelItem_Set): a bool, a number or a string,
   its octets the value's; 0 for another, which no item takes. */
int DeviceParse_ValueOf(const JsValue *value, ModelValue *out);
/* item = a script's value: refused for one no item takes. */
ModelItemResult DeviceParse_Set(ModelItem *item, const JsValue *value);
/* Item.val, as legacy's DJS_GetItemVal gives a script an item's value: a bool, a number,
   a 64-bit integer as its decimal digits, a string, a time as its text, in arena;
   DC_ERR_INVALID for a Double and the rest, which legacy does not read (a TypeError). */
DcStatus DeviceParse_Get(const ModelItem *item, Arena *arena, JsValue *out);

DcStatus DeviceParse_AttrValue(uint8_t type, const uint8_t *value, uint32_t length, Arena *arena, JsValue *out);

/* A write function's value for target, a copy of an item of resource set to its target:
   the function's eval or script run as legacy's writeZclAttribute runs it, Item the
   copy, R.item() the sub-device's, and its result written as a value of the function's
   dt into out; its length in *length. DC_ERR_INVALID when the function has no program
   or no dt, or the result is no value of dt; the script's own failure else. */
/* A zcl:cmd frame's payload, as legacy's sendZclCommand makes it: none without an eval
   or a script; else its result as text, read as hex as QByteArray::fromHex reads it, Item
   the item (a write's copy at its target), R.item() the sub-device's. DC_ERR_INVALID when
   it has an eval that did not compile, or the payload does not fit cap; the script's own
   failure else. */
DcStatus DeviceParse_CommandText(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                 const DdfFunction *fn, uint8_t *out, uint32_t cap, uint32_t *length);
/* A scripted function's payloads (docs/internal/ddf-function-scripts.md §2). A write's: the
   item's own eval or script on Item, the copy at its target, as legacy's write functions run
   it; then its function file's write script, Param the function's fields, value that result
   and sequence the frame's ZCL sequence number, its result read as hex. A read's: its file's
   read script, Param the same but for value, else none. DC_ERR_INVALID when a script gives
   no payload or one too long for cap; the script's own failure else. */
DcStatus DeviceParse_ScriptedWrite(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *target,
                                   const DdfFunction *fn, const DdfFunction *frame, uint8_t sequence, uint8_t *out,
                                   uint32_t cap, uint32_t *length);
DcStatus DeviceParse_ScriptedRead(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                  const DdfFunction *fn, const DdfFunction *frame, uint8_t sequence, uint8_t *out,
                                  uint32_t cap, uint32_t *length);
DcStatus DeviceParse_WriteValue(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *target,
                               const DdfFunction *fn, uint8_t *out, uint32_t cap, uint32_t *length);

/* What a command's expressions see (docs/internal/ddf-commands.md §4): its parameters,
   and each item of the sub-device as it is to be, an open request's target for it where
   one is, this request's where it has computed one; its send's Item is its first
   target, the state change's copy at its value. A run that reads an item
   neither heard in this run, nor static, nor the target of an open request is refused:
   its value is not known. */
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

/* The command's send's payload into out: its eval's result, else its static payload, as
   legacy's QByteArray::fromHex reads hex, other characters skipped; none, length 0.
   DC_ERR_NO_SPACE for more than cap octets; errors as DeviceParse_CommandTarget's. */
DcStatus DeviceParse_CommandPayload(Devices *devices, ModelDevice *device, ModelResource *resource,
                                   DeviceCommandScope *scope, uint8_t *out, uint32_t cap, uint32_t *length);

#endif /* DEVICE_PARSE_H */
