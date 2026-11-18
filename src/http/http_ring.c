/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "http_ring.h"

void HttpRing_Init(HttpRing *ring, uint8_t *storage, uint32_t size)
{
    ring->octets = storage;
    ring->size = size;
    ring->read = 0;
    ring->write = 0;
    ring->wrapAt = 0;
    ring->isWrapped = 0;
    ring->count = 0;
    ring->used = 0;
}

static void httpRingPutAt(HttpRing *ring, const uint8_t *data, uint32_t length)
{
    uint8_t *at = ring->octets + ring->write;

    at[0] = (uint8_t)(length >> 24);
    at[1] = (uint8_t)(length >> 16);
    at[2] = (uint8_t)(length >> 8);
    at[3] = (uint8_t)length;
    Dc_memcpy(at + HTTP_RING_ENTRY_HEAD, data, length);
    ring->write += HTTP_RING_ENTRY_HEAD + length;
    ring->count++;
    ring->used += HTTP_RING_ENTRY_HEAD + length;
}

DcStatus HttpRing_Put(HttpRing *ring, const uint8_t *data, uint32_t length)
{
    uint32_t need;

    if (length > HttpRing_EntryMax(ring->size))
        return DC_ERR_NO_SPACE;

    need = HTTP_RING_ENTRY_HEAD + length;

    if (ring->count == 0)
    {
        ring->read = 0;
        ring->write = 0;
        ring->isWrapped = 0;
    }

    if (ring->isWrapped)
    {
        if (ring->read - ring->write < need)
            return DC_ERR_NO_SPACE;

        httpRingPutAt(ring, data, length);
        return DC_OK;
    }

    if (ring->size - ring->write >= need)
    {
        httpRingPutAt(ring, data, length);
        return DC_OK;
    }

    /* not before the end: from the beginning, below the oldest */
    if (ring->read < need)
        return DC_ERR_NO_SPACE;

    ring->wrapAt = ring->write;
    ring->isWrapped = 1;
    ring->write = 0;
    httpRingPutAt(ring, data, length);
    return DC_OK;
}

const uint8_t *HttpRing_Peek(const HttpRing *ring, uint32_t *length)
{
    const uint8_t *at;

    *length = 0;

    if (ring->count == 0)
        return 0;

    at = ring->octets + ring->read;
    *length = (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3];
    return at + HTTP_RING_ENTRY_HEAD;
}

void HttpRing_Drop(HttpRing *ring)
{
    uint32_t length;

    if (!HttpRing_Peek(ring, &length))
        return;

    ring->read += HTTP_RING_ENTRY_HEAD + length;
    ring->count--;
    ring->used -= HTTP_RING_ENTRY_HEAD + length;

    /* the entries above write all gone: the oldest is at the beginning */
    if (ring->isWrapped && ring->read == ring->wrapAt)
    {
        ring->read = 0;
        ring->isWrapped = 0;
    }

    if (ring->count == 0)
    {
        ring->read = 0;
        ring->write = 0;
        ring->isWrapped = 0;
    }
}

uint32_t HttpRing_EntryMax(uint32_t size)
{
    if (size < HTTP_RING_ENTRY_HEAD)
        return 0;

    return size - HTTP_RING_ENTRY_HEAD;
}
