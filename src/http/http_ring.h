/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_RING_H
#define HTTP_RING_H

/* A WebSocket client's queue of events that must arrive, in order (http-plan.md §2):
   entries of octets in the caller's storage, oldest first. Pure; the caller's struct.

   An entry is kept whole in one place, its length before it, so it is sent from where
   it lies: one that does not fit before the storage's end starts again at its
   beginning, if the oldest has left room there. One that does not fit is refused, the
   ring unchanged: it is never overwritten. */

#include <stdint.h>
#include "dc_status.h"

#define HTTP_RING_ENTRY_HEAD 4u             /* an entry's length, before its octets */

typedef struct HttpRing
{
    uint8_t *octets;
    uint32_t size;
    uint32_t read;                  /* the oldest entry */
    uint32_t write;                 /* where the next goes */
    uint32_t wrapAt;                /* the end of the entries above write, once write has gone back to 0 */
    int isWrapped;
    uint32_t count;
    uint32_t used;                  /* octets of the entries, their heads among them */
} HttpRing;

void HttpRing_Init(HttpRing *ring, uint8_t *storage, uint32_t size);

/* An entry of length octets, copied: DC_ERR_NO_SPACE when it does not fit now. */
DcStatus HttpRing_Put(HttpRing *ring, const uint8_t *data, uint32_t length);

/* The oldest entry and its length; 0 when there is none. */
const uint8_t *HttpRing_Peek(const HttpRing *ring, uint32_t *length);

/* The oldest entry gone. */
void HttpRing_Drop(HttpRing *ring);

/* The longest entry a ring of size octets can ever take. */
uint32_t HttpRing_EntryMax(uint32_t size);

#endif /* HTTP_RING_H */
