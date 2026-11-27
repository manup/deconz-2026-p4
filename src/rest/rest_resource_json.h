/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_RESOURCE_JSON_H
#define REST_RESOURCE_JSON_H

/* A legacy REST resource's object, a light's or a sensor's, from its sub-device's items, as
   legacy's lightToMap and sensorToMap write it: the items' paths as its toApi makes them
   (attr/ at the top, cap/ as capabilities, the rest under their prefixes), sorted as a
   QMap orders its keys, written as nested objects; its etag a hash of all but it; its
   changed event. A face (rest_lights.c) adds legacy's own members of its kind and writes
   them. Pure: the model is the caller's, on the thread that owns it. */

#include <stdint.h>
#include "json_write.h"
#include "model.h"

#define REST_RESOURCE_DEPTH_MAX 5       /* a key's parts: cap/color/xy/blue_x is four */
#define REST_RESOURCE_ENTRY_MAX 160     /* a resource's members: its items, the device's, legacy's own */
#define REST_RESOURCE_UNIQUEID_MAX 64   /* a uniqueid's text: a sub-device's, or a client's of a virtual sensor */
#define REST_RESOURCE_ID_TEXT_MAX 6     /* an id's decimal text, 65535 at most */
#define REST_RESOURCE_ETAG_LENGTH 32    /* two FNV-1a hashes in hex */
#define REST_RESOURCE_SCRATCH_MAX 8192  /* a resource's JSON, its etag hashed from it */

/* What a member writes: an item's value, one of the forms every resource has, or, from
   REST_RESOURCE_FACE on, its face's own. */
typedef enum RestResourceKind
{
    REST_RESOURCE_ITEM = 0,
    REST_RESOURCE_UNIQUEID = 1,     /* the sub-device's, the model's */
    REST_RESOURCE_TYPE = 2,         /* its DDF's */
    REST_RESOURCE_ETAG = 3,
    REST_RESOURCE_FACE = 16
} RestResourceKind;

typedef struct RestResourceEntry
{
    DcStr parts[REST_RESOURCE_DEPTH_MAX];
    uint32_t depth;
    uint8_t kind;                   /* RestResourceKind, or its face's */
    const ModelItem *item;
    const ModelItem *second;        /* a face's second item, an XY's y */
} RestResourceEntry;

typedef struct RestResource RestResource;

/* A face's member of a kind of its own, written to out. */
typedef void (*RestResourceMember)(const RestResource *resource, const RestResourceEntry *entry, JsonWrite *out);

/* One resource's members, as legacy's QVariantMap orders them; the core thread's alone. */
struct RestResource
{
    const Model *model;
    const ModelDevice *device;      /* 0 for one of no device: a virtual sensor */
    const ModelResource *resource;  /* its sub-device, 0 for one of no device */
    const ModelItem *items;         /* its own items */
    uint32_t itemCount;
    DcAtom type;
    char uniqueId[REST_RESOURCE_UNIQUEID_MAX];
    uint16_t id;
    uint32_t count;
    RestResourceEntry entries[REST_RESOURCE_ENTRY_MAX];
    RestResourceMember member;      /* its face's */
    void *face;                     /* its face's state, for member */
    int isEtagLeftOut;              /* the pass the etag is hashed from */
    char etag[REST_RESOURCE_ETAG_LENGTH + 1];
    char scratch[REST_RESOURCE_SCRATCH_MAX];
};

/* The device and the index of its sub-device whose legacy id of its kind is id: the device,
   or 0. */
const ModelDevice *RestResource_Find(const Model *model, int isLight, uint16_t id, uint32_t *resource);

/* The decimal text of an id, 1 to 65535, with no leading zero, as legacy's ids are compared
   as text; 0 for any other. */
uint16_t RestResource_Id(DcStr text);

/* resource begun for the sub-device of id: 0 for no such light or sensor. */
int RestResource_Begin(RestResource *resource, const Model *model, int isLight, uint16_t id,
                       RestResourceMember member, void *face);

/* resource begun for the virtual sensor of id (model_virtual.h): 0 for none. */
int RestResource_BeginVirtual(RestResource *resource, const Model *model, uint16_t id, RestResourceMember member,
                              void *face);

/* A member of kind for item, at no path yet; 0 when the resource is full. */
RestResourceEntry *RestResource_Add(RestResource *resource, uint8_t kind, const ModelItem *item);

/* A member at a path of depth literal parts. */
void RestResource_AddAt(RestResource *resource, uint8_t kind, const ModelItem *item, uint32_t depth, const char *a,
                        const char *b, const char *c, const char *d);

/* An item's member at its path as legacy's toApi makes it, named name: 0 when it has fewer
   than two parts or more than a path holds, or, of the device's own (isDevice), when the
   resource has its path already. */
RestResourceEntry *RestResource_AddItem(RestResource *resource, const ModelItem *item, DcStr name, int isDevice);

/* 1 when the resource has an item of name. */
int RestResource_HasItem(const RestResource *resource, const char *name);

/* An item's value as legacy's toVariant writes it: "" for a string never set, null for any
   other never set. */
void RestResource_Value(const ModelItem *item, JsonWrite *out);

/* The members sorted, and the etag hashed from the resource's JSON but it. */
void RestResource_Finish(RestResource *resource);

/* The members of part, as nested objects, the part's own prefix left out (offset): every
   one for no part; under its prefix for state and config; for attr, legacy's attr event,
   an item at the top, its type and uniqueid. */
void RestResource_Write(const RestResource *resource, const char *part, uint32_t offset, JsonWrite *out);

/* The resource's changed event of legacy's stream, r "lights" or "sensors":
   {"e": "changed", "id", "r", part, "t": "event", "uniqueid"}. */
void RestResource_Event(const RestResource *resource, const char *r, const char *part, JsonWrite *out);

/* The resource's added event of legacy's stream, r "lights" or "sensors", the whole object
   under key ("light" or "sensor"): {"e": "added", "id", key, "r", "t": "event", "uniqueid"},
   the keys in a QMap's order. */
void RestResource_Added(const RestResource *resource, const char *r, const char *key, JsonWrite *out);

/* The deleted event of the light or sensor (isLight) of id, r "lights" or "sensors", while
   its sub-device is still there: {"e": "deleted", "id", "r", "t": "event", "uniqueid"}. 0
   for no such one. */
int RestResource_Deleted(const Model *model, int isLight, uint16_t id, const char *r, JsonWrite *out);

/* A list's test of one of its kind, of id: 1 to list it. device 0 for a virtual sensor. */
typedef int (*RestResourceKeep)(const Model *model, const ModelDevice *device, uint16_t id, void *context);
/* A list's writer of one of its kind, by its id. */
typedef int (*RestResourceWriter)(const Model *model, uint16_t id, void *context, JsonWrite *out);

/* Every one of its kind, isLight, that keep takes (every one for no keep), by its id, as a
   QMap orders legacy's keys (10 before 2), each written by write with context; the virtual
   sensors among the sensors. */
void RestResource_List(const Model *model, int isLight, RestResourceKeep keep, RestResourceWriter write,
                       void *context, JsonWrite *out);

#endif /* REST_RESOURCE_JSON_H */
