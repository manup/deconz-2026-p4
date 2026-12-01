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

/* 1 when the file holds the table, which an older legacy's file may not. */
int ModelKeepInner_HasTable(SqlDb *db, const char *name);

DcStatus ModelKeepInner_ReadGroups(SqlDb *db, ModelKept *kept);

/* deCONZ v2's config2: the All group's address, group0 in decimal, and the bridge's id,
   bridgeid in 16 hex digits; a value of another form none */
DcStatus ModelKeepInner_ReadConfig(SqlDb *db, ModelKept *kept);

/* legacy's scenes: a row by its gid and sid, its name, transition time and lights */
DcStatus ModelKeepInner_ReadScenes(SqlDb *db, ModelKept *kept);

/* legacy's rules: each row's columns but owner, which holds a key and is never selected */
DcStatus ModelKeepInner_ReadRules(SqlDb *db, ModelKept *kept);

/* legacy's schedules: each row's id and JSON, into the pool */
DcStatus ModelKeepInner_ReadSchedules(SqlDb *db, ModelKept *kept);

/* deCONZ v2's resourcelinks: each row's id and JSON, by its id's number, into the pool; every id
   of the table held */
DcStatus ModelKeepInner_ReadResourceLinks(SqlDb *db, ModelKept *kept);

/* deCONZ v2's alarm system 1: its ritems, its devices, its code's secrets row */
DcStatus ModelKeepInner_ReadAlarm(SqlDb *db, ModelKept *kept);

/* 1 when sensors has the columns a sensor's row is read by; with write, every column legacy's saveDb
   writes, which its older versions add themselves, as nodes'. */
int ModelKeepInner_HasSensorColumns(SqlDb *db, int write);

/* legacy's virtual sensors (model_virtual.h): each row of a virtual type and deletedState
   "normal", its names, state and config as its JSON is written; a row that does not fit
   counted and left out. */
DcStatus ModelKeepInner_ReadVirtuals(SqlDb *db, ModelKept *kept);

/* legacy's sensors (model_rest_id.h): every row's sid, whatever its state, never drawn again,
   as getFreeSensorId reads them; a row of deletedState "normal" kept with its name, by its
   uniqueid, as DB_LoadLegacySensorValue finds one. */
DcStatus ModelKeepInner_ReadSensors(SqlDb *db, ModelKept *kept);

/* Every sensor id a rule's condition names, never drawn again, as legacy's getFreeSensorId
   counts them: its rule may outlive the sensor, whose row legacy deletes. Only the conditions
   are read; a rule's owner is a key. A row that does not parse is counted. */
DcStatus ModelKeepInner_ReadRuleSensors(SqlDb *db, ModelKept *kept);

/* A sensor's sensors row as legacy's saveDb writes one, where none of deletedState "normal" is:
   one there is never replaced, as legacy keeps more in it than p4 does. Its state and config
   are legacy's older keeping, the items' rows holding them now, and mode
   legacy's default, 1. */
DcStatus ModelKeepInner_WriteSensor(SqlDb *db, const ModelKeptDevice *device, const ModelKeptRestId *sensor);

/* A group of the device's, as legacy's REPLACE INTO leaves it: its row when there is none
   of its gid; a deleted row of its gid made normal, with its name and uniqueid; else its
   uniqueid put right. A row's other columns are left as they are. */
DcStatus ModelKeepInner_WriteGroup(SqlDb *db, const ModelGroup *group);

#endif /* MODEL_KEEP_INNER_H */
