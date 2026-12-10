/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_KEEP_INNER_H
#define MODEL_KEEP_INNER_H

/* What the files of model_keep share: a table's reads ModelKeep_Read gathers, the writes of a
   device's rows that are another table's, and the statements' helpers. Not for another module. */

#include "model_keep.h"

#define MODEL_KEEP_TEXT_MAX 64

/* A statement that is done when stepped once, its result the step's. */
DcStatus ModelKeepInner_StepDone(SqlStatement *statement);

/* 1 when the file holds the table, which an older deCONZ v2's file may not. */
int ModelKeepInner_HasTable(SqlDb *db, const char *name);

DcStatus ModelKeepInner_ReadGroups(SqlDb *db, ModelKept *kept);

/* config2: the All group's address, group0 in decimal, and the bridge's id, bridgeid in 16
   hex digits; a value of another form none */
DcStatus ModelKeepInner_ReadConfig(SqlDb *db, ModelKept *kept);

DcStatus ModelKeepInner_ReadScenes(SqlDb *db, ModelKept *kept);

/* rules: each row's columns but owner, which holds a key and is never selected */
DcStatus ModelKeepInner_ReadRules(SqlDb *db, ModelKept *kept);

DcStatus ModelKeepInner_ReadSchedules(SqlDb *db, ModelKept *kept);

/* resourcelinks: each row's id and JSON, by its id's number, into the pool; every id of the
   table held */
DcStatus ModelKeepInner_ReadResourceLinks(SqlDb *db, ModelKept *kept);

DcStatus ModelKeepInner_ReadAlarm(SqlDb *db, ModelKept *kept);

/* 1 when sensors has the columns a sensor's row is read by; with write, every column a row is
   written with. */
int ModelKeepInner_HasSensorColumns(SqlDb *db, int write);

/* The virtual sensors: each row of a virtual type and deletedState "normal", its names, state
   and config as its JSON is written; a row that does not fit counted and left out. */
DcStatus ModelKeepInner_ReadVirtuals(SqlDb *db, ModelKept *kept);

/* The sensors: every row's sid, whatever its state, never drawn again; a row of deletedState
   "normal" kept with its name, by its uniqueid. */
DcStatus ModelKeepInner_ReadSensors(SqlDb *db, ModelKept *kept);

/* Every sensor id a rule's condition names, never drawn again: its rule may outlive the
   sensor, whose row is deleted. Only the conditions are read. A row that does not parse is
   counted. */
DcStatus ModelKeepInner_ReadRuleSensors(SqlDb *db, ModelKept *kept);

/* A sensor's sensors row, where none of deletedState "normal" is: one there is never
   replaced. Its state and config {}, as the items' rows hold them. */
DcStatus ModelKeepInner_WriteSensor(SqlDb *db, const ModelKeptDevice *device, const ModelKeptRestId *sensor);

/* A group of the device's: its row when there is none of its gid; a deleted row of its gid
   made normal, with its name and uniqueid; else its uniqueid put right. A row's other columns
   are left as they are. */
DcStatus ModelKeepInner_WriteGroup(SqlDb *db, const ModelGroup *group);

#endif /* MODEL_KEEP_INNER_H */
