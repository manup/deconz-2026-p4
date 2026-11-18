/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_STATE_DB_H
#define NET_STATE_DB_H

/* A network's saved state in zll.db: the tables prototype 3 made (net_network,
   net_key, net_window, net_keypair, net_child), unchanged, so a network p3 ran comes
   back here: zll.db is kept, never migrated. Runs as a store job, on the store's thread.

   Besides the stack's Zb_State the rows keep two items of configuration that must
   survive with it: the channel, and the link-key seed, without which every Zigbee
   3.0 device's trust-centre link key breaks. The rows are read as untrusted: a
   count beyond what the stack holds, or a value out of its field's range, refuses
   the whole state; Zb_StateRestore checks the rest before it touches anything.
   Nothing here logs a key. */

#include <stdint.h>
#include "dc_status.h"
#include "sql.h"
#include "net.h"

/* Makes the tables when they are missing and replaces network net's rows with saved. */
DcStatus NetStateDb_Write(SqlDb *db, uint32_t net, const NetSaved *saved);
/* DC_ERR_NOT_FOUND when network net has no rows, DC_ERR_INVALID when they are not a state. */
DcStatus NetStateDb_Read(SqlDb *db, uint32_t net, NetSaved *saved);

#endif /* NET_STATE_DB_H */
