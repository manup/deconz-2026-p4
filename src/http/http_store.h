/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HTTP_STORE_H
#define HTTP_STORE_H

/* The objects HTTP sends, answers and WebSocket events, of any length, in one store of
   the caller's memory (http-plan.md §9): written by a handler on its thread, read and
   let go by the http actor on its own. An object is reached by its id, never by a
   pointer, so the store may move it: the reader copies it out in pieces, as its socket
   takes them.

   An object is chunks of HTTP_STORE_CHUNK octets, one after the other from the store's
   start. A writer is given all the room above the last object (HttpStore_Begin), writes
   what it has, however long, and keeps what it wrote (HttpStore_Commit): its id. Room
   given back below that is taken again when a writer begins: the objects freed at the
   top are let go, and when any below them are freed too, the live ones slide down
   together, the order kept, their ids the same.

   An object has readers, each letting it go once (HttpStore_Release); it is free when
   the last has. An id carries the generation of its entry, so one let go is never taken
   for an object that came later.

   Two locks: writers one at a time, from Begin to Commit, which is never held while a
   reader reads; and a short one over the entries, taken by every call, so a reader
   copying a piece never sees an object move under it. A reader never writes, so the
   order of the two is always writer then entries. */

#include <stdint.h>
#include "u_threads.h"

#define HTTP_STORE_CHUNK 64u
#define HTTP_STORE_OBJECTS_MAX 64u          /* answers in flight and events not yet sent */
#define HTTP_STORE_NONE 0u                  /* no object's id */

typedef struct HttpStoreEntry
{
    uint32_t offset;                /* in chunks */
    uint32_t length;                /* in octets */
    uint16_t generation;
    uint16_t readers;               /* 0: free */
} HttpStoreEntry;

typedef struct HttpStoreStats
{
    uint32_t committed;
    uint32_t refused;               /* a commit that found no entry free, or longer than its room */
    uint32_t stale;                 /* calls with an id let go already */
    uint32_t compactions;           /* live objects slid down */
    uint32_t movedChunks;
    uint32_t live;                  /* objects now */
    uint32_t peakChunks;            /* the top's highest */
    uint32_t topChunks;             /* the top now: the room in use, freed objects below it among it */
} HttpStoreStats;

typedef struct HttpStore
{
    U_Mutex writer;
    U_Mutex lock;
    uint8_t *memory;
    uint32_t chunks;                /* the memory's */
    uint32_t top;                   /* in chunks: above the last object; only Begin lowers it */
    uint32_t writing;               /* in chunks: the open write's start, while a writer holds the store */
    HttpStoreEntry entries[HTTP_STORE_OBJECTS_MAX];
    HttpStoreStats stats;
} HttpStore;

/* An empty store over size octets of the caller's memory, which outlives it; a part
   past the last whole chunk is not used. */
void HttpStore_Init(HttpStore *store, uint8_t *memory, uint32_t size);
void HttpStore_Destroy(HttpStore *store);

/* The room a writer may write into, all of it above the last object, its length in
   *cap; the store is the writer's until it commits, which it must, a length of 0 when it
   keeps nothing. */
uint8_t *HttpStore_Begin(HttpStore *store, uint32_t *cap);

/* The length octets written kept as an object of readers readers: its id. HTTP_STORE_NONE
   for a length of 0, nothing kept, and for one the store refused: more than the room
   given, or no entry free. The store is the next writer's then. */
uint32_t HttpStore_Commit(HttpStore *store, uint32_t length, uint16_t readers);

/* Its length; 0 for an id let go. */
uint32_t HttpStore_Length(HttpStore *store, uint32_t id);

/* Up to cap octets of the object from offset into out: their count; 0 at its end, or
   for an id let go. */
uint32_t HttpStore_Read(HttpStore *store, uint32_t id, uint32_t offset, uint8_t *out, uint32_t cap);

/* count readers more; 0 when the id was let go. */
int HttpStore_Retain(HttpStore *store, uint32_t id, uint16_t count);

/* One reader done: the object is free when it was the last. */
void HttpStore_Release(HttpStore *store, uint32_t id);

void HttpStore_GetStats(HttpStore *store, HttpStoreStats *stats);

#endif /* HTTP_STORE_H */
