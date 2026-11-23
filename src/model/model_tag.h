/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_TAG_H
#define MODEL_TAG_H

/* The tag of a request the model sends, which its confirm carries back, so the confirm
   finds its device and its machine at once:
   - a machine's: the device's slot (its index + 1) in the top 7 bits, the machine that
     asked in the next 2, the low 7 bits of its step in the rest, so a confirm of an
     older step is told apart;
   - an answer to a device, for which no machine waits: MODEL_TAG_ANSWER in the top 7
     bits and the device's index in the low 7.
   Pure. */

#include <stdint.h>

#define MODEL_TAG_STEP_MASK 0x7fu
#define MODEL_TAG_ANSWER 0x7fu              /* the slot field of an answer */
#define MODEL_TAG_DEVICE_MAX 126u           /* the slots below the answer's */

typedef enum ModelTagKind
{
    MODEL_TAG_INTERVIEW = 0,
    MODEL_TAG_BIND = 1,
    MODEL_TAG_READ = 2,
    MODEL_TAG_CHANGE = 3                    /* a request's state change: its writes and its reads */
} ModelTagKind;

typedef struct ModelTagParts
{
    uint32_t slot;                          /* the device's index + 1; 0 for none */
    ModelTagKind kind;
    uint32_t step;                          /* its low 7 bits */
    int isAnswer;
} ModelTagParts;

/* A machine's request of the device at index, at step. */
uint16_t ModelTag_Make(uint32_t index, ModelTagKind kind, uint32_t step);

/* An answer to the device at index. */
uint16_t ModelTag_Answer(uint32_t index);

void ModelTag_Read(uint16_t tag, ModelTagParts *out);

/* 1 when tag is of the step's request. */
int ModelTag_IsStep(uint16_t tag, uint32_t step);

#endif /* MODEL_TAG_H */
