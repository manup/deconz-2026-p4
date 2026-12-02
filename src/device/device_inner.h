/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEVICE_INNER_H
#define DEVICE_INNER_H

/* What the device layer's files share, and no file of src/ outside the layer includes
   (the source audit fails on one): one module, device.h its face, a file a concern:
   - device.c: the network's events taken, each frame and confirm given to its concern,
     the turn and its deadline, the nodes learnt;
   - device_interview.c: a device asked what it is, or given back as zll.db kept it;
   - device_match.c: its DDF chosen, and chosen again when its OTA version changes;
   - device_bind.c: its bindings and reporting, in rounds;
   - device_read.c: its items read, as legacy's device tick polls them;
   - device_request.c: requests, their state changes and commands;
   - device_parse.c: its frames through its items' DDF functions (device_parse.h);
   - device_tag.c: the tag a request carries back in its confirm (device_tag.h);
   - device_stamp.c: its time items stamped, each on the event its item file names;
   - device_sensor.c: what deCONZ v2 does to a sensor's items by their names, apart from any
     DDF: a presence or a vibration back to false after config/duration, an offset applied at once.
   A function one file gives the others carries that file's name (DeviceBind_Start), the
   main file's Device_. */

#include <stdint.h>
#include "dc_status.h"
#include "device.h"

/* device.c */

/* Each device's own items set from its fields (Model_SyncDevice), at the end of each of
   the layer's entry points that may change them, so that what reads the model between
   them, REST among them, finds them current. */
void Device_SyncAll(Devices *devices);
/* The item of the device's sub-device set to value as the device set it: heard at nowMs, to be
   kept, and told; MODEL_ITEM_REFUSED for a value the item does not take, or a reference. */
ModelItemResult Device_SetHeard(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                const ModelValue *value, uint32_t nowMs);
/* Time passed deadline at nowMs, across the wrap of a 32-bit millisecond clock. */
int Device_IsDue(uint32_t deadlineMs, uint32_t nowMs);
DcStatus Device_Send(Devices *devices, const NetDataRequest *request);
/* A node known though the table holds no device of it; one that finds no room ends the removal of bindings to unknown nodes. */
void Device_Learn(Devices *devices, uint64_t ieee);
/* The table's records to a device the network does not know, while every node is known. */
uint8_t Device_UnknownMask(Devices *devices, const ZdpCodecBindTable *table);
/* A device's resources and items out of the pools, the later ones moved down. */
void Device_ReleaseResources(Devices *devices, ModelDevice *device);
/* A zcl:cmd frame's control, as legacy's ZCL_SendCommand sets it: a cluster command, client
   to server, no Default Response, manufacturer specific when the function names a code;
   the function's fc in its place when it has one. */
uint8_t Device_CommandControl(const DdfFunction *fn);
/* What reads or writes for fn: its function file's frame for a scripted function, fn itself
   else; 0 when the file has none. */
const DdfFunction *Device_FrameFunction(const Devices *devices, const DdfFunction *fn, int isWrite);

/* device_interview.c */

void DeviceInterview_Handle(Devices *devices, ModelDevice *device, const InterviewEvent *event);
/* An interview for device, now or once fewer run at once; none for one answered in full. */
void DeviceInterview_Start(Devices *devices, ModelDevice *device, uint32_t nowMs);
void DeviceInterview_StartWaiting(Devices *devices, uint32_t nowMs);
int Model_ServesBasic(const ZdpSimpleDesc *desc);
/* A device profile answer to the current step; 0 when it is not that answer. */
int DeviceInterview_ReadZdp(Devices *devices, ModelDevice *device, const NetDataIndication *indication, InterviewEvent *event);
/* The Read Attributes Response of the Basic step; 0 when it is not that answer. */
int DeviceInterview_ReadBasic(Devices *devices, ModelDevice *device, const NetDataIndication *indication,
                          InterviewEvent *event);

/* device_match.c */

/* The DDFs asked for the device's manufacturer and model, when it named both, each
   matchexpr evaluated against the device as it is now. */
void DeviceMatch_Match(Devices *devices, ModelDevice *device);
/* What the interview reads before the match: the
   device's own zone type, when a matchexpr of a DDF of its manufacturer and model names
   it, where it serves IAS Zone. Its OTA version is not read: it comes with its Query Next
   Image Request (DeviceMatch_OtaFrame). */
void DeviceMatch_Reads(Devices *devices, ModelDevice *device);
/* The answer to a read before the match: the attribute's value, or a refusal, which is
   an answer too and leaves the item as it was. */
int DeviceMatch_ReadItem(Devices *devices, ModelDevice *device, const NetDataIndication *indication,
                              InterviewEvent *event);
/* The device's OTA version from the frames that carry it, as legacy's de_otau takes it: a
   Query Next Image Request, which is answered, or a Read Attributes Response of its current
   file version; a version of 0 is none. 1 when the frame was one of them. zcl_server
   answers the request. */
int DeviceMatch_OtaFrame(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs);

/* device_bind.c */

/* A deadline of the device's round, or it was heard: due rounds start while fewer run at once. */
void DeviceBind_Tell(Devices *devices, ModelDevice *device, BindRoundEventType type, uint32_t nowMs);
/* A first round for a device with resources, once the coordinator is known. */
void DeviceBind_Start(Devices *devices, ModelDevice *device, uint32_t nowMs);
/* An answer to the round's request; 0 when it is none. */
int DeviceBind_Answer(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs);
void DeviceBind_Confirm(Devices *devices, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs);

/* device_read.c */

void DeviceRead_Handle(Devices *devices, ModelDevice *device, const ItemReadEvent *event);
/* A response to the read waited for: of its cluster and sequence number, a Read
   Attributes Response or a Default Response. Its value was set by the item's parse. */
void DeviceRead_Answer(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs);
void DeviceRead_Confirm(Devices *devices, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs);
/* Heard: reachable again, and when the frame says it is awake, its items due read now,
   as legacy's poll states take REventAwake. */
void DeviceRead_Heard(Devices *devices, ModelDevice *device, int isAwake, uint32_t nowMs);
/* The device tick: a device each DEVICE_READ_TICK_MS, round robin, one whose receiver is
   on and that is reachable, as legacy's DT_PollNextIdleDevice visits them; a sleeper is
   visited when it is awake. */
void DeviceRead_Tick(Devices *devices, uint32_t nowMs);

/* device_stamp.c */

/* Each time item of the resource, or of every resource of the device, whose file names
   stamp, set to the wall clock. */
void DeviceStamp_Resource(Devices *devices, ModelResource *resource, ModelItemStamp stamp, uint32_t nowMs);
void DeviceStamp_Device(Devices *devices, ModelDevice *device, ModelItemStamp stamp, uint32_t nowMs);

/* device_sensor.c */

/* An item set from the device: a presence or a vibration set true is armed once the frame's
   items are all set (DeviceSensor_Arm), as deCONZ v2 arms it on the item's event, a script
   setting config/duration after it in the same frame. */
void DeviceSensor_HeardTrue(Devices *devices, const ModelItem *item);
/* The device's presences and vibrations set true since, each to be set back to false
   config/duration seconds after it was set, when that is above 0. */
void DeviceSensor_Arm(Devices *devices, ModelDevice *device);
/* The same of those given back true from zll.db, from nowMs, whatever their row's time. */
void DeviceSensor_Restored(Devices *devices, ModelDevice *device, uint32_t nowMs);
/* Each one due at nowMs set back to false as a report of false would set it, its sub-device's
   state/lastupdated stamped. */
void DeviceSensor_Turn(Devices *devices, uint32_t nowMs);
/* 1 while one is armed, the earliest in *atMs. */
int DeviceSensor_Deadline(const Devices *devices, uint32_t nowMs, uint32_t *atMs);
/* An item of the sub-device a client set (Device_SetItem): a config/offset changed moves its
   state/temperature and state/humidity by as much at once, as deCONZ v2's REST does, the
   humidity held within its range; a ZHAThermostat's moves nothing. */
void DeviceSensor_ClientSet(Devices *devices, ModelDevice *device, ModelResource *resource, const ModelItem *item,
                            int64_t previous);

/* The neighbour tables' round (device_neighbors.c). */
void DeviceNeighbors_Start(Devices *devices, uint32_t nowMs);
void DeviceNeighbors_Stop(Devices *devices);
void DeviceNeighbors_Tick(Devices *devices, uint32_t nowMs);
int DeviceNeighbors_Deadline(const Devices *devices, uint32_t *atMs);
/* 1 when indication is a Mgmt_Lqi_rsp, taken by the round or dropped as stale. */
int DeviceNeighbors_Answer(Devices *devices, const NetDataIndication *indication, uint32_t nowMs);
void DeviceNeighbors_Confirm(Devices *devices, const NetDataConfirm *confirm, uint32_t step, uint32_t nowMs);

void DeviceRequest_Event(Devices *devices, DeviceRequest *request, StateChangeEventType type, uint32_t nowMs);
/* The device's oldest request that wants to send, sent, when the device may be sent to. */
void DeviceRequest_Turn(Devices *devices, ModelDevice *device, uint32_t nowMs);
void DeviceRequest_Tick(Devices *devices, uint32_t nowMs);
void DeviceRequest_Confirm(Devices *devices, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs);
/* The device's items set from it since a request looked last: each a verdict on its target. */
void DeviceRequest_Heard(Devices *devices, ModelDevice *device, uint32_t nowMs);
/* A Write Attributes Response, or a Default Response to a Write Attributes, of a
   target's cluster and its last write's sequence number: the device's status for it. */
void DeviceRequest_Answer(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs);
/* Every open request of the device ended with result. */
void DeviceRequest_EndAll(Devices *devices, ModelDevice *device, StateChangeResult result, uint32_t nowMs);

#endif /* DEVICE_INNER_H */
