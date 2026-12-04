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
#include "paint.h"
#include "place.h"
#include "u_sstream.h"

#define PLACE_FAINT 0.01        /* an opacity at or below which nothing shows */
#define PLACE_ID_MAX 11         /* an id's digits and its end */
#define PLACE_INPUTS_MAX 256u   /* the inputs a symbol gives, the most posed at their reach */

/* An instance the drawing places, and the box of all it paints, none yet. */
typedef struct PlaceItem
{
    const GrphInstance *instance;
    int isMark;
    int any;
    double box[4];
} PlaceItem;

static const GrphGroup *placeGroup(const GrphDoc *doc, uint32_t id)
{
    const GrphGroup *groups = doc->chunks[GRPH_GRUP].records;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_GRUP].count; i++)
    {
        if (groups[i].id == id)
            return &groups[i];
    }

    return 0;
}

/* Whether the drawing places an instance itself: no symbol's root among the groups around
   it, and no group whose parents go round. */
static int placeIsDrawn(const GrphDoc *doc, const GrphInstance *instance)
{
    const GrphGroup *group;
    uint32_t id = instance->group;
    uint32_t steps;

    for (steps = 0; id != 0 && steps <= doc->chunks[GRPH_GRUP].count; steps++)
    {
        group = placeGroup(doc, id);

        if (!group || (group->flags & GRPH_GROUP_SYMBOL))
            return 0;

        id = group->parent;
    }

    return id == 0;
}

/* The symbol an instance places, from its own file or the library's, *target that file; 0
   for none. */
static const GrphSymbol *placeSymbol(const GrphDoc *doc, const GrphInstance *instance, const Library *library,
                                     const GrphDoc **target)
{
    const GrphSymbol *symbols;
    DcStr file = doc->texts[instance->file];
    DcStr name = doc->texts[instance->symbolName];
    uint32_t i;

    *target = doc;

    if (file.length > 0)
        *target = Library_Find(library, file);

    if (!*target)
        return 0;

    symbols = (*target)->chunks[GRPH_SYMB].records;

    for (i = 0; i < (*target)->chunks[GRPH_SYMB].count; i++)
    {
        if (file.length == 0 && symbols[i].id == instance->symbol)
            return &symbols[i];

        if (file.length > 0 && DcStr_Equal((*target)->texts[symbols[i].name], name))
            return &symbols[i];
    }

    return 0;
}

/* Whether an instance is a mark the drawing places itself. */
static int placeIsMark(const GrphDoc *doc, const GrphInstance *instance)
{
    return placeIsDrawn(doc, instance) && DcStr_StartsWith(doc->texts[instance->file], DC_STR("mark/"));
}

/* The symbol of a mark the drawing places itself, 0 for any other instance. */
static const GrphSymbol *placeMarkSymbol(const GrphDoc *doc, const GrphInstance *instance, const Library *library,
                                         const GrphDoc **target)
{
    if (!placeIsMark(doc, instance))
        return 0;

    return placeSymbol(doc, instance, library, target);
}

DcStatus Place_Reach(const GrphDoc *doc, const Library *library, Arena *arena, PoseGiven **given, uint32_t *count)
{
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    const GrphInput *inputs;
    const GrphSymbol *symbol;
    const GrphDoc *target;
    PoseGiven *out;
    U_SStream ss;
    char *chain;
    uint32_t cap = 0;
    uint32_t i;
    uint32_t k;

    *count = 0;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        symbol = placeMarkSymbol(doc, &instances[i], library, &target);

        if (symbol && symbol->count <= PLACE_INPUTS_MAX)
            cap += symbol->count;
    }

    out = Arena_Alloc(arena, (cap + 1u) * sizeof(PoseGiven), sizeof(double));

    if (!out)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        symbol = placeMarkSymbol(doc, &instances[i], library, &target);

        if (!symbol || symbol->count > PLACE_INPUTS_MAX)
            continue;

        chain = Arena_Alloc(arena, PLACE_ID_MAX, 1);

        if (!chain)
            return DC_ERR_NO_SPACE;

        U_sstream_init(&ss, chain, PLACE_ID_MAX);
        U_sstream_put_ulonglong(&ss, instances[i].id);
        inputs = target->chunks[GRPH_INPT].records;

        for (k = symbol->first; k < symbol->first + symbol->count && k < target->chunks[GRPH_INPT].count; k++)
        {
            if (inputs[k].kind != GRPH_INPUT_BOOL && inputs[k].kind != GRPH_INPUT_NUMBER)
                continue;

            Dc_memset(&out[*count], 0, sizeof(PoseGiven));
            out[*count].chained = 1;
            out[*count].chain = DcStr_Make(chain, ss.pos);
            out[*count].name = target->texts[inputs[k].name];
            out[*count].value.kind = POSE_VALUE_NUMBER;
            out[*count].value.a = (double)inputs[k].max;

            if (inputs[k].kind == GRPH_INPUT_BOOL)
                out[*count].value.a = 1.0;
            *count += 1;
        }
    }

    *given = out;
    return DC_OK;
}

static int placeOverlaps(const double a[4], const double b[4])
{
    return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
}

static int placeWithin(const double a[4], const double b[4])
{
    return a[0] >= b[0] && a[1] >= b[1] && a[2] <= b[2] && a[3] <= b[3];
}

static void placeJoin(PlaceItem *item, const double box[4])
{
    if (!item->any)
    {
        Dc_memcpy(item->box, box, sizeof(item->box));
        item->any = 1;
        return;
    }

    if (box[0] < item->box[0])
        item->box[0] = box[0];

    if (box[1] < item->box[1])
        item->box[1] = box[1];

    if (box[2] > item->box[2])
        item->box[2] = box[2];

    if (box[3] > item->box[3])
        item->box[3] = box[3];
}

static int placeShows(const PoseOp *op)
{
    if (op->kind == POSE_OP_PATH && op->trim[1] <= op->trim[0])
        return 0;

    return op->opacity > PLACE_FAINT;
}

/* Whether a path of the drawing's own is a room's floor: tagged room. */
static int placeIsFloor(const GrphDoc *doc, const PoseOp *op)
{
    const GrphTag *tags = doc->chunks[GRPH_TAGS].records;
    uint32_t i;

    if (op->kind != POSE_OP_PATH || op->instanceCount > 0)
        return 0;

    for (i = 0; i < doc->chunks[GRPH_TAGS].count; i++)
    {
        if (tags[i].object == op->id && DcStr_EqualText(doc->texts[tags[i].key], "room"))
            return 1;
    }

    return 0;
}

/* Whether box lies on a room's floor, within its floor's box; 1 too for a drawing of no
   rooms, which says nothing of where its marks may be. */
static int placeOnFloor(const GrphDoc *doc, const PoseOps *ops, const double box[4])
{
    double floor[4];
    uint32_t k;
    int anyRoom = 0;

    for (k = 0; k < ops->count; k++)
    {
        if (!placeIsFloor(doc, &ops->ops[k]) || !Paint_OpBox(&ops->ops[k], floor))
            continue;

        anyRoom = 1;

        if (placeWithin(box, floor))
            return 1;
    }

    return !anyRoom;
}

DcStatus Place_Find(const GrphDoc *doc, const PoseOps *ops, Arena *arena, PlaceSink sink, void *context,
                    uint32_t *count)
{
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    uint32_t n = doc->chunks[GRPH_INST].count;
    PlaceItem *items = Arena_Alloc(arena, (n + 1u) * sizeof(PlaceItem), sizeof(double));
    double box[4];
    uint32_t i;
    uint32_t k;

    *count = 0;

    if (!items)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < n; i++)
    {
        Dc_memset(&items[i], 0, sizeof(PlaceItem));
        items[i].instance = &instances[i];
        items[i].isMark = placeIsMark(doc, &instances[i]);
    }

    for (k = 0; k < ops->count; k++)
    {
        if (ops->ops[k].instanceCount == 0 || !placeShows(&ops->ops[k]) || !Paint_OpBox(&ops->ops[k], box))
            continue;

        for (i = 0; i < n; i++)
        {
            if (instances[i].id == ops->ops[k].instance[0] && placeIsDrawn(doc, &instances[i]))
                placeJoin(&items[i], box);
        }
    }

    for (i = 0; i < n; i++)
    {
        if (!items[i].isMark || !items[i].any)
            continue;

        if (!placeOnFloor(doc, ops, items[i].box))
        {
            sink(context, items[i].instance, 0);
            *count += 1;
        }

        for (k = 0; k < n; k++)
        {
            if (k == i || !items[k].any || (items[k].isMark && k < i) || !placeOverlaps(items[i].box, items[k].box) ||
                (!items[k].isMark && placeWithin(items[i].box, items[k].box)))
                continue;

            sink(context, items[i].instance, items[k].instance);
            *count += 1;
        }
    }

    return DC_OK;
}
