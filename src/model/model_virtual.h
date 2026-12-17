/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_VIRTUAL_H
#define MODEL_VIRTUAL_H

/* Virtual sensors: sensors of no device, the CLIP sensors a client makes and the gateway's
   Daylight sensor. Each of a type of the virtual resource files, its items made from the
   type's specs, its id one of /sensors/<id>. Pure; the caller's struct. */

#include <stdint.h>
#include "dc_sizes.h"
#include "dc_str.h"
#include "model_item.h"

#define MODEL_VIRTUAL_MAX DC_SIZES_VIRTUAL_SENSORS
#define MODEL_VIRTUAL_TYPE_MAX 24           /* their types */
#define MODEL_VIRTUAL_ITEM_MAX 16           /* a type's items, the optional ones too */
#define MODEL_VIRTUAL_TEXT_MAX 32           /* a name, a model id, a manufacturer, a software version */
#define MODEL_VIRTUAL_UNIQUEID_MAX 63       /* a client's uniqueid */

/* A type: its items as specs, which of them are made only when given. */
typedef struct ModelVirtualSpec
{
    DcAtom type;
    DcAtom modelId;                         /* a sensor made of the type alone: its resource file's; 0: none */
    DcAtom manufacturer;
    DcAtom swVersion;
    uint32_t itemCount;
    ModelItemSpec items[MODEL_VIRTUAL_ITEM_MAX];
    uint8_t isOptional[MODEL_VIRTUAL_ITEM_MAX];
} ModelVirtualSpec;

/* A virtual sensor: its id, type, names and items. */
typedef struct ModelVirtual
{
    uint8_t isUsed;
    uint16_t id;
    DcAtom type;
    uint8_t uniqueId[DC_TEXT_SIZE(MODEL_VIRTUAL_UNIQUEID_MAX)];
    uint8_t name[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t modelId[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t manufacturer[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t swVersion[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint32_t itemCount;
    ModelItem items[MODEL_VIRTUAL_ITEM_MAX];
    uint8_t isSaveDue;                      /* changed since kept: its row to be written */
} ModelVirtual;

typedef struct ModelVirtuals
{
    uint32_t specCount;
    ModelVirtualSpec specs[MODEL_VIRTUAL_TYPE_MAX];
    ModelVirtual entries[MODEL_VIRTUAL_MAX];
    uint32_t dropped;                       /* one that did not fit, or of a type not known */
} ModelVirtuals;

/* A type defined, one of the same type replaced; 0 when full. */
int ModelVirtuals_Define(ModelVirtuals *virtuals, const ModelVirtualSpec *spec);

/* The type of name; 0 for none. */
const ModelVirtualSpec *ModelVirtuals_Spec(const ModelVirtuals *virtuals, DcAtom type);

/* A virtual sensor of type at id made, its items the type's but the optional ones, each at its
   default; 0 when none fits, the type is not known, or id is taken. */
ModelVirtual *ModelVirtuals_Add(ModelVirtuals *virtuals, DcAtom type, uint16_t id);

/* The sensor's item of name among those it has; 0 for none. */
const ModelItem *ModelVirtuals_ItemOf(const ModelVirtual *virtual, DcAtom name);

/* The sensor's item of name, an optional one of its type made when isMade; 0 for none. */
ModelItem *ModelVirtuals_Item(ModelVirtuals *virtuals, ModelVirtual *virtual, DcAtom name, int isMade);

/* The virtual sensor of id, or of uniqueid in either case; 0 for none. */
ModelVirtual *ModelVirtuals_ById(ModelVirtuals *virtuals, uint16_t id);
ModelVirtual *ModelVirtuals_ByType(ModelVirtuals *virtuals, DcAtom type);
int ModelVirtuals_HasType(const ModelVirtuals *virtuals, DcAtom type);
int ModelVirtuals_SetName(ModelVirtuals *virtuals, uint16_t id, DcStr name);
ModelVirtual *ModelVirtuals_NextSaveDue(ModelVirtuals *virtuals);
void ModelVirtuals_Saved(ModelVirtual *virtual);
const ModelVirtual *ModelVirtuals_ByIdConst(const ModelVirtuals *virtuals, uint16_t id);
const ModelVirtual *ModelVirtuals_ByUniqueId(const ModelVirtuals *virtuals, DcStr uniqueId);

/* The virtual sensor of id removed. */
void ModelVirtuals_Remove(ModelVirtuals *virtuals, uint16_t id);

#endif /* MODEL_VIRTUAL_H */
