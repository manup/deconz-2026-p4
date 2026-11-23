/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "http_store.h"
#include "dc_mem.h"

static uint32_t httpStoreChunks(uint32_t length)
{
    return (length + HTTP_STORE_CHUNK - 1u) / HTTP_STORE_CHUNK;
}

/* The live entry of id, or 0: one let go, or no id at all. */
static HttpStoreEntry *httpStoreEntry(HttpStore *store, uint32_t id)
{
    uint32_t index = (id & 0xffffu);
    HttpStoreEntry *entry;

    if (index == 0 || index > HTTP_STORE_OBJECTS_MAX)
        return 0;

    entry = &store->entries[index - 1u];

    if (entry->readers == 0 || entry->generation != (uint16_t)(id >> 16))
        return 0;

    return entry;
}

/* The top let down to the end of the last live object, and the live ones slid down
   together when any room between them is free; the entries' lock held. */
static void httpStoreGather(HttpStore *store)
{
    uint32_t order[HTTP_STORE_OBJECTS_MAX];
    uint32_t count = 0;
    uint32_t liveChunks = 0;
    uint32_t end = 0;
    uint32_t at = 0;
    HttpStoreEntry *entry;
    uint32_t chunks;
    uint32_t i;
    uint32_t j;

    /* the live entries by their offset, an insertion sort of at most 64 */
    for (i = 0; i < HTTP_STORE_OBJECTS_MAX; i++)
    {
        entry = &store->entries[i];

        if (entry->readers == 0)
            continue;

        chunks = httpStoreChunks(entry->length);
        liveChunks += chunks;

        if (entry->offset + chunks > end)
            end = entry->offset + chunks;

        for (j = count; j > 0 && store->entries[order[j - 1u]].offset > entry->offset; j--)
            order[j] = order[j - 1u];

        order[j] = i;
        count++;
    }

    store->top = end;

    if (liveChunks == end)
        return;

    for (i = 0; i < count; i++)
    {
        entry = &store->entries[order[i]];
        chunks = httpStoreChunks(entry->length);

        if (entry->offset != at)
        {
            Dc_memmove(store->memory + (uint64_t)at * HTTP_STORE_CHUNK,
                       store->memory + (uint64_t)entry->offset * HTTP_STORE_CHUNK, chunks * HTTP_STORE_CHUNK);
            entry->offset = at;
            store->stats.movedChunks += chunks;
        }

        at += chunks;
    }

    store->top = at;
    store->stats.compactions++;
}

void HttpStore_Init(HttpStore *store, uint8_t *memory, uint32_t size)
{
    Dc_memset(store, 0, sizeof(*store));
    (void)U_thread_mutex_init(&store->writer);
    (void)U_thread_mutex_init(&store->lock);
    store->memory = memory;
    store->chunks = size / HTTP_STORE_CHUNK;
}

void HttpStore_Destroy(HttpStore *store)
{
    (void)U_thread_mutex_destroy(&store->lock);
    (void)U_thread_mutex_destroy(&store->writer);
}

uint8_t *HttpStore_Begin(HttpStore *store, uint32_t *cap)
{
    uint8_t *room;

    (void)U_thread_mutex_lock(&store->writer);
    (void)U_thread_mutex_lock(&store->lock);
    httpStoreGather(store);
    store->writing = store->top;
    room = store->memory + (uint64_t)store->top * HTTP_STORE_CHUNK;
    *cap = (store->chunks - store->top) * HTTP_STORE_CHUNK;
    (void)U_thread_mutex_unlock(&store->lock);
    return room;
}

uint32_t HttpStore_Commit(HttpStore *store, uint32_t length, uint16_t readers)
{
    HttpStoreEntry *entry = 0;
    uint32_t id = HTTP_STORE_NONE;
    uint32_t i;

    (void)U_thread_mutex_lock(&store->lock);

    for (i = 0; length > 0 && readers > 0 && i < HTTP_STORE_OBJECTS_MAX; i++)
    {
        if (store->entries[i].readers == 0)
        {
            entry = &store->entries[i];
            break;
        }
    }

    if (length > 0 && (!entry || readers == 0 || httpStoreChunks(length) > store->chunks - store->writing))
    {
        store->stats.refused++;
        entry = 0;
    }

    if (entry)
    {
        entry->offset = store->writing;
        entry->length = length;
        entry->readers = readers;
        id = ((uint32_t)entry->generation << 16) | (i + 1u);
        store->top = store->writing + httpStoreChunks(length);
        store->stats.committed++;
        store->stats.live++;

        if (store->top > store->stats.peakChunks)
            store->stats.peakChunks = store->top;
    }

    (void)U_thread_mutex_unlock(&store->lock);
    (void)U_thread_mutex_unlock(&store->writer);
    return id;
}

uint32_t HttpStore_Length(HttpStore *store, uint32_t id)
{
    HttpStoreEntry *entry;
    uint32_t length = 0;

    (void)U_thread_mutex_lock(&store->lock);
    entry = httpStoreEntry(store, id);

    if (entry)
        length = entry->length;
    else
        store->stats.stale++;

    (void)U_thread_mutex_unlock(&store->lock);
    return length;
}

uint32_t HttpStore_Read(HttpStore *store, uint32_t id, uint32_t offset, uint8_t *out, uint32_t cap)
{
    HttpStoreEntry *entry;
    uint32_t count = 0;

    (void)U_thread_mutex_lock(&store->lock);
    entry = httpStoreEntry(store, id);

    if (!entry)
        store->stats.stale++;
    else if (offset < entry->length)
    {
        count = entry->length - offset;

        if (count > cap)
            count = cap;

        Dc_memcpy(out, store->memory + (uint64_t)entry->offset * HTTP_STORE_CHUNK + offset, count);
    }

    (void)U_thread_mutex_unlock(&store->lock);
    return count;
}

int HttpStore_Retain(HttpStore *store, uint32_t id, uint16_t count)
{
    HttpStoreEntry *entry;
    int isLive = 0;

    (void)U_thread_mutex_lock(&store->lock);
    entry = httpStoreEntry(store, id);

    if (entry && (uint32_t)entry->readers + count <= 0xffffu)
    {
        entry->readers = (uint16_t)(entry->readers + count);
        isLive = 1;
    }
    else if (!entry)
        store->stats.stale++;

    (void)U_thread_mutex_unlock(&store->lock);
    return isLive;
}

void HttpStore_Release(HttpStore *store, uint32_t id)
{
    HttpStoreEntry *entry;

    (void)U_thread_mutex_lock(&store->lock);
    entry = httpStoreEntry(store, id);

    /* freed: its generation moves on, so its id is never taken for the entry's next object */
    if (entry)
    {
        entry->readers--;

        if (entry->readers == 0)
        {
            entry->generation++;
            store->stats.live--;
        }
    }
    else
        store->stats.stale++;

    (void)U_thread_mutex_unlock(&store->lock);
}

void HttpStore_GetStats(HttpStore *store, HttpStoreStats *stats)
{
    (void)U_thread_mutex_lock(&store->lock);
    *stats = store->stats;
    stats->topChunks = store->top;
    (void)U_thread_mutex_unlock(&store->lock);
}
