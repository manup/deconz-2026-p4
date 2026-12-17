# homebridge-deconz on p4

The owner, 2026-11-30: "imho these are all things which we can add, lets make a plan for it
and as usual iterate on it with golden rules reviews and bench tests".

homebridge-deconz brings a deCONZ gateway's lights, sensors and groups into Apple's
HomeKit. **After reading** you know what it calls, what each gap does to it, which document
owns each gap, and the order in which the gaps are closed and tried on the bench.

This plan owns the order alone. Each gap, its deCONZ v2 behaviour, what p4 proposes of it
and the owner's decisions stay in the document §2 names.

## 1. What homebridge-deconz calls

The plugin is read at `0d82ea5`, its client library hb-deconz-tools at `c123caf`, deCONZ
v2's REST plugin at `a4c17adf`. The plugin sends no `vnd.ddel` Accept, so deCONZ v2 answers
it in API version 1, as p4 does.

| The plugin | p4 today | To the plugin |
| --- | --- | --- |
| `GET /api/config` with no API key, for a configured host every 60 s until it answers: `apiversion`, `bridgeid` of 16 hex digits starting `00212E`, `devicename`, `name` and `swversion`, all strings (`Discovery.js`) | the basic config (step 1) | works |
| The first poll, `GET /api/<apikey>`: its `config`'s `fwversion` read with `.slice()` before any accessory is made (`Gateway.js:381`) | `fwversion` (step 1) | works |
| Every later poll, `GET /config`: `fwversion` `"0x00000000"` taken for "not ready", the poll stopped; `whitelist` missing taken for error 1 | `fwversion` of the radio, `whitelist` `{}` (step 1) | works |
| The later polls' `GET /resourcelinks`, and its migration link's GET, POST, PUT and DELETE, outside any `try` | served | works |
| `PUT /config {"unlock": 60}`, `POST /api` | works | |
| The full state at the first poll and after an `added` or `deleted` event, `/alarmsystems` with it; then `/config`, `/lights`, `/sensors`, `/resourcelinks`, `/groups` when groups are shown, `/schedules` when schedules are | works | |
| The WebSocket on `websocketport`: `changed` with `state`, `config` or `attr`, `added`, `deleted` | works | |
| `PUT /lights/<id>/state` with any of `on`, `bri`, `bri_inc`, `ct`, `xy`, `hue`, `sat`, `effect`, `colorloopspeed`, `alert`, `transitiontime` in one call; a scene's recall | works | |
| `PUT /groups/<id>/action`, a light's keys in one call | every key, each command made with the first light offered it (step 2) | works |
| `PUT /lights/<id>/config {color: {execute_if_off: true}}` from Adaptive Lighting while the light is off, where its DDF lists the item | served (step 3) | works |
| `{bri, ct}` or `{bri, xy}` at once, from HomeKit's scenes, colour changes and Adaptive Lighting | IKEA bulbs end at bri 3 to 5 (`groups-plan.md` §4.4); the plugin sends `transitiontime` 0 only to a light with `capabilities.transition_block` | **degrades** |
| `PUT /sensors/<id>/config` of thermostats, locks, purifiers, motion and temperature sensors; `…/state` `flag` and `status` | works where the DDF writes the item; a presence's `duration` and an offset at once step 9, a lock's `lock` built (step 9, not tried on air); a model's own C missing (`release-plan.md` §2) | **degrades** for those devices |
| A covering: `PUT …/state` `stop`, `lift`, `open` (ubisys); Aqara's `lumi.curtain.acn002` also `lift_inc` and `PUT …/config {speed}` | built (step 4), not tried on air; Aqara's `lumi.curtain.acn002` serves no Window Covering, so its `lift`, `open` and `stop` are refused and its `lift_inc` steps 400; its `config/speed` written | **degrades**: built, not tried on air; the ubisys and IKEA blinds take every call |
| A siren: `PUT …/state` `alert` `blink`, `select` or `lselect` with `ontime`, `none` to stop | built (step 4), not tried on air | **degrades**: built, not tried on air |
| `GET /devices/<uniqueid>/state/buttonevent/introspect` of each `ZHASwitch` | served from the DDF's `buttonevents` (step 6) | **degrades**: a switch whose DDF lists none (81 of 98) and whose model is not in the plugin's own table shows no buttons |
| With no host configured, SSDP and phoscon.de every 300 s: an SSDP answer kept by its `GWID.phoscon.de`, a host kept only if `/description.xml` answers | SSDP and `/description.xml` (step 5); phoscon.de not | works on a LAN, by SSDP |
| `/alarmsystems/<id>` and its arm and disarm | served (step 7) | works |
| `GET /devices/<mac>/ddf` when an accessory is first added | 404, caught | a log line |
| `DELETE /config/whitelist/<apikey>` at its reset, every error swallowed; `POST /config/restartapp` when the user asks | error 4 | unused unless asked |
| `PUT /lights/<id> {name}`; `capabilities` events; `scene-called` | the name served (2026-12-01, for the web app); the events not sent | **unused**: the name write is commented out, the events are read by nothing |

## 2. Who owns each gap

| Gap | Owner |
| --- | --- |
| The basic config, `devicename`, `fwversion`, `bridgeid` kept | `release-plan.md` §1.6, `http-plan.md` §7 step 7 |
| A group's colour | `groups-plan.md` step 3 and §3, `release-plan.md` §1.1 |
| `{bri, ct}` on IKEA bulbs | `groups-plan.md` §4.4, open |
| A light's config, a light's name | `lights-plan.md` step 6, `release-plan.md` §1.1 |
| Sensors' writes per device | step 9; `release-plan.md` §2, `sensors-plan.md` §5 |
| Coverings and sirens | `lights-plan.md` step 7, `ddf-commands.md`, `release-plan.md` §2 |
| Introspect | `release-plan.md` §1.2 (the compiler's `buttonevents`) and §4 |
| Discovery | `release-plan.md` §1.7, `http-plan.md` §7 |
| `/alarmsystems` | `alarm-plan.md` |
| `/devices/<mac>/ddf` | `release-plan.md` §4 |
| `DELETE /config/whitelist/<apikey>`, `POST /config/restartapp` | `release-plan.md` §1.5 and §4 |
| `capabilities` events, `scene-called` | `http-parity.md`, `groups-plan.md` step 5 |
| `/groups/0`'s action | `groups-plan.md` §4.2: an error, not built |
| HTTPS | `release-plan.md` §4 |

## 3. Steps

Each step ends with its suites green in the three builds, its parity rows, its page in
`docs/api/`, and a sub-agent's golden-rules review. It is then tried on the bench against p4
on 5037 with the plugin's own client, hb-deconz-tools' `deconz` command:

- **The client.** Installed by `npm install --ignore-scripts` at the pinned versions into
  the scratchpad (the owner, 2026-11-30, `AGENTS.local.md`). It is run with `HOME` in the
  scratchpad and the owner's test API key, and its output is checked, never its keys.
- **Links.** A read of the links leaves each link's `owner` out, as it is an API key.
- **The bench's rules** (`AGENTS.local.md`). The zll.db is copied first where a step writes
  rows, and phoscon-zbstack-41 is told before and after the build is swapped. A light's
  state is read first and set back after.

Steps:

0. **`feature/resourcelinks` on main**, at the owner's word. *Done 2026-11-30.*
1. **Connect** (blocks). *Built 2026-11-30.*
   - The basic config to a caller without a known API key, `devicename` the radio's name
     from p4's setup, the kept `bridgeid`.
   - `fwversion` from the firmware's `NCP_VERSION` text, read by a minimal parser beside
     `zigbee_rcp`'s names of the radio (`unit.zigbee_rcp`: each board's text, a text of no
     version), carried in the network's state; the version logged when the network is up.
   - Suites: `unit.rest_config`, and `integration.rest_actor` with the plugin's checks as
     cases: `Discovery.js`'s fields; no `UTC` and no `whitelist` without a known API key;
     `fwversion` a string of 10 octets; `whitelist` and `websocketport` with one.
   - If the core's identity reaches REST by a new message, the architecture's figure is
     redrawn.
   - Bench, which passes when the plugin's checks pass on the bench's answers:
     - `deconz config` exits 0 with the bench's bridge id;
     - `get /config` shows the stick's `fwversion` and `devicename`;
     - `eventlog` shows a bulb's `changed` event.
   - On the bench (6d54e39, 2026-11-30): `deconz config` exits 0 with bridge id
     `00212EFFFF0E212E` and `ConBee II`; `/config`'s `fwversion` `0x03010000`, phoscon-rcp
     0.3.1; `eventlog` showed the plug's and the light sensor's `changed` events.
2. **Groups** (degrades). *Built 2026-11-30.* The action takes deCONZ v2's other keys, each a command p4 has:
   `hue`, `sat`, `xy`, `ct_inc`, `bri_inc`, `alert`, `effect`, `colorloopspeed`
   (`unit.rest_groups`, `unit.model`, `unit.group`).
   - Bench, a group of lights 5, 6 and 8, made and deleted after. Light 8's Add Group is
     checked first, as it answers Get Group Membership with UNSUP_COMMAND.
   - The plugin's keys: light 8 for `xy`, `hue` and `effect`, bulbs 5 and 6 for `bri_inc`
     and `alert`.
   - Passes when each answer is a success and each bulb reports the value asked.
   - On the bench (e8231cc, 2026-11-30): group 4 of lights 5, 6 and 8, made and deleted; `xy`
     made with light 8, the IKEA colour temperature bulbs taking it too; `bri_inc` -40 on all
     three, 184 to 144; `ct_inc` +30, light 5 383 to 413, light 6 at its 454; `alert`
     answered; `hue`, `sat` and the colour loop left out, no member offering them. HomeKit's
     `on`, `bri` and `xy` at once: the colour taken, the brightness not, the xy stopping the
     level's move (`groups-plan.md` §4.4, open). The lights set back after.
3. **A light's config** (degrades). *Built 2026-11-30.* `PUT /lights/<id>/config` through each item's DDF
   `write`, as `/sensors`' config is written (`unit.api_write_light_config`).
   - Bench: light 8's `color.execute_if_off` set and set back.
   - Passes when the success and the `config` event show the value and the light reads it
     back.
   - On the bench (285527c, 2026-11-30): light 8's `color.execute_if_off` set true, the
     attribute written and read back; light 8 switched off took `xy` [0.3, 0.3] and came back
     on in it, as Adaptive Lighting needs; then its colour and `execute_if_off` set back.
4. **Coverings and sirens** (degrades). *Built 2026-11-30, not tried on air.* Generic
   commands for Window Covering's open, close, stop, lift and tilt and IAS WD's Start
   Warning, the siren's offered only to an endpoint that serves IAS WD (a command's
   `clusters`), and a light's state keys for each as deCONZ v2 takes them (`ddf-commands.md`,
   `unit.model`, `unit.api_write_covering`). `lift_inc` other than 0 and the models' own C
   are not built (`release-plan.md` §2).
   - **Open**: simulated devices of `testing.md` §2 for a covering and an IAS WD siren; the
     bench has neither.
5. **Discovery** (degrades). SSDP and `/description.xml` as an actor of their own
   (`integration.discovery`, new). The actor goes into the architecture's figure and its
   page, and `all.py --check` passes.
   - Bench: `deconz discover --stealth`, SSDP alone.
   - Passes when it finds the bench's bridge id at its address.
   - **Built 2026-11-30** (`integration.discovery`, `unit.discovery_ssdp`). On the bench the plugin's
     own SSDP client, its M-SEARCH sent to p4's address, and its `config()` and `description()` accept
     p4. The bench Mac gives the p4 binary no multicast (macOS's Local Network permission, per
     program), so the M-SEARCH to the group was not tried. The owner, 2026-11-30: "if the current
     state is enough for home bridge-deconz can discover our project with it, that's good enough for
     the prototype".
6. **Switches' introspect** (degrades): the DDF compiler keeps a sub-device's
   `buttonevents`, and `GET /devices/<uniqueid>/<item>/introspect` answers from them and the
   item's definition, as deCONZ v2's first way does; its second, `button_maps.json`, is not
   read (`release-plan.md` §1.2, the owner, 2026-11-30), so a switch whose DDF lists no
   `buttonevents` (81 of the 98 switch DDFs) shows no buttons.
   - **Built 2026-12-01** (`unit.model` introspect, `unit.ddf_compile`, `unit.rest`,
     `integration.rest_actor`). The bench has no switch: there the motion sensor's items answered
     deCONZ v2's shapes, a switch's buttons only in `unit.model`.
   - Bench: a paired switch's `state/buttonevent`.
   - Passes when its buttons and values match its DDF.
7. **Alarm systems** (degrades). Planned in `alarm-plan.md` (2026-12-01), built as it says on
   `feature/alarmsystems` (2026-12-01).
8. **The rest, as parity**, each in its owner's order: a light's name,
   `DELETE /config/whitelist/<apikey>`, `restartapp`, `/devices/<mac>/ddf`, `capabilities`
   and `scene-called` events, HTTPS.
9. **Sensors' writes** (degrades), generic for every DDF, as deCONZ v2 does them in C apart
   from any one model. The owner, 2026-12-02: "ok lets do item 2., as usual with reviews using
   golden rules by a sub agent, no device specif code in C code base". The plugin writes
   `heatsetpoint`, `mode`, `offset`, `displayflipped`, `locked`, `lock`, `sensitivity`,
   `duration` or `delay`, `detectionrange`, `resetpresence`, `filterlifetime` and `speed`; every
   DDF of the corpus that has one of them writes it but for three:
   - **A presence back to false.** `state/presence` or `state/vibration` set true, with
     `config/duration` above 0: false again `duration` seconds after the last true, as deCONZ
     v2's `durationDue`. Ten DDFs keep `duration` and write none of it (TRÅDFRI motion, Tuya's
     TS0202, Aqara's RTCGQ11LM among them), so their sensors report presence alone and stay
     present today. deCONZ v2's range of 1 to 60 for the TRÅDFRI motion sensor alone is left out.
     **Built 2026-12-02** (`unit.model` duration reset, `sim.model` presence back to false): in the
     device layer, which the core turns with the time (`device_sensor.c`), armed once a frame's
     items are all set; a vibration set back for every device, and one given back true from
     zll.db a duration after the start, both where deCONZ v2 does not (`http-parity.md`, /sensors).
   - **An offset at once.** `config/offset` changed: its difference added to `state/temperature`
     and `state/humidity` as they stand, as deCONZ v2 does, the DDF's parse adding it to the
     next report. **Built 2026-12-02** (`unit.model` offset at once, `sim.model` offset): in the
     device layer's setter of a client's value (`Device_SetItem`), so a rule's write moves them
     too, the humidity held within its item's range; a `ZHAThermostat`'s moves nothing, as deCONZ
     v2's branch of the type.
   - **A door lock.** `config/lock` by generic commands `lock` and `unlock`, Door Lock's Lock Door
     and Unlock Door, offered where Door Lock is served; both lock DDFs parse the item and write
     none of it. *Built 2026-12-02, not tried on air* (`unit.model` lock commands,
     `unit.rest_sensors` writes, `sim.model` lock, a simulated HC-SLM-1): the key's own name,
     where the DDF writes none of the item, asks the command, sent once, `config/lock` as Lock
     State reports it; a lock that serves no Door Lock answered 608.
   - `mode` of the Legrand cable outlet and the Wiser iTRV, which their DDFs do not write, waits
     for a DDF's write or a quirk, as every model's own code does (`release-plan.md` §2).
   - Bench: the bench has no sensor of the ten and no lock; each held by the sim, the SML001's
     presence unchanged.
   - On the bench (33186e8, 2026-12-02): the lumi.sensor_ht's offset set to 100 moved its temperature
     2090 to 2190 at once, its `lastupdated` as it was, and set back to 0, 2090 again; the SML001, which
     keeps no duration, unchanged.

After step 1 the plugin connects and drives lights and sensors. After step 2 it drives
groups, after step 4 coverings and sirens.

Homebridge itself is run against p4 after step 2, as the owner allowed. In that run:
- its host is configured, so it never asks phoscon.de;
- its Search is not used, as it opens joining;
- the zll.db is copied first, and the API key and link it makes are removed after.

On the bench (a0e5bf5, 2026-12-01), Homebridge 2.5.1 with the plugin at `0d82ea5`, its host
`127.0.0.1:5037`, stealth, HAP bound to loopback and left unpaired, its characteristics
written through HAP's insecure mode:
- It took an API key by `POST /api`, made its migration link, and exposed 8 accessories for
  10 devices (15 resources) with no expose error; the WebSocket's `changed` events reached
  them. Each light's `/devices/<mac>/ddf` and `/alarmsystems` answered 404, caught.
- Tischlampe's brightness and colour temperature, light 6's on and off, light 8's brightness:
  each one PUT, taken and reported.
- Tischlampe's brightness and colour temperature at once: the colour temperature at once, the
  brightness 11 s later after 4 sends (`groups-plan.md` §4.4); HomeKit showed the old
  brightness meanwhile.
- A colour temperature replaced by the next request within 4 s: the state stayed the last
  report mid-move (359 of 300), as a value is set by what the device reports, not by the PUT
  (`http-parity.md`'s deviation of `setValue`).
- Light 8's hue and saturation sent no request: the plugin at `0d82ea5` calls
  `hsvToXy(h, s, gamut)`, while the hb-lib-tools it installs, 4.0.0-6 under homebridge-lib
  9.0.0-0, takes `hsvToXy({h, s, v}, gamut)` and throws "r: not a number" for any gamut. Every
  colour light fails so on any gateway; it is the plugin's prerelease, not p4's.
- Then the lights were set back, the link and the key removed, the cache deleted.
