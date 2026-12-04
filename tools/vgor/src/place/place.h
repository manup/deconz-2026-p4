/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PLACE_H
#define PLACE_H

/* Where a plan's device marks sit: each mark, an instance of a mark/ file the drawing
   places, posed at its reach, every input at its most, and what it then reaches over: past
   its room's floor, a path the drawing tags room, so over a wall, or another instance the
   drawing places, at rest as the Plan page draws it, a door shut, unless the mark lies
   wholly over it, as a light over its table. Boxes are the drawing's frame's, square to it,
   a floor's too, a mark's at the scale its instance gives it. Pure: memory is the caller's
   arena. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "grph.h"
#include "library.h"
#include "pose.h"

#define PLACE_TIME 2000.0       /* ms after the inputs are given: every once state played */

/* A mark and what it reaches over: another instance, or 0 past its room's floor. */
typedef void (*PlaceSink)(void *context, const GrphInstance *mark, const GrphInstance *other);

/* The inputs that pose each mark the drawing places at its reach: a bool 1, a number its
   most, by the mark's id as its chain; none of a trigger or a colour. *given in arena.
   DC_ERR_NO_SPACE when arena is too small. */
DcStatus Place_Reach(const GrphDoc *doc, const Library *library, Arena *arena, PoseGiven **given, uint32_t *count);

/* Each mark of doc, its ops, as Pose_Make made them with Place_Reach's inputs, and what it
   reaches over, handed to sink, its floor's edge once, another mark once a pair; the count
   handed. DC_ERR_NO_SPACE when arena is too small. */
DcStatus Place_Find(const GrphDoc *doc, const PoseOps *ops, Arena *arena, PlaceSink sink, void *context,
                    uint32_t *count);

#endif /* PLACE_H */
