/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZIGBEE_STATE_DB_H
#define ZIGBEE_STATE_DB_H

/* A network's saved state in zll.db, in the tables prototype 3 made, unchanged, so a
   network p3 ran comes back here. Runs as a store job, on the store's thread. The rows are
   read as untrusted: a count beyond what the stack holds, or a value out of its field's
   range, refuses the whole state. Nothing here logs a key. */

#include <stdint.h>
#include "dc_status.h"
#include "sql.h"
#include "zigbee.h"

/* Makes the tables when they are missing and replaces network zigbee's rows with saved. */
DcStatus ZigbeeStateDb_Write(SqlDb *db, uint32_t net, const ZigbeeSaved *saved);
/* DC_ERR_NOT_FOUND when network net has no rows, DC_ERR_INVALID when they are not a state. */
DcStatus ZigbeeStateDb_Read(SqlDb *db, uint32_t net, ZigbeeSaved *saved);

#endif /* ZIGBEE_STATE_DB_H */
