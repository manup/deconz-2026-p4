/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_INNER_H
#define MODEL_INNER_H

/* What the model's own files share; no file outside the model layer includes it. */

#include <stdint.h>
#include "dc_status.h"
#include "model.h"

/* model.c */

/* An item's default or static value of its spec, a text one of a number or a Bool read as a
   kept row's text is ("1"); one its type does not take leaves it unset. */
void ModelInner_SetDefault(ModelItem *item, const ModelValue *value);

/* Each sub-device's config/group, kept or its spec's default, allocated; the first's groups
   in *first. A group's name is the device's model. */
void ModelInner_AllocateGroups(Model *model, ModelDevice *device, const ModelResourceSpec *specs,
                               const ModelKeptDevice *kept, ModelGroupList *first);

/* model_device.c */

/* The device's own items, as defined, with their defaults, then set from its fields. */
void ModelInner_MakeDeviceItems(Model *model, ModelDevice *device);

/* model_restore.c */

/* The kept items' values given back: each non-static item of a row set through the setter
   from its text, as heard at the row's time, and not due to be kept. config/group is
   ModelInner_AllocateGroups'. */
void ModelRestore_Items(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs);

#endif /* MODEL_INNER_H */
