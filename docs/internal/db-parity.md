# What is kept in zll.db: p4 against deCONZ v2

What deCONZ v2 keeps of a device's items in zll.db (`database.cpp`,
`DB_StoreSubDeviceItem`, `DEV_InitDeviceDescriptionItem` in `device_ddf_init.cpp`), what
p4 keeps (`src/model/model_db.h`, `Model_CopyItemsDue` in `src/model/model_restore.c`), and the test that holds it. A row
where p4 does otherwise is marked **deviation**, and one not done yet **open**. The
devices, their descriptors, groups and the device's own items are in `model_db.h`;
the device's own `attr/otaversion` and `attr/zonetype` in `interview-parity.md`.
2026-11-23.

The owner, 2026-11-23: "the dev_resource_items and resource_items tables should be used
further and are the more modern approach (this was previously somewhat in nodes, sensors
tables)".

## The load at the start

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Not compared | A load the store refuses or that fails (zll.db not read) leaves the run without zll.db: no row is written or deleted, so none p4 could not read is overwritten, and alarm system 1 starts as new without its rows written (2026-12-17) | `unit.core_db_sync` load failed |
| — | Rows changed while the load runs are written once it succeeded, never before | `unit.core_db_sync` before the load |
| — | A failed delete or device save is tried again after 10 s, the first failure and the first success after it logged; a rule's, schedule's, resource link's, scene's, group's, alarm's, pin's or virtual sensor's row only once it changes again (2026-12-17) | `unit.core_db_sync` failed delete, failed device rows |

## A sub-device's items, written

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Every item set is marked to be stored (`setValue`'s needStore), of a device with a DDF | The same: an item set by its parse, a report or a read's answer, of a device with resources | `unit.model` items kept |
| A changed item that is no `state/` one is stored at once: from the frame that set it, and at the periodic save of lights and sensors | At once: with the device's next save, which the change brings | `unit.model` items kept |
| A changed `state/` item is stored only when its change came a store delay or more after its row's time; 600 s, 1800 s on Linux not on x86 (`ARCH_ARM`), ¾ of its refresh interval when that is longer. One that changed sooner waits for a later change | The same (the owner: "yes for now like legacy") | `unit.model` items kept |
| An item set to the value its row holds has its row written again, with its last change's time, when that change came a store delay or more after the row's time: a value that changed and changed back. One unchanged since its row keeps the row's time, so a restart reads it again | **Deviation:** not written again; the same unchanged item read again at a restart, as in deCONZ v2 | |
| No row yet: the item is written at its first set, its value or not | The same | `sim.model` kept plug's items |
| At quit, every item marked is stored, a `state/` one's delay applying still | **Deviation:** at the stop every item marked is written, its delay or not; the model reports stopped only once its last save is written, within 5 s | Held by no suite, as the model actor's suite runs without a DDF; on the bench (2026-11-23, `AGENTS.local.md`) the stop logged "items kept: 2 in the run, the last at the stop; restored at the start 96", and the next start gave the GU10's `state/on` the row p4 wrote |
| `state/presence` and `attr/mode` of scenes mode are not stored; a kept presence of true is set false on load | The same, as their item files say (`"keep": false`, `"keep.except": [1]`, `item-definitions.md` §4); an item not kept is not read back, so presence keeps its default, false | `unit.model` keep rules; `unit.ddf_scan` built-in |
| The row: `resource_items`, by the sub-device's id, its value as `toVariant().toString()` gives it (`true` or `false`, a decimal, a double as Qt writes it, the text), source `dev`, the time of its last change in seconds | The same (`ModelItem_Text`), but a double as p4's JSON writes it, in fixed notation (`100000000`, where Qt wrote `1e+08`), which deCONZ v2 reads back alike; read back by `ModelItem_SetText`; a time in its item file's format, as deCONZ v2's `toString` writes it, and read back in any form a time takes, deCONZ v2's rows of lastupdated with no Z included (`item-definitions.md` §4); a time of local time not written, as p4 serves none yet | `unit.model_db` items written |
| A string a script set is written as `QString(QLatin1String(octets)).toUtf8()`, its UTF-8 encoded twice | **Deviation:** its UTF-8 as it is, once (the owner: "strings are supposed to be utf8"); deCONZ v2's double encoding is its bug | |
| `config/group` with its group (`model_group.h`) | The same, by the device's save | `unit.model_db` groups |

## Read back

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| When the DDF is applied, each non-static item with a row is set from its text through `setValue`, its time the row's, and not marked to be stored; `attr/id` kept when it has one already | The same through the setter deCONZ v2's is held against (`ModelItem_Set`); config/group set by its group's allocation; the rows read at the start, with the device (`ModelDb_Read`) | `unit.model_db` deCONZ v2 rows; `unit.model` items kept; `sim.model` kept plug's items |
| An item with no row and no value is looked up in the older `sensors` and `nodes` tables | **Open** | |
| The device tick does not read an item whose value from the device was set within its refresh interval, a restored one by its row's time (`lastSet`) | The same (the owner: "yes like legacy"): a restored item is heard at its row's time | `sim.model` kept plug's items |
| A command reads a restored value as any | The same (the owner: "for now yes, we might refine later"): a restored item is known (`ddf-commands.md` §4) | |
| A DDF reloaded reads its items back from the file | A device matched again by its OTA version carries its items heard to the same items of its new resources | `unit.model` OTA version |

## A light's id and name

A light is a sub-device whose DDF says `restapi` `/lights` (`lights-plan.md`), kept in
deCONZ v2's `nodes` table (`database.cpp`, `DEV_InitCompatNodeFromDescription` in
`device_compat.cpp`, `getFreeLightId`). 2026-11-25.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A light's id and name read from its `nodes` row by its uniqueid (`COLLATE NOCASE`), a deleted row skipped | The same (`model_rest_id.h`), a uniqueid parsed in either case | `unit.model_db` lights |
| A light with no row gets the lowest id from 1 that no `nodes` row holds, a deleted one's too, and the name `<type> <id>` | The same, ids below 1024; a row's id beyond is counted and never drawn | `unit.model_rest_id`, `unit.model` rest ids |
| Its row written by `REPLACE INTO nodes` with its id, state `normal`, its uniqueid in lower case, name, groups, endpoint, model, manufacturer, software build and `ritems` | **Deviation:** a row inserted only where none is, or where a deleted one is, which it takes back; a row there is never replaced, as p4 has no `ritems` to write, but its name made the light's, as a rename (`PUT /lights/<id>`) leaves it, and its groups updated when they changed (below). p4 reads a light's name back from its `attr/name` row in `resource_items`; the `nodes` name is for deCONZ v2, whose load reads it there alone | `unit.model_db` lights |
| A light deleted has its row marked deleted (`deleteLight`, state "deleted"), its id not given again | The same when its device is deleted (`DELETE /devices/<uniqueid>`, `delete-plan.md`). **Open**: `DELETE /lights/<id>` alone is not served | `unit.model_db` delete |
| `nodes` made by deCONZ v2, its columns added by its later versions | p4 makes it with them where it is not; a `nodes` without them, an older deCONZ v2's, is neither read for ids nor written, its columns deCONZ v2's to add | `unit.model_db` older tables |

## A sensor's id and name

A sensor is a sub-device whose DDF says `restapi` `/sensors` (`sensors-plan.md`), kept in
deCONZ v2's `sensors` table (`database.cpp`, `DEV_InitSensorNodeFromDescription`'s use of
`DB_LoadLegacySensorValue` in `device_compat.cpp`, `getFreeSensorId`). 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A sensor's id and name read from its `sensors` row by its uniqueid, of `deletedState` `normal` | The same (`model_rest_id.h`), a uniqueid parsed in either case | `unit.model_db` sensors |
| A sensor with no row gets an id from the largest below 1000 that a row, a sensor or a rule's condition holds, upwards, a gap never filled, every row's counted, a deleted one's too; its name its type without `ZHA` or `ZLL` and its id | The same, ids below 1024, a row's id beyond counted and never drawn; a rule's id read from `rules.conditions` alone (its owner is a key), a rule whose conditions do not parse counted | `unit.model_rest_id`, `unit.model` rest ids, `unit.model_db` sensors |
| Its row written by `REPLACE INTO sensors` with its id, name, type, model, manufacturer, uniqueid, software version, `state` and `config` as JSON, fingerprint, `deletedState` `normal`, mode, lastseen and lastannounced | **Deviation:** a row inserted only where none of `deletedState` `normal` is and its id is free, one there never replaced but its name made the sensor's, as a rename leaves it; `state` and `config` `{}`, the software version, fingerprint, lastseen and lastannounced empty, mode deCONZ v2's default `1`, as the items' rows hold the rest (the owner, 2026-11-23, `resource_items` "the more modern approach"). deCONZ v2's load skips a DDF device's row once its DDF matches by the row's type, model and manufacturer, and takes its id and name alone | `unit.model_db` sensors |
| A device deleted has its sensors' rows deleted (`deleteDeviceDb`, `uniqueid LIKE '<mac>%'`) | The same (`DELETE /devices/<uniqueid>`) | `unit.model_db` sensors |
| `sensors` made by deCONZ v2, its columns added by its later versions | p4 makes it with them where it is not (the owner, 2026-11-27, `sensors-plan.md` §4: "yes"); one without `sid`, `name`, `uniqueid` or `deletedState` is not read, one without the later columns not written | `unit.model_db` sensors |

## A virtual sensor's row

A CLIP sensor, which a client makes, and the gateway's Daylight sensor have no device
(`sensors-plan.md` §3, `model_virtual.h`); deCONZ v2 keeps each in its `sensors` row, its items
as JSON (`Sensor::stateToString`, `configToString`, `jsonToState`). 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A row of type `CLIP…` or `Daylight` loaded as a sensor of its own, its `state` and `config` JSON set into the items its type has, a key of no item left | The same: a row of deletedState `normal` and of a virtual type, by its type and never its uniqueid (the Daylight's is the gateway's mac and `-01`), restored into a virtual sensor of its type's resource file (`devices/generic/resources/`); `null` leaves an item at its default; a row longer than 512 octets of JSON, or of a type no file has, counted and left out | `unit.model_db` sensors; `unit.rest_sensors` virtual |
| Its row written by `REPLACE INTO sensors` with every column, its JSON of every item | **Deviation:** its name, `state` and `config` updated, each item's key its value (deCONZ v2's `toVariant` serialized, `null` for one unset), every other key of the row's JSON kept as written, in a QMap's order of the keys; a new one's row inserted with deCONZ v2's columns; never a row replaced, as zll.db is extended and not migrated | `unit.model_db` sensors |
| A virtual sensor deleted has its row deleted | The same | `unit.model_db` sensors |

## A rule's row

The rules (`rule.h`) from deCONZ v2's `rules` table. 2026-11-27.

| deCONZ v2 | p4 | Suite |
| --- | --- | --- |
| A row read: every column; `lasttriggered` and `timestriggered` not read back; no length limit | every column but `owner`, which holds a key and is never read; `timestriggered` read back; **deviation:** a row whose `conditions` or `actions` is `RULE_TEXT_MAX` (4096) bytes or longer is not taken back, counted (`RuleStats.tooLong`) and logged | `unit.model_db` rules, `unit.rule` |
| A deleted rule's id not given again until a restart, then free; a row not taken back (no rid or name) holds no id, so a new rule's row replaces it | the same; **deviation:** every id of the table that is a number held, a row's not taken back too, so no row is replaced | `unit.model_db` rules, `unit.rule` |
| A row written by `REPLACE INTO rules`, every column, values spliced into the SQL | **deviation:** a new rule's row with its owner; a kept rule's updated without its owner, so a deCONZ v2 rule keeps it; values bound; `actions` and `conditions` as deCONZ v2 writes them (`json_canon.h`); a deleted rule's row deleted | `unit.model_db` rules |

## A schedule's row

The schedules (`schedule.h`) from deCONZ v2's `schedules` table. 2026-11-27.

| deCONZ v2 | p4 | Suite |
| --- | --- | --- |
| A row read: `id`, `json` read by `jsonToSchedule`, its times from the start; no length limit | the same; **deviation:** a `json` of `SCHEDULE_TEXT_MAX` (2048) bytes or longer is not taken back, counted (`ScheduleStats.tooLong`) and logged | `unit.model_db` schedules, `unit.schedule` |
| A deleted schedule's id not given again until a restart, then free; a row not taken back (no JSON, or JSON `jsonToSchedule` refuses) holds no id, so a new schedule's row replaces it | the same; **deviation:** every id of the table that is a number held, a row's not taken back too, so no row is replaced | `unit.model_db` schedules, `unit.schedule` |
| A row written: `REPLACE INTO schedules (id, json)`, the JSON its map serialised, a deleted one's row deleted; its values spliced into the SQL | the same, the JSON in deCONZ v2's order (`json_canon.h`); **deviation:** values bound, so a `'` in a name is kept | `unit.model_db` schedules |

## A resource link's row

The resource links (`model_resourcelink.h`) from deCONZ v2's `resourcelinks` table, read and
written by p4's own JSON (the owner, 2026-11-30, `resourcelinks-plan.md` §2). 2026-11-30.

| deCONZ v2 | p4 | Suite |
| --- | --- | --- |
| The table made where it is not, `id TEXT PRIMARY KEY, json TEXT` | the same | `unit.model_db` resource links |
| A row read whole, served by its id as it is, an empty or NULL id's too; JSON that does not parse skipped; an empty or NULL `json` a link of `description` alone; `description` `""` where it is missing, null, a list or an object | read by the ids' number, the first `MODEL_RESOURCELINKS_MAX` served, written again in deCONZ v2's order; **deviations:** a row of an id that is no number from 1 to 65535, of no JSON object, of a member twice or past 4096 octets skipped, counted and left in the table | `unit.model_db` resource links, `unit.model_resourcelink` |
| A deleted link's id not given again until a restart, then free; a skipped row holds no id, so a new link's row replaces it | the same; **deviation:** every id of the table that is a number held, a skipped row's too, so no row is replaced | `unit.model_db` resource links, `unit.model_resourcelink` |
| A row written by `REPLACE INTO resourcelinks (id, json)`, its owner in it; a deleted one's row deleted; values spliced into the SQL | the same; **deviation:** values bound, so a `'` in a name is kept | `unit.model_db` resource links, `integration.rest_actor` |

## A scene's row

The groups' scenes (`model_scene.h`) from deCONZ v2's `scenes` table. 2026-11-27.

| deCONZ v2 | p4 | Suite |
| --- | --- | --- |
| A row read: `gid` and `sid` in hex, `name`, `transitiontime`, `lights` as `jsonToLights` reads them | the same; a row whose lights cannot be read left out, counted | `unit.model_db` scenes |
| A row written by `saveDb`: `REPLACE INTO scenes`, `gsid` "0x" and the group's address and the scene's id, upper-case hex; `lights` as `lightsToString` writes them, a QVariantMap's keys in order, numbers in their shortest form | the same; a row in deCONZ v2's text read and written back is the same text | `unit.model_db` scenes |
| A deleted scene's row deleted; a deleted group's scenes' rows deleted with its row | the same | `unit.model_db` scenes |

## The gateway's own keys

deCONZ v2's `config2`, as far as p4 reads it. 2026-11-30.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| The All group's address, `group0`, decimal | the same | `unit.model_db` |
| The bridge's id, `bridgeid`, any text, read at the start and served as stored before the network is up; written by `saveDb` | **deviation**: 16 hex digits only, served in upper case, any other value none; not written yet | `unit.model_db` |

## A group's row and a light's groups

`/groups`' (`groups-plan.md`) from deCONZ v2's `groups` table and its lights' `nodes.groups`; the
All group's address is read with the gateway's own keys, above. 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A group's `type`, `class`, `hidden`, `lightsequence`, `mids` and `devicemembership` read with it | the same, a text longer than 96 octets left out | `unit.rest_groups` |
| A light's groups its `nodes` row's `groups`, decimal ids | the same, 16 at most | `unit.rest_groups` |
| A group's row written by `saveDb`: `gid` `0x%04X`, name, state `normal` or `deleted`, mids, devicemembership, lightsequence, hidden, type, class, uniqueid | the same, by its own save when a client or a light's membership changed it; inserted where none is | `unit.model_db` |
| A light's `nodes.groups` written with its row, decimal ids | the same, only when its groups changed in this run, so a row's own text is not rewritten | `unit.model_db` |

## A device's cascaded items

The device's `attr/lastseen`, `attr/lastannounced` and `attr/swversion`, which its
sub-devices read (`item-definitions.md` §7). 2026-11-26.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Each sub-device's own row in `resource_items`, `state/reachable` and `config/reachable` copied into each and stored | **Deviation** (the owner: "No" rows per sub-device): one row of the device's in `dev_resource_items`, its time in milliseconds, with the items' saves, a heard stamp only with other rows or at the stop; `state/reachable` the device's field, never kept | `sim.model` plug stamped; `sim.model` kept plug's items |
| Read back from each sub-device's row | The device's row read back before its resources are made; a sub-device's row of a reference, deCONZ v2's or an older p4's, seeds the device's item while that has none, which then writes its own row | `unit.rest_lights` cascade; `sim.model` kept plug's items |

## A node's place on the map

deCONZ v2's GUI keeps each node's place in its scene in `device_gui` (`db_nodes.cpp` before
p3: read by `DB_LoadNodes`, which joins the devices by it, written by `INSERT OR REPLACE`
of `device_id`, `scene_x` and `scene_y` when a node was moved). p4 keeps the web app
map's pins there (`network-map-plan.md` §5). 2026-11-26.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A row each device, its place in the GUI's scene; `flags` written by none, its default 0 | **Deviation:** a device pinned on the map is marked by bit 0x01 of `flags` (`MODEL_DB_GUI_PINNED`), its place in `scene_x` and `scene_y`, whole, in the map's units; a row without the bit is no place, so the GUI's own places are not read as pins; written with the device's save, so a device still interviewed has its pin kept once it is done | `unit.model_db` pins; `integration.process.pins` |
| The GUI's row written again when it moves a node, `flags` back to 0 | The same row read as no place: the node placed by the map again | `unit.model_db` pins |
| A row with the device, as the load joins by it; p3 inserted one at 0, 0 for a device with none | The same: a device's row inserted with it where none is, at 0, 0, as deCONZ v2's load needs one; a pin let go clears the bit and leaves the coordinates, the other bits of `flags` kept | `unit.model_db` pins |
| The coordinator's own row, its `devices` row of `nwk` 0 | The same row and bit for the coordinator put on the map (2026-12-01), though it is no device of the model: its `devices` row inserted as legacy inserts it where none is; read at the start by the network's own IEEE address, `net_network`'s `ieee`, so an older stick's row is never read for another | `unit.model_db` coordinator; `integration.core_actor` |
