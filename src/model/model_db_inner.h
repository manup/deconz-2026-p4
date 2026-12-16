/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_DB_INNER_H
#define MODEL_DB_INNER_H

/* What the files of model_db share: a table's reads ModelDb_Read gathers, the writes of a
   device's rows that are another table's, and the statements' helpers. Not for another module. */

#include "model_db.h"

#define MODEL_DB_TEXT_MAX 64

/* A statement that is done when stepped once, its result the step's. */
DcStatus ModelDbInner_StepDone(SqlStatement *statement);

/* 1 when the file holds the table, which an older deCONZ v2's file may not. */
int ModelDbInner_HasTable(SqlDb *db, const char *name);

DcStatus ModelDbInner_ReadGroups(SqlDb *db, ModelDbLoaded *loaded);

/* config2: the All group's address, group0 in decimal, and the bridge's id, bridgeid in 16
   hex digits; a value of another form none */
DcStatus ModelDbInner_ReadConfig(SqlDb *db, ModelDbLoaded *loaded);

DcStatus ModelDbInner_ReadScenes(SqlDb *db, ModelDbLoaded *loaded);

/* rules: each row's columns but owner, which holds a key and is never selected */
DcStatus ModelDbInner_ReadRules(SqlDb *db, ModelDbLoaded *loaded);

DcStatus ModelDbInner_ReadSchedules(SqlDb *db, ModelDbLoaded *loaded);

/* resourcelinks: each row's id and JSON, by its id's number, into the pool; every id of the
   table held */
DcStatus ModelDbInner_ReadResourceLinks(SqlDb *db, ModelDbLoaded *loaded);

DcStatus ModelDbInner_ReadAlarm(SqlDb *db, ModelDbLoaded *loaded);

/* 1 when sensors has the columns a sensor's row is read by; with write, every column a row is
   written with. */
int ModelDbInner_HasSensorColumns(SqlDb *db, int write);

/* The virtual sensors: each row of a virtual type and deletedState "normal", its names, state
   and config as its JSON is written; a row that does not fit counted and left out. */
DcStatus ModelDbInner_ReadVirtuals(SqlDb *db, ModelDbLoaded *loaded);

/* The sensors: every row's sid, whatever its state, never drawn again; a row of deletedState
   "normal" kept with its name, by its uniqueid. */
DcStatus ModelDbInner_ReadSensors(SqlDb *db, ModelDbLoaded *loaded);

/* Every sensor id a rule's condition names, never drawn again: its rule may outlive the
   sensor, whose row is deleted. Only the conditions are read. A row that does not parse is
   counted. */
DcStatus ModelDbInner_ReadRuleSensors(SqlDb *db, ModelDbLoaded *loaded);

/* A sensor's sensors row, where none of deletedState "normal" is: one there is never
   replaced. Its state and config {}, as the items' rows hold them. */
DcStatus ModelDbInner_WriteSensor(SqlDb *db, const ModelDbDevice *device, const ModelDbRestId *sensor);

/* A group of the device's: its row when there is none of its gid; a deleted row of its gid
   made normal, with its name and uniqueid; else its uniqueid put right. A row's other columns
   are left as they are. */
DcStatus ModelDbInner_WriteGroup(SqlDb *db, const ModelGroup *group);

#endif /* MODEL_DB_INNER_H */
