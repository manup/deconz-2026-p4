/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_virtual: virtual sensors of their types, each made with its type's items
   but the optional ones, each at its default; an optional item made when it is asked for;
   found by id and by uniqueid in either case; removed. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "model_virtual.h"

static ModelVirtuals s_virtuals;
static ModelItemDef s_defs[2];

static DcAtom testAtom(const char *text)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(text, 40), &atom);
    return atom;
}

int main(void)
{
    ModelVirtualSpec spec;
    ModelVirtual *flag;
    ModelItem *item;

    Dc_memset(&s_virtuals, 0, sizeof(s_virtuals));
    Dc_memset(&spec, 0, sizeof(spec));
    ModelItem_Define(&s_defs[0], testAtom("state/flag"), "Bool");
    ModelItem_Define(&s_defs[1], testAtom("config/reachable"), "Bool");
    spec.type = testAtom("CLIPGenericFlag");
    spec.items[0].def = &s_defs[0];
    spec.items[0].isPublic = 1;
    spec.items[0].defaultValue.kind = MODEL_VALUE_BOOL;
    spec.items[1].def = &s_defs[1];
    spec.isOptional[1] = 1;
    spec.itemCount = 2;
    CHECK(ModelVirtuals_Define(&s_virtuals, &spec) && ModelVirtuals_Spec(&s_virtuals, spec.type), "a type defined");

    flag = ModelVirtuals_Add(&s_virtuals, spec.type, 7);
    CHECK(flag && flag->id == 7 && flag->itemCount == 1 && flag->items[0].def == &s_defs[0] && flag->items[0].isSet &&
              flag->items[0].number == 0 && flag->items[0].isPublic,
          "a sensor of it at id 7: its item at its default, the optional one not made");
    CHECK(!ModelVirtuals_Add(&s_virtuals, spec.type, 7) && !ModelVirtuals_Add(&s_virtuals, testAtom("Unknown"), 8) &&
              !ModelVirtuals_Add(&s_virtuals, spec.type, 0) && s_virtuals.dropped == 3,
          "an id taken, a type not known, id 0: none, each counted");

    CHECK(!ModelVirtuals_Item(&s_virtuals, flag, s_defs[1].name, 0), "the optional item not made unasked");
    item = ModelVirtuals_Item(&s_virtuals, flag, s_defs[1].name, 1);
    CHECK(item && flag->itemCount == 2 && ModelVirtuals_Item(&s_virtuals, flag, s_defs[1].name, 0) == item,
          "made when asked for, found after");
    CHECK(ModelVirtuals_ItemOf(flag, s_defs[1].name) == item && ModelVirtuals_ItemOf(flag, testAtom("Unknown")) == 0,
          "an item it has found by its name alone, none of a name it has not");

    (void)DC_TEXT_SET(flag->uniqueId, DC_STR("00:21:2e:ff:ff:0e:21:2e-07"));
    CHECK(ModelVirtuals_ById(&s_virtuals, 7) == flag && ModelVirtuals_ByIdConst(&s_virtuals, 7) == flag &&
              ModelVirtuals_ByUniqueId(&s_virtuals, DC_STR("00:21:2E:FF:FF:0E:21:2E-07")) == flag &&
              !ModelVirtuals_ByUniqueId(&s_virtuals, DC_STR("")),
          "found by id, and by uniqueid in either case");

    ModelVirtuals_Remove(&s_virtuals, 7);
    CHECK(!ModelVirtuals_ById(&s_virtuals, 7) && ModelVirtuals_Add(&s_virtuals, spec.type, 7), "removed: its id free");
    return Harness_Finish("unit.model_virtual");
}
