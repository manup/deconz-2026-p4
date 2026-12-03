/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef RASTER_INNER_H
#define RASTER_INNER_H

/* The raster's parts: a line's contours read, and the steps a turn is flattened in. */

#include "raster.h"

#define RASTER_PI 3.141592653589793

/* A contour's first point and count. */
uint32_t RasterLine_Contour(const RasterLine *line, uint32_t contour, const RasterPoint **points);
/* The steps an arc of radius r turning by angle radians takes to stray at most tolerance. */
uint32_t RasterLine_ArcSteps(double r, double angle, double tolerance);

#endif /* RASTER_INNER_H */
