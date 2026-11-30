# homebridge-deconz on p4

The owner, 2026-11-30: "imho these are all things which we can add, lets make a plan for it
and as usual iterate on it with golden rules reviews and bench tests".

homebridge-deconz brings a deCONZ gateway's lights, sensors and groups into Apple's
HomeKit. **After reading** you know what it calls, what each gap does to it, which document
owns each gap, and the order in which the gaps are closed and tried on the bench.

This plan owns the order alone. Each gap, its deCONZ v2 behaviour and what p4 proposes of it
stay in the document §3 names, and a decision is recorded there.

## 1. What homebridge-deconz calls

The plugin is read at `0d82ea5`, its client library hb-deconz-tools at `c123caf`, deCONZ
v2's REST plugin at `a4c17adf`. The plugin sends no `vnd.ddel` Accept, so deCONZ v2 answers
it in API version 1, as p4 does.

| The plugin | p4 today | To the plugin |
| --- | --- | --- |
| `GET /api/config` with no key, for each host: `apiversion`, `bridgeid` of 16 hex digits starting `00212E`, `devicename`, `name` and `swversion`, all strings (`Discovery.js`) | 403, error 1 | **blocks**: it retries every 60 s |
| `GET /config`, at once after: `fwversion` read with `.slice()` before any accessory is made (`Gateway.js:381`), `"0x00000000"` taken for "not ready"; `whitelist` present, or the answer is taken for error 1 | no `fwversion` | **blocks**: no accessory, no events |
| `GET /resourcelinks` at every poll, outside any `try` | served on `feature/resourcelinks` | **blocks** until that branch is merged |
| `PUT /config {"unlock": 60}`, `POST /api` | works | |
| The full state at the first poll and after an `added` or `deleted` event; then `/config`, `/lights`, `/sensors`, `/resourcelinks`; `/groups` when groups are shown, `/schedules` when schedules are | works | |
| The WebSocket on `websocketport`: `changed` with `state`, `config` or `attr`, `added`, `deleted` | works | |
| `PUT /lights/<id>/state` with any of `on`, `bri`, `bri_inc`, `ct`, `xy`, `hue`, `sat`, `effect`, `colorloopspeed`, `alert`, `transitiontime` in one call | works | |
| `PUT /groups/<id>/action`, the same keys in one call | `on`, `bri`, `ct`, `toggle`, `transitiontime`; any other key error 6, which refuses the call, its `on` too | **degrades**: a group's colour, and any call that carries it |
| `{bri, ct}` at once, from HomeKit's scenes and Adaptive Lighting, to a light without `capabilities.transition_block` | IKEA bulbs end at bri 3 to 5 (`groups-plan.md` §4.4) | **degrades** |
| A covering: `PUT …/state` `stop`, `lift`, `open` (ubisys), `lift_inc` (Aqara's `lumi.curtain.acn002`); `PUT …/config {speed}` | no command | **degrades**: no covering works |
| A siren: `PUT …/state` `alert` `blink`, `select` or `lselect` with `ontime`, `none` to stop | no command | **degrades**: no siren works |
| `GET /devices/<uniqueid>/state/buttonevent/introspect` of each switch | 404, caught | **degrades**: a switch whose model is not in the plugin's own table shows no buttons |
| SSDP and phoscon.de every 300 s, a host found kept only if `/description.xml` answers | neither | **degrades**: a host must be configured |
| `/alarmsystems` when an alarm device exists | 404, caught | **degrades**: no alarm system |
| `GET /devices/<mac>/ddf` when an accessory is first added | 404, caught | a log line |
| `PUT /lights/<id>/config {color: {execute_if_off}}` from its own settings page | error 4 | unused from HomeKit |
| `DELETE /config/whitelist/<key>` at its reset, every error swallowed; `POST /config/restartapp` when the user asks | error 4 | unused unless asked |
| `PUT /lights/<id> {name}`; `capabilities` events; `scene-called` | not served, not sent | **unused**: the name write is commented out, the events are read by nothing |

## 2. Where the plugin and p4 meet badly

- **`bridgeid` before the coordinator is known.** p4 writes `""`. deCONZ v2 serves the id
  kept in zll.db's `config` table from its start, `"0000000000000000"` only when none is
  kept. The plugin refuses both `""` and the zeros as a gateway, so p4 is to serve the kept
  id as deCONZ v2.
- **`devicename`.** deCONZ v2 names the stick from the core's USB table (`ConBee II`) or
  from its port and platform (`RaspBee II` on a UART). p4 knows a ConBee by its USB ids
  (`NetRcp_Name`: `ConBee I`, `ConBee II`, `ConBee III`) at its setup alone, and a UART not
  at all. A name for every stick p4 runs on is to be carried from setup to the core, the
  RaspBee's by its firmware's platform if phoscon_zbstack can tell it.
- **`fwversion`.** deCONZ v2 writes its firmware's u32, `"0x26780700"` of a ConBee II.
  The plugin shows it as the third pair of digits in decimal, then the first and second in
  hex. p4 reads no firmware version today; phoscon_zbstack has `RcpRadio_VersionText`, a
  text (§4, question 1).
- **`/description.xml`** must carry no `<deconz:info><httpsPort>` while p4 has no HTTPS
  listener: with one, the plugin turns to HTTPS (`Discovery.js:154`).

## 3. Who owns each gap

| Gap | Owner |
| --- | --- |
| The basic config, `GET /api/<any>/config` | `http-plan.md` §7 step 7 |
| `devicename`, `fwversion`, `bridgeid` kept | `release-plan.md` §1.7, `http-parity.md` `/config` |
| A group's colour; `{bri, ct}` on IKEA bulbs | `groups-plan.md` step 3 and §3, §4.4; `release-plan.md` §1.1 |
| Coverings and sirens | `lights-plan.md` step 7, `ddf-commands.md`, `release-plan.md` §2 |
| Introspect | `release-plan.md` §1.2 (the compiler's `buttonevents`) and §4 |
| Discovery | `release-plan.md` §1.8, `http-plan.md` §7 |
| `/alarmsystems` | `release-plan.md` §4, `zcl-server-plan.md` §4 |
| `/devices/<mac>/ddf` | `release-plan.md` §4 |
| A light's name and config | `lights-plan.md` step 6, `release-plan.md` §1.1 |
| `DELETE /config/whitelist/<key>`, `POST /config/restartapp` | `release-plan.md` §1.6 and §4 |
| `capabilities` events, `scene-called` | `http-parity.md`, `groups-plan.md` step 5 |
| HTTPS | `release-plan.md` §4 |

## 4. Questions for the owner

1. **`fwversion`.** How phoscon_rcp's version becomes 8 hex digits. Proposed: asked of
   phoscon_zbstack as numbers, not parsed from text; written so that the plugin shows it
   as it is, its major in the third pair and minor and patch in the first two, so 0.3.1 is
   `"0x03010000"`; `"0x00000000"` until the radio answers, as deCONZ v2's. Step 1 waits for
   this answer.
2. **`restartapp`.** deCONZ v2 exits with 41 after 500 ms, unsaved, for its supervisor to
   start it again; p4 has none. Proposed: the store written, then exit 41, which the
   systemd unit of `release-plan.md` §5 restarts; run by hand, p4 stops, so it is never
   asked of the bench's p4.
3. **The bench's network.** The plugin's client is installed from `npm` into the
   scratchpad, an outward call of third-party code; step 4 sends SSDP on the LAN; Homebridge
   itself would announce a HomeKit bridge on the LAN. Proposed: yes to each, unpaired
   unless the owner pairs it.
4. **`/groups/0`'s action**, served only with `--all-group`, still pending in
   `groups-plan.md` §4.2. The plugin's "all lights" accessory switches it only with the flag.

## 5. Steps

Each step ends with its suites green in the three builds, its parity rows, its page in
`docs/api/`, and a sub-agent's golden-rules review. Then it is tried on the bench with the
plugin's own client, hb-deconz-tools' `deconz` command, run with `HOME` in the scratchpad
and the owner's test key, against p4 on 5037. A bench run follows `AGENTS.local.md`: the
zll.db copied first where a step writes rows, phoscon-zbstack-41 told before and after the
build is swapped, a light's state read first and set back after.

0. **`feature/resourcelinks` merged**, as the plugin's every poll reads the links.
1. **Connect** (blocks). The basic config to a caller without a known key; `devicename` and
   `fwversion` carried from the radio through the core to `/config`, the architecture's
   figure redrawn; the kept `bridgeid` (`unit.rest_config`, `unit.net_rcp`,
   `integration.rest_actor` with the plugin's checks as cases: `Discovery.js`'s fields,
   `fwversion` a string of 10 octets, `whitelist` and `websocketport` present). Bench:
   `deconz config`, `get /config`, `eventlog`. The plugin then shows lights and sensors.
2. **Groups** (degrades). The action takes deCONZ v2's other keys, each a command p4 has:
   `hue`, `sat`, `xy`, `ct_inc`, `bri_inc`, `alert`, `effect`, `colorloopspeed`; then
   `groups-plan.md` §4.4, a light's next command once the last one's transition has passed
   (`unit.api_write`, `unit.rest_groups`, `sim.model`). Bench: a group made of lights 5, 6
   and 8 and deleted after; light 8 for `xy`, `hue` and `effect`, bulbs 5 and 6 for
   `ct_inc`, `bri_inc`, `alert` and `{bri, ct}` at once.
3. **Coverings and sirens** (degrades). Generic commands for Window Covering's open, stop,
   lift and tilt and IAS WD's Start Warning; a light's keys of its type as deCONZ v2's,
   `lift_inc` for the one Aqara model (`ddf-commands.md`, `unit.api_write`, `sim.model`). The
   bench has neither, so suites and the simulated devices of `testing.md` §2 alone.
4. **Discovery** (degrades). SSDP and `/description.xml` as an actor of their own
   (`integration.discovery`, new). Bench: `deconz discover --stealth`, SSDP alone, after
   question 3.
5. **Switches' introspect** (degrades), after `release-plan.md` §1.2 holds a DDF's
   `buttonevents`: `GET /devices/<uniqueid>/<item>/introspect` (`unit.rest_devices`, new).
   Bench: the Hue motion sensor's items, and a switch's if one is paired.
6. **Alarm systems** (degrades). A plan of their own first, then built as it says.
7. **What the plugin uses only when asked**, as parity: a light's name and config,
   `DELETE /config/whitelist/<key>`, `restartapp` after question 2, `/devices/<mac>/ddf`,
   `capabilities` and `scene-called` events, HTTPS. Each in its owner's order.

After step 1 the plugin connects and drives lights and sensors; after step 2 groups, after
step 3 coverings and sirens. Homebridge itself is run against p4 after step 2, if question
3 allows it.
