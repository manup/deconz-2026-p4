/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_SIZES_H
#define DC_SIZES_H

/* The sizes of the memory configuration a build is made for, DC_SIZES_HEADER naming its header;
   the limits of a text the layers share. */

#ifndef DC_SIZES_HEADER
#error "DC_SIZES_HEADER names no memory configuration"
#endif

#include DC_SIZES_HEADER

#define DC_SIZES_RULE_TEXT_MAX 4096u        /* a rule's conditions, or its actions, as JSON */
#define DC_SIZES_SCHEDULE_TEXT_MAX 2048u    /* a schedule's JSON */
#define DC_SIZES_ID_BYTES 8192u             /* a bit for each id of 16 bits */

#define DC_SIZES_SUB_DEVICES_PER_DEVICE 4
#define DC_SIZES_ITEMS_PER_DEVICE 32
#define DC_SIZES_NODES_PER_DEVICE 2
#define DC_SIZES_NEIGHBOR_RECORDS_PER_DEVICE 8
#define DC_SIZES_REST_IDS_PER_DEVICE 8

#define DC_SIZES_SUB_DEVICES (DC_SIZES_DEVICES * DC_SIZES_SUB_DEVICES_PER_DEVICE)
#define DC_SIZES_ITEMS (DC_SIZES_DEVICES * DC_SIZES_ITEMS_PER_DEVICE)
#define DC_SIZES_NODES (DC_SIZES_DEVICES * DC_SIZES_NODES_PER_DEVICE)
#define DC_SIZES_NEIGHBOR_RECORDS (DC_SIZES_DEVICES * DC_SIZES_NEIGHBOR_RECORDS_PER_DEVICE)
#define DC_SIZES_REST_IDS (DC_SIZES_DEVICES * DC_SIZES_REST_IDS_PER_DEVICE)

#endif /* DC_SIZES_H */
