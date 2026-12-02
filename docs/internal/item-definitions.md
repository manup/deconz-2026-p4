# Item definitions

How p4 knows a resource item: from the item files alone, with nothing in `src/` keyed by an
item's name, and with p4's own rules for the values a script or a request sets. Two surveys
of 2026-11-23 below say what that takes; `layers-plan.md` step 5 builds it.

The owner, 2026-11-23: "ideally this should be generic, since the item json files are
supposed to contain everything in order for the c code base to be generic and doesn't need
to hard code anything here, this would allow us to add/modify items without having to touch
the c code base"; "the Qt style vonversion should go [...] since we jave our own json write
and parse functions, we should only care about the proper input/outputs".

The owner, 2026-12-01, asked whether a PUT that sets one key and is refused another should act
on neither: "I just merged some PRs in legacy deconz basically the keys should be generic and
checked based on the DDF ideally without hard coding." The PRs are deCONZ v2's #8719, "Apply
range of generic DDF items", and #8720, "Allow writing DDF config items of sensors via REST":
a config key a sensor's DDF has is written through it, its value checked by the item's range.

## 1. What the item files hold, and lack

deCONZ v2's generic items, `devices/generic/items/*.json` (deCONZ commit d35ca41c), 232 files.
Their keys: `id`, `datatype`, `access`, `public`, `description`, `default` (183 of them),
`parse`, `read`, `write`, `refresh.interval`, `range` (22), `values` (12), `implicit`,
`managed`, `static`, `deprecated`, `schema`. The schema they name,
`resourceitem1.schema.json`, is not in deCONZ v2's tree. deCONZ v2's C reads no item's `values`;
it reads a sub-device's `meta.values` (`rest_sensors.cpp:43`).

Against deCONZ v2's 283 `ResourceItemDescriptor`s (`resource.cpp`):
- **65 items have no file:** groups' `state/any_on` and `all_on`, the alarm system's
  `config/*_delay`, `*_trigger_duration`, `armmode` and `state/armstate`, the ubisys J1's
  config, Green Power's items, `config/lat`, `long`, `localtime`, `sunriseoffset`,
  `sunsetoffset`, `config/bri/onlevel`, `config/temperaturemeasurement` among them.
- **Ranges:** of the 32 p4 holds by name today (`s_ranges`, `model_item.c`), 24 are not in
  the files or differ; two differ from deCONZ v2's C: `config/coolsetpoint` (500..3200 in the
  file, 700..3500 in C) and `config/temperature` (0..255, −27315..32767).
- **Types:** `config/pending` is an Array in its file and a bitmask in C;
  `state/buttonevent` UInt32 in its file and Int32 in C. `attr/zonetype` is public in its
  file and hidden by C (`device.cpp:2390`); `config/hostflags` and `enrolled` RW in their
  files and refused on PUT by C (`rest_sensors.cpp:758`).

## 2. What deCONZ v2 does by an item's name

Each found, with its evidence, by a read of deCONZ v2's REST plugin; where it goes:
**schema**, a key of the item files; **behaviour**, a module's own, on the model's events;
**drop**.

| What | Items | deCONZ v2 | Goes |
| --- | --- | --- | --- |
| time's format | lastupdated, lastcheckin (UTC, ms, no Z); lastannounced, lastset, utc, lastchange/time (UTC, s, Z); lastseen (UTC, min, Z); sunrise, sunset (UTC, s, no Z); the rest local, s | `resource.cpp:1086-1112` | schema |
| an unset time | `state/lastupdated` of a sensor `"none"` | `rest_sensors.cpp:2792` | schema (the default) |
| pushed when set, not only changed | buttonevent, rotaryevent; a rule's `dx` on lastupdated, lastannounced, localtime | `resource.cpp:438,500`; `rest_rules.cpp:1124` | schema |
| stamped by others | `state/lastupdated` when any `state/*` is set, once a frame | `de_web_plugin.cpp:1192` | schema (on lastupdated) |
| shown as a name | 0xFF, 0xFFFF of the startup and onlevel items as `"previous"`, both ways | `rest_lights.cpp:351-354,529,1959` | schema |
| enumerations | alert, swingmode, fanmode, preset, mode, temperaturemeasurement, controlsequence, lastchange/source, armstate: tables in C | `rest_sensors.cpp:995,1297,1521,1750,1820-1844` | schema (`values`) |
| a bitmap as names | `config/pending` | `rest_sensors.cpp:2771` | schema |
| a pattern | `config/group`, lat, long | `resource.cpp:1969`, `rest_sensors.cpp:948` | schema |
| hex | `attr/nwkaddress` as `0x%04X` | `resource.cpp:1991` | schema |
| hidden | GP items, lat, long, lastcheckin, zonetype, extaddress, otaversion, nwkaddress by `setIsPublic(false)` | `device.cpp:856,2357-2426` | schema (`public`) |
| not kept, or reset when loaded | presence (reset), `config/reachable` (false), `config/pending` (not loaded), `attr/mode` when scenes | `database.cpp:7223`, `device_ddf_init.cpp:262`, `sensor.cpp:556-568` | schema |
| one value of several items | `state/x`,`y` as `xy`; orientation; `cap/color/xy/*`; the startup xy | `rest_lights.cpp:488-576`, `rest_sensors.cpp:2802-2840` | schema: one item of an array type |
| a JSON text shown as JSON | `state/gradient`, `config/schedule` | `rest_lights.cpp:355`, `rest_sensors.cpp:2786` | schema: a datatype |
| a scale | `cap/bri/min_dim_level` ÷ 1000 | `rest_lights.cpp:349` | schema |
| reachability | `state/reachable`, `config/reachable` follow the device | `device.cpp:895` | behaviour: `device` |
| from the lights | groups' any_on, all_on | `rest_lights.cpp:4057` | behaviour: `group` |
| groups and bindings | `config/group` | `device_ddf_init.cpp:269` | behaviour: `group` |
| derived | dark, daylight from lightlevel and its thresholds; presence, vibration back after `config/duration`; temperature, humidity moved by a client's `config/offset` | `rest_sensors.cpp:2133,2343,2893` | behaviour: a sensor's; the last two built 2026-12-02 in `device` (`device_sensor.c`) |
| the alarm system | armstate onto keypads; presence, vibration, open, buttonevent, on as triggers | `alarm_system_event_handler.cpp:135,161` | behaviour: `alarm` |
| rules | a sensor with `config/on` false triggers none; localtime's comparisons; `ddx` | `rest_rules.cpp:1023,1057,1146` | behaviour: `rule` |
| the store's pacing | by prefix, 600 or 1800 s | `database.cpp:7308` | behaviour: `keep` |
| the lights' and groups' shapes | effects, gradient styles as names; groups' fields | `rest_lights.cpp:400-485`, `rest_groups.cpp:1879` | REST's resource modules |
| deCONZ v2 only | the history API, polling by name, Z added on load, `attr/id`'s deCONZ v2 value | `database.cpp:2693`, `poll_manager.cpp:95-442` | drop |
| deCONZ v2's API version 1 | top-level ctmin and ctmax beside `capabilities.color.ct` | `rest_lights.cpp:374-380` | kept, as G4 asks of version 1 (2026-11-29) |

## 3. What the scripts set

Every parse function of deCONZ v2's DDFs that has a script, 5 795 of them (326 distinct
script and datatype pairs), joined to its item's datatype and run against the JS corpus'
18 hosts (`test/fixtures/js/README.md`), a local script outside the tree. The
hosts are made up, so a kind of value a host alone gives (a string into a UInt8) says
nothing; the cases below are those real attributes give, found from the attribute each
`Item.val = Attr.val` copies.

| Into | From | Where |
| --- | --- | --- |
| Bool | a number | a bitmap or an enum copied: `state/presence` from occupancy (0x0406/0x0000, 27 DDFs), `config/locked` from keypad lockout (0x0204/0x0001, 11), `state/on` from running state (0x0201/0x0029, 6) |
| an integer | a fraction | `Attr.val / 10` into `state/power`, `voltage`, `consumption`; `254 * Attr.val / 100` into `state/bri`; `state/lux` |
| String | a number | `attr/swversion` from the application version (0x0000/0x0001, 10 DDFs), `state/errorcode` (5) |
| String | a bool | `state/windowopen` in one DDF, its script's slip |

None copies a ZCL boolean into a number item; none sets a real string into a number or a
Bool item.

The other values the rules see, checked the same day:
- **Defaults and static values**, of the item files and of every DDF item: 37 the rules
  refuse, all but two refused by deCONZ v2's Qt setter too (hex texts such as `"0xfeff"`,
  which `toInt` reads in base 10; thermostats' setpoints of 0 below their ranges). The two:
  `config/sensitivity`'s `"1"` in two DDFs (frient MOSZB-153, a Tuya radar), which Qt read
  as 1; a DDF's default as text of a number or a Bool is therefore read as a kept row's
  text is.
- **Kept rows**: the bench's zll.db, read only, its 117 `resource_items` rows of 29 items:
  none refused, but for its 20 times (lastseen, lastannounced, lastupdated), not served
  until 2026-11-24 and each read since. A row refused is counted (`keptRefused`).
- **Requests**: a `/devices` write's values go through the same setter, so a string into a
  Bool or a number, a bool into an integer, a value past a datatype or a range is refused
  there now, where deCONZ v2's Qt took it.

## 4. p4's rules

**A definition** is read from the item files into the model's table at start (the files
read by the layer above the model, which hands the model its definitions; the model reads no
DDF). An item points at its definition. Nothing in `src/` names an item but to find it.

**The files, fixed from deCONZ v2's** (each a commit of `devices/generic/items/`), so that
what deCONZ v2 checks at run time stands, its C descriptor's datatype and range winning over
an item file's for an item it knows (deCONZ v2 reads a file's only for an item it lacks, and
never its range, `ddf-fixes.md`):
- the descriptor table's ranges written in: humidity, pressure, speed, temperature, their
  `_bis`, `config/color/gradient/pixel_count`; `config/coolsetpoint` to 700..3500 and
  `config/temperature` to −27315..32767, as deCONZ v2 checks them. Those of items with no
  file (the alarm system's delays, `sunriseoffset`, `sunsetoffset`,
  `state/floortemperature`, no DDF naming any) come with the files of their behaviours.
- the C datatypes written in: `config/temperature`, `state/moisture` Int16;
  `state/buttonevent`, `state/gesture` Int32; `config/speed` Int8; `config/hostflags`
  UInt32; `config/pending` UInt16 (a bitmask, which REST shows as names); `cap/color/effects`
  UInt64.
- deCONZ v2's time formats written in, each time item's `format` (`YYYY-MM-DDThh:mm:ss.sss`,
  `YYYY-MM-DDThh:mm:ssZ`, `YYYY-MM-DDThh:mmZ` or `YYYY-MM-DDThh:mm:ss`) and `zone` (`UTC`,
  which a Z says too; none, local time): lastupdated and lastcheckin to the millisecond,
  UTC, no Z; lastannounced, lastset, utc to the second with Z; lastseen to the minute with
  Z; localtime local. `config_lastchange_time_item.json` gets none: its id,
  `config/lastchange_time`, is not deCONZ v2's C name, `config/lastchange/time`, and it gives
  a number's eval; no DDF names it.
- what deCONZ v2 does not keep: `state/presence` `"keep": false`, `attr/mode`
  `"keep.except": [1]` (scenes mode), as `DB_StoreSubDeviceItem` skips them by name; an
  item not kept is not read back from a row either.
- `attr/extaddress` (UInt64) and `attr/nwkaddress` (UInt16) added, both not public, as
  deCONZ v2's C descriptors and `Device` have them and no file of deCONZ v2's does.
- The 12 ranges of the files deCONZ v2 never checked are checked now: of them six narrower
  than the datatype, `config/controlsequence` 0..5, `config/detectionrange` 0..600,
  `config/volume` 0..2, `state/bri` 0..254, `state/lift`, `state/tilt` 0..100,
  `state/tiltangle` 0..360; a device's value outside one is refused, as an item's script
  refused, and logged.

**What a script sets** (`Item.val = …`):
- **Bool**: a bool; a number, true when not 0; NaN, a string refused.
- **An integer** (UInt8 to Int64): a number, rounded to the nearest, a half away from zero;
  refused when not finite, outside its datatype or its range; a bool, a string refused.
- **Double**: a finite number; else refused.
- **String**: a string, ASCII spaces off both ends (devices pad them); a number as p4's
  JSON writes it, its shortest digits in fixed notation (`32`, `0.5`, `100000000`); a bool
  as `true` or `false`; longer than p4 keeps it, refused.
- **A time**: a string of ISO 8601's extended format (`DcTime_Parse`, `src/base/dc_time.h`),
  read as milliseconds since 1970: a date, then optionally the hour, minutes, seconds and a
  fraction, then optionally Z or an offset; one with no zone UTC, as deCONZ v2 added the Z on
  load; after 1970; a number, a bool refused, as deCONZ v2's setter refused them. Held as the
  milliseconds; written in its format, to a client, a kept row and a script reading it
  back. A time of local time is not served yet: p4 knows no offset, and writing it as UTC
  would change what a client sees once it does. deCONZ v2's parser differs: it read a
  fraction's digits as milliseconds whatever their count (`.5` 5 ms), refused an offset,
  and read a time with no zone in local time. No DDF's script sets a time (§3).

**What stamps a time** is its item file's `stamp`, the device layer's on that event
(`src/device/device_stamp.c`), the wall clock's time to the millisecond:
- `heard`, `attr/lastseen`'s: a frame of a profile other than the device profile's, or a
  MAC Data Request, as deCONZ v2's `rx()` takes them; at most once its `stamp.interval`
  (60 s), deCONZ v2's `gwLightLastSeenInterval`, whose `config/lightlastseeninterval` sets it
  later;
- `announced`, `attr/lastannounced`'s: the device's Device_annce, on each sub-device, as
  deCONZ v2's `zdp_handlers.cpp` stamps it;
- `state`, `state/lastupdated`'s: a frame whose parse functions set a `state/` item of the
  sub-device, once a frame, changed or not, as deCONZ v2's `de_web_plugin.cpp` stamps it.

A stamp is no change event: it is not logged (deCONZ v2 logs none), and comes to WebSocket
clients when the item events do. It is kept as deCONZ v2 keeps it: `announced` and `state`
stamps as any item set, `heard` ones (lastseen) only with their sub-device's other rows or
at the stop, as deCONZ v2's `prevent flooding database writes` leaves them. `state/lastcheckin` (Poll Control), `state/utc`, `localtime`, `lastset` (the `time`
parse function), `sunrise`, `sunset` (the daylight timer) come with what sets them.

`ModelItem_Set` (`src/model/model_item.h`) holds them; the device layer hands it a
script's value (`DeviceParse_Set`) and reads one back to a script as deCONZ v2's
`DJS_GetItemVal` does (`DeviceParse_Get`); a kept row's text is read back by
`ModelItem_SetText`. `test/tools/item_rules.py` states them apart from the C, and
`unit.model_item` holds the C to it (`test/fixtures/items/`). A matchexpr's result is
true as JavaScript's ToBoolean takes it.

**An item's range** is its definition's, from its file, or narrower where its DDF says so
for a device: 40 DDF items do (a Tuya radar's `config/sensitivity` 1..9, a Xiaomi
`config/detectionrange` 25..600), which deCONZ v2 never checked either.

Where deCONZ v2 differs (Qt's): a number outside an Int's datatype kept its low 32 bits; a
string `"0"` or `"false"` into a Bool was false; 100000 into a String was `"1e+05"`. None
of these is in §3.

**What a request sets** (REST): the JSON's own type the item's, an integer whole, and in its
range, its `values` or its pattern; anything else refused. When deCONZ v2's PUT handlers are read
for each resource (`http-parity.md`), a rule is loosened only where a client relies on what
deCONZ v2 took.

**What is written**: by p4's JSON writer from the item's type and its schema keys.

## 5. What `src/` still names, 2026-11-24

Step 5 is done when nothing in `src/` names an item but to find it. Each name left in `src/`,
and where it goes:

| Where | Items | What it does | Goes |
| --- | --- | --- | --- |
| `device_parse.c`, a matchexpr's `R.item()` | `attr/manufacturername`, `modelid`, `uniqueid`, `extaddress`, `nwkaddress`, `otaversion`, `zonetype`, `ddf_policy`, `ddf_hash`, `state/reachable`, `cap/sleeper` | the device's identity read before it has resources, as deCONZ v2's `Device` holds them | done 2026-11-24: the device's own resource (§6), its items named by `devices/generic/resources/device.json`, which `R.item()` reads |
| `model_restore.c`, what is kept | `state/presence`, `attr/mode` in scenes mode, `config/group` | not kept, or the device save's | done 2026-11-24: presence and attr/mode by their files' `keep` and `keep.except` (§4); `config/group` stays the group behaviour's, found by name, kept with the device (step 6) |
| `model_keep.c`, the device's rows | `attr/manufacturername`, `modelid`, `config/group`, `attr/zonetype`, `otaversion` | the rows deCONZ v2's device save writes | step 6, with the move to `keep`; from the same `device` key |
| `model.c`, atoms | `config/group`, `attr/zonetype`, `attr/otaversion` | found once for the above | goes with them; `config/group` stays a behaviour's (`group`) |
| `rest_devices.c` | `attr/id`, `state/lastupdated` skipped; `attr/lastannounced`, `lastseen`, `name`, `swversion` at the top | deCONZ v2's `/devices` shape | stays: REST's resource module (§2), finding them |
| `stats_json.c` | 30 `state/` and `config/` items | what the page's device table shows | stays: the page's choice, finding them |
| `rest_lights.c` | the startup, onlevel and dim level items, `state/x` and `y`, `cap/color/*`, `cap/alert/trigger_effect`, `cap/groups/not_supported` | deCONZ v2's forms of `lightToMap` (§2) | stays: REST's resource module, finding them, until the schema holds "previous", the scale and the pair (§2) |
| `api_write_light.c` | `state/on`, `bri`, `ct`, `effect`, `config/*/execute_if_off`, `cap/color/*`, `cap/bri/move_with_onoff`, `cap/on/off_with_effect` | deCONZ v2's checks of `setLightState` before a command is chosen | stays: the light's write, finding them (2026-11-29) |
| `device.c`, `device_sensor.c` | `state/presence`, `state/vibration`, `config/duration`, `config/offset`, `state/temperature`, `state/humidity`, the type `ZHAThermostat` | deCONZ v2's sensor behaviour by name (§2): back to false after the duration, moved by the offset | stays: a sensor's behaviour, finding them, its atoms added once |
| none | the time items | served from their files' `format` and `zone`, stamped on the event their `stamp` names (§4), 2026-11-24 | done |

## 6. Decided

- **p4 keeps its own copy of the item files**, `devices/generic/items/`, from deCONZ v2's at
  d35ca41c, built into the program as the generic commands are; it is fixed and grows its
  keys there. The owner, 2026-11-23: "yes own copy for now".
- **Times: what a client sees does not change; inside, a time is compact**, a number, and
  each item's file says how it is written. The owner, 2026-11-23: "for clients there should
  be no visible change, internally we should aim for compact time stamps".
- **A request's value is held to the item's rules now** (§4), not to deCONZ v2's Qt setter's;
  each resource's handlers, when read, loosen a rule only where a client needs it. The owner,
  2026-11-24, choosing "Strict now" over deCONZ v2's leniency.
- **The ranges deCONZ v2 never checked are checked**, as a group: the 12 of the files and the
  40 a DDF narrows for a device; a DDF whose range is wrong is fixed in the DDF. The owner,
  2026-11-24, choosing "Keep, as a group".
- **A device is a resource, its sub-devices resources nested in it**, the device's own
  items (its identity a matchexpr reads before it has sub-devices) its own, from their
  item files, as deCONZ v2's `Device` is a resource. The owner, 2026-11-24, choosing it over
  an item file naming a device field: "(b) is that I like most, basically a device + sub
  device are nested Resources". Later, perhaps: items that cascade, a sub-device taking
  an item of the device rather than holding a copy of its own; the owner: "In past
  community developer discussions we also thought about having cascade items, so there
  aren't so many duplicates, but this hasn't happend in legacy deCONZ might be good to
  have this in future".

  Built 2026-11-24, a first step: the device's own items, those of deCONZ v2's `Device`
  (`device.cpp`'s constructor), are named by `devices/generic/resources/device.json`, each
  with the `source` it mirrors of the device's fields: `reachable`, `sleeper`, `ieee` (all
  64 bits, as deCONZ v2's UInt64 holds them, signed), `nwk`, `uniqueid`, `manufacturer`,
  `model`, `otaversion`, `zonetype` (none unless the device has a zone type or serves IAS
  Zone, as deCONZ v2 adds the item); one with none takes its item file's default
  (`attr/ddf_policy`'s `latest_prefer_stable`). Each device slot has its block of them
  (`src/model/model_device.c`), apart from the sub-devices' pools, so a device leaving
  moves none. The fields stay the truth, the items the model's view of them, set from them
  at the end of each of the device layer's entry points (`Device_SyncAll`), so that a
  matchexpr and REST's `/devices` (its manufacturername, modelid, uniqueid and
  ddf_policy) read them current. The fields stay because deCONZ v2 fills its `Device`'s
  manufacturer and model from Basic's attribute values or its sub-devices', never through
  an item's parse script (`device.cpp`, `DEV_BasicClusterStateHandler`): the interview
  reads them as deCONZ v2 does (`interview-parity.md`), and the network keeps the addresses.


## 7. Cascade: a sub-device's item from its device (proposed)

The owner, 2026-11-25: "the state reachable is quite important, from my wish list this is
one where I'd like a cascade, the sub resources don't really need that item but should get
the value directly from the parent (device resource), so the way to do it would be to mark
various items cascade on the device resoure and unless a sub resoource in a ddf is
specifying the item it can be queried from the parent resource, I'm not sure whats the
best approach yet so we have to plan first". And in past community discussions: "cascade
items, so there aren't so many duplicates" (2026-11-24, §6).

**What deCONZ v2 does.** `DEV_CheckReachable` (`device.cpp`) copies the device's
`state/reachable` into each sub-device on every change: into its `config/reachable` when it
has one (a sensor), else its `state/reachable` (a light), and marks it to be stored. Of
deCONZ v2's 761 DDF files, 235 list `state/reachable` and 393 `config/reachable` in their
sub-devices, none of them with a parse or read function of its own: the item is listed so
that the copy has somewhere to go. p4 has the device's own `state/reachable`
(`devices/generic/resources/device.json`, source `reachable`), and copies it nowhere: a
light's own is what its kept row last held.

**The two ways.**

| | A copy, as deCONZ v2 | A cascade, by reference |
| --- | --- | --- |
| How | the device layer writes the device's value into each sub-device's item of that name when it changes | the sub-device's item has no value of its own: every read of it reads the device's |
| A sub-device that does not list it | has none, as in deCONZ v2 | has it all the same, from its device |
| Kept in zll.db | a row per sub-device, as deCONZ v2 writes | the device's own row only (`dev_resource_items`) |
| Readers to change | none | every one that walks a sub-device's items by index (about ten files: REST, the keep, the parse, the page's stats) through one accessor |
| An event of a change | one per sub-device, each its own item's | the device's one change, told for each sub-device that shows it |

**Proposed: the cascade, as the owner wishes**, in four parts:

1. `device.json` marks an item `"cascade"`, and names what it is called in a sub-device by
   its REST face, as deCONZ v2's copy does: `state/reachable` as `config/reachable` in a
   `/sensors` sub-device, as itself in a `/lights` one.
2. A sub-device's item of a cascaded name whose DDF gives it no source of its own (no
   parse, read or write function, not static) is a reference: it holds no value, and reads,
   lists and REST answers give the device's. One with a source of its own keeps it, as the
   owner said ("unless a sub resoource in a ddf is specifying the item").
3. A sub-device that does not list the item gets it from its device wherever its items are
   shown: `/lights` already adds the device's items it lacks (`rest_lights.c`); `/sensors`
   will. A script's `R.item(name)` of a cascaded name reads the device's.
4. The keep writes no row for a reference; restoring sets the device's item, not the
   sub-device's. A change of the device's item is told once per sub-device that shows it,
   when the event stream comes (`lights-plan.md` step 4).

**For the owner:**

- the cascade (proposed) or deCONZ v2's copy;
- the names a cascaded item takes, by REST face (`state/reachable` as `config/reachable`
  in sensors), in `device.json` or fixed in the code;
- which items cascade first: proposed `state/reachable`; candidates after it
  `attr/lastseen`, `attr/lastannounced` and `attr/swversion`, which are the device's in
  truth and which deCONZ v2 keeps per sub-device;
- whether a reference writes deCONZ v2's per-sub-device row too, so that deCONZ v2 started on
  the file again finds it: proposed no, as deCONZ v2's `DEV_CheckReachable` sets the value
  again at its start.

**Decided**, the owner, 2026-11-26: by reference ("By reference"); the names a cascaded
item takes in a light and a sensor fixed in the code ("Fixed in the code"); cascaded first
`state/reachable`, `attr/lastseen`, `attr/lastannounced` and `attr/swversion`; no row of
deCONZ v2's per sub-device for a reference ("No").

So, as built:

- The device's own resource (`device.json`) holds the four items; the model's table of
  cascaded names says what each is called in a `/lights` and a `/sensors` sub-device
  (`state/reachable` as `config/reachable` in a sensor).
- A sub-device's item of a cascaded name whose DDF gives it no source of its own is a
  reference: it holds no value, and every read gives the device's. Neither the parse, a
  read nor a stamp sets it; a kept row of it seeds the device's item when that has none,
  and no row is written of it.
- One whose DDF gives it a source (`attr/swversion`'s parse of Basic) keeps its own value,
  and each set of it sets the device's too, so the other sub-devices read it.
- A sub-device that lists no item of a cascaded name shows the device's wherever its items
  are shown.
