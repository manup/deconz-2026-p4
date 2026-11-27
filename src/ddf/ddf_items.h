/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_ITEMS_H
#define DDF_ITEMS_H

/* The generic items of this tree (devices/generic/items/, docs/internal/item-definitions.md),
   p4's own copy of legacy's, built into the program by cmake/embed_files.cmake as the
   generic commands are. */

#include <stdint.h>
#include "arena.h"
#include "ddf_compile.h"
#include "http_files.h"

const HttpFiles *DdfItemFiles(void);
/* The generic resources (devices/generic/resources/): the device's own, device.json, and the
   virtual sensors' types. */
const HttpFiles *DdfResourceFiles(void);

/* Every built-in item into generic, before a user's of the same id takes its place
   (DdfScan_Directory), then the device's own resource of them (DdfItems_LoadDevice); how
   many items were taken, a refusal's reason, an item's or the resource's, in *refusal. */
uint32_t DdfItems_Load(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                       const char **refusal);

/* Every built-in virtual sensor's type into generic, the resource files but device.json, once
   the items are (DdfItems_Load); the first refusal's reason in *refusal. */
DcStatus DdfItems_LoadVirtual(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                              const char **refusal);

/* The built-in device's own resource into generic, once its items are (DdfItems_Load);
   a refusal's reason in *refusal. */
DcStatus DdfItems_LoadDevice(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                             const char **refusal);

#endif /* DDF_ITEMS_H */
