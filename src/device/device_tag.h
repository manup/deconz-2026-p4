/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEVICE_TAG_H
#define DEVICE_TAG_H

/* The tag of a request the model sends, which its confirm carries back, so the confirm
   finds its device and its machine at once:
   - a machine's: the device's slot (its index + 1) in the top 16 bits, the machine that
     asked in bits 6 to 8, the low 6 bits of its step below them, so a confirm of an
     older step is told apart;
   - an answer to a device, for which no machine waits: DEVICE_TAG_ANSWER in the top 16
     bits and the device's index in the low 16.
   Pure. */

#include <stdint.h>

#define DEVICE_TAG_STEP_MASK 0x3fu
#define DEVICE_TAG_ANSWER 0xffffu            /* the slot field of an answer */
#define DEVICE_TAG_DEVICE_MAX 0xfffeu        /* the slots below the answer's */

typedef enum DeviceTagKind
{
    DEVICE_TAG_INTERVIEW = 0,
    DEVICE_TAG_BIND = 1,
    DEVICE_TAG_READ = 2,
    DEVICE_TAG_CHANGE = 3,                   /* a request's state change: its writes and its reads */
    DEVICE_TAG_NEIGHBORS = 4                 /* the round of neighbour tables, Mgmt_Lqi_req */
} DeviceTagKind;

typedef struct DeviceTagParts
{
    uint32_t slot;                          /* the device's index + 1; 0 for none */
    DeviceTagKind kind;
    uint32_t step;                          /* its low 6 bits */
    int isAnswer;
} DeviceTagParts;

/* A machine's request of the device at index, at step. */
uint32_t DeviceTag_Make(uint32_t index, DeviceTagKind kind, uint32_t step);

/* An answer to the device at index. */
uint32_t DeviceTag_Answer(uint32_t index);

void DeviceTag_Read(uint32_t tag, DeviceTagParts *out);

/* 1 when tag is of the step's request. */
int DeviceTag_IsStep(uint32_t tag, uint32_t step);

#endif /* DEVICE_TAG_H */
