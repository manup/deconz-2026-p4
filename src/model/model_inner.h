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

/* What the model's own files share, and no file of src/ outside the model layer includes
   (the source audit fails on one): the model is one module, model.h its face, in several
   files, each of one concern:
   - model.c: the tables, devices, resources and their items, and the names;
   - model_restore.c: the items and groups kept in zll.db given back, and what is due to
     be kept chosen (keep-parity.md).
   Each part's functions carry its file's name (ModelRestore_), the table's ModelInner_. */

#include <stdint.h>
#include "dc_status.h"
#include "model.h"

/* model.c */

/* Each sub-device's config/group, kept or its default (its spec's), allocated as legacy's
   DEV_AllocateGroup does; the first's groups in *first. */
void ModelInner_AllocateGroups(Model *model, ModelDevice *device, const ModelResourceSpec *specs,
                               const ModelKeptDevice *kept, ModelGroupList *first);

/* model_restore.c */

/* The kept items' values given back, as legacy's DEV_InitDeviceDescriptionItem gives
   them, each as heard at its row's time. */
void ModelRestore_Items(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs);

#endif /* MODEL_INNER_H */
