# homebridge-deconz on p4

The owner, 2026-11-30: "imho these are all things which we can add, lets make a plan for it
and as usual iterate on it with golden rules reviews and bench tests".

homebridge-deconz brings a deCONZ gateway's lights, sensors and groups into Apple's
HomeKit. **After reading** you know what it calls, where p4 answers it differently from
deCONZ v2, which document owns each gap, what this plan adds where none does, and the order
in which the gaps are closed and tried on the bench.

This plan sets the order. It owns only the rows no other document has (§3); every other row
stays in its own document, and a decision is recorded there.

## 1. What homebridge-deconz calls

The plugin is read at `0d82ea5` and its client library, hb-deconz-tools, at `c123caf`.
deCONZ v2's REST plugin is read at `a4c17adf`.

| When | The plugin | p4 today |
| --- | --- | --- |
| Finding a host | `GET /api/config` with no key; it needs `apiversion`, a 16-hex `bridgeid` starting `00212E`, `devicename`, `name` and `swversion`, all strings (`Discovery.js`) | 403, error 1: **it never gets further**, and retries every 60 s |
| Finding a host | the hosts in its config; with none, SSDP's M-SEARCH (`gwid.phoscon.de` header) and phoscon.de's list | no SSDP |
| A key | `PUT /config {"unlock": 60}`, then `POST /api` | works |
| Every poll | `GET /config`: `fwversion` read with `.slice()` (`Gateway.js:381`), `"0x00000000"` taken for "not ready"; `UTC` missing taken for a deleted key; `websocketport`, `whitelist` | no `fwversion`: **every poll throws** |
| Every poll | `GET /api/<key>` first; then `/lights`, `/sensors`, `/groups`, `/groups/0`, `/schedules`, `/resourcelinks`, `/alarmsystems` | works, except `/alarmsystems` (404, caught) |
| At a full poll | `GET /devices/<uniqueid>/state/buttonevent/introspect` for each switch | 404, caught: its own button table per model, none for a model it does not know |
| At a full poll | `GET /devices/<mac>/ddf`, its `status` logged | 404, caught |
| Events | the WebSocket on `websocketport`: `changed` with `state`, `config`, `attr` or `capabilities`; `added`, `deleted` | works, but no `capabilities` |
| Lights | `PUT /lights/<id>/state`: `on`, `bri`, `bri_inc`, `ct`, `xy`, `hue`, `sat`, `effect`, `colorloopspeed`, `alert`, `transitiontime`, combined in one call | works |
| Lights | `PUT /lights/<id>` `{name}`; `PUT /lights/<id>/config` `{color: {execute_if_off}}` | error 4 |
| Groups | `PUT /groups/<id>/action` with the same keys as a light, combined | `on`, `bri`, `ct`, `toggle`, `transitiontime`; any other key is error 6, which refuses the whole call, including its `on` |
| Coverings | `PUT /lights/<id>/state`: `open`, `stop`, `lift`, `lift_inc`; `PUT …/config {speed}` | no command |
| Sirens | `PUT /lights/<id>/state`: `alert` `blink`, `select` or `lselect`, with `ontime` | no command |
| Sensors | `PUT /sensors/<id>/config` and `…/state`, as each DDF allows | works |
| Scenes, schedules | recall; a schedule's `status` | works |
| Links | its migration link, and the user's `blacklist` and `splitdevice` | works on `feature/resourcelinks` |
| Alarm | `/alarmsystems/<id>` and its arm and disarm | 404, caught |
| Gateway | `DELETE /config/whitelist/<key>`, `POST /config/restartapp` | error 4 |
| HTTPS | `websocketport_wss` and an HTTPS port, both optional | no listener |

The plugin sends `Accept: application/vnd.ddel.v3`, so deCONZ v2 answers it in API
version 3: a light without `ctmax`, `ctmin`, `colorcapabilities` and `hascolor`, with
`_links`; `/config` with the `vnd.ddel` keys and `apiversion` set to the software version.
The plugin reads none of these fields, so p4's version 1 answer serves it unchanged.

## 2. What deCONZ v2 does where p4 differs

| Gap | deCONZ v2 |
| --- | --- |
| `GET /api/config`, `GET /api/<any>/config` | the basic config, HTTP 200, to every caller not known by its key, and no `UTC` in it (`basicConfigToMap`): `name`, `modelid` `deCONZ`, `swversion`, `apiversion`, `datastoreversion` `93`, `mac` (the host's), `bridgeid`, `factorynew` false, `replacesbridgeid` null, `starterkitid` `""`, `devicename` when known |
| `devicename` | the stick's name from the core's USB table (`ConBee II`) or, failing that, from its port and platform (`RaspBee II` on a UART); in the full `/config` too |
| `fwversion` | `"0x"` and 8 lowercase hex digits of the firmware's version, `"0x00000000"` until read |
| SSDP, `/description.xml` | NOTIFY every 20 s and M-SEARCH answers, with `GWID.phoscon.de` and `hue-bridgeid`; a Hue-shaped description whose `serialNumber` is the bridge id's ends (`upnp.cpp`) |
| Group action | every key one groupcast to the group: `hue`, `sat` (Move to Hue and Saturation when both are given), `xy`, `ct_inc`, `bri_inc` with `wrap`, `alert` (Identify or Trigger Effect), `effect` with `colorloopspeed`, `on` with `ontime` (On With Timed Off), `open` for coverings; an unknown key ignored; a bad value error 7 at `/groups/<id>/action/<key>`, which stops the call |
| `PUT /lights/<id>` | the first key of `name`, `powerup`, `reverse`, `calibration`; `name` trimmed to 32 characters, kept in `nodes`, an `attr` event, nothing sent to the device |
| `PUT /lights/<id>/config` | each key a DDF item's `write`, set at once with its `config` event; error 6 or 7 per key with HTTP 200; a light without a DDF 404, 3 |
| Coverings | Window Covering 0x0102: Up/Open, Down/Close, Stop, Go To Lift Percentage, Go To Tilt Percentage; keys `open`, `on`, `stop`, `lift`, `lift_inc`, `bri`, `bri_inc`, `tilt`, `sat`, `alert`, `speed`, stop before lift before `lift_inc` before open |
| Sirens | IAS WD 0x0502 Start Warning: `alert` `none`, `select`, `lselect`, `blink`, `all`, `ontime` its duration (300 s when not given) |
| `…/state/buttonevent/introspect` | of a sensor only: `{"type": "int32", "buttons": {"1": {"name": …}}, "values": {"1002": {"button": 1, "action": "SHORT_RELEASE"}}}`, from the DDF's `buttonevents`, else from `button_maps.json`; a light or an unknown item 404 with no body |
| `/devices/<mac>/ddf` | the DDF in its `devcap1` form: `status`, the match, the sub-devices and their items, the bindings |
| `capabilities` event | a `changed` event with the whole `capabilities` object when a `cap/` item changes |
| `scene-called` | `{"e": "scene-called", "r": "scenes", "gid", "scid"}` when a Recall Scene is heard from a device, never for a recall through the API |
| `DELETE /config/whitelist/<key>` | any key deletes any key; `[{"success": "/config/whitelist/<key> deleted."}]`, `[]` when unknown |
| `POST /config/restartapp` | `[{"success": {"/config/restartapp": true}}]`, then exits with 41 after 500 ms, unsaved, for its supervisor to start it again |
| `/alarmsystems` | alarm system 1, `default`, always there; its config, arm and disarm with `code0`, its devices with `armmask` and `trigger`, `changed` events; some 2,600 lines with the keypad's IAS ACE |

## 3. Who owns each gap

| Gap | Owner, and what this plan adds |
| --- | --- |
| The basic config, without a key | `http-plan.md` §7 step 7, planned, not built; **this plan**: its fields as §2, `GET /api/<any>/config` included |
| `devicename`, `fwversion` | `release-plan.md` §1.7 names `fwversion`; **this plan**: `devicename`, and the source of both (§4) |
| Discovery | `release-plan.md` §1.8, `http-plan.md` §7; phoscon.de waits (`release-plan.md` §6.1) |
| A group's colour | `release-plan.md` §1.1, `groups-plan.md` step 3 |
| A light's name and config | `lights-plan.md` step 6, `release-plan.md` §1.1 |
| Coverings, sirens, a light's `ontime` | `lights-plan.md` step 7, `release-plan.md` §2, `ddf-commands.md` |
| Introspect, `/devices/<mac>/ddf` | `release-plan.md` §1.2 (the compiler's `buttonevents`) and §4 |
| `capabilities` events | **this plan**; a row in `http-parity.md` |
| `scene-called` | `groups-plan.md` step 5 |
| `DELETE /config/whitelist/<key>` | `release-plan.md` §1.6 |
| `POST /config/restartapp` | **this plan** (§4) |
| `/alarmsystems` | `release-plan.md` §4, `zcl-server-plan.md` §4; its own plan before it is built |
| HTTPS | `release-plan.md` §4 |

## 4. deCONZ v2's bugs, and what p4 decides here

Each is proposed, becoming a row of `http-parity.md` once built.

| deCONZ v2 | Proposed |
| --- | --- |
| An unknown key in a group action ignored | **deviation**, kept from `groups-plan.md` §3: error 6, which refuses the call. The plugin sends only keys deCONZ v2 takes, so once step 2 takes them all, no call of its is refused |
| A group's `xy` out of range: error 7, yet HTTP 200 and the rest sent | **deviation**: 400, as a light's |
| A group's `ct_inc` answered at `/action/ct` | the same |
| A covering's `open` of the wrong type: error 7 naming `on` | **deviation**: naming `open` |
| A covering's `lift_inc` read unsigned, so a negative one is error 7 | **deviation**: signed, as the plugin sends `-value` |
| `restartapp` exits unsaved | **deviation**: the store written first, then exit 41 |
| `bridgeid` before the coordinator is known | p4 writes `""`, which the plugin's check refuses as a gateway; proposed: `"0000000000000000"`, which it reads as "not ready", once deCONZ v2's value is confirmed in step 1 |
| `whitelist` lists every key, to every key | **deviation** kept (`http-parity.md`): `{}`. The plugin only warns of stale keys from it |

**`devicename`** comes from what p4 knows of the stick: `NetRcp_Describe`'s `ConBee`,
`ConBee II` or `ConBee III` from USB, and `RaspBee` for a port it does not know. RaspBee I
and II are told apart only if the firmware's version says so.

**`fwversion`** comes from phoscon_zbstack's `RcpRadio_VersionText`, phoscon_rcp's version
as text, which p4 reads today nowhere. deCONZ v2's is its firmware's u32, such as
`0x26780700` of a ConBee II: the version in the first two pairs of digits, the platform in
the third (`07`, the R21). The plugin shows it as the third pair in decimal, then the first
and second in hex: `7.38.120`. Until the radio answers, it is `"0x00000000"`, as deCONZ
v2's. A number p4 needs that the interface lacks is asked of phoscon_zbstack.

## 5. Sizes

No step adds a table but the alarm system's, whose plan sizes it. The introspect answer
needs a switch's buttons and events held per DDF, sized in `release-plan.md` §1.2's step.
The memory map is redrawn at each step that changes a size.

## 6. Steps

Each step comes with its suites, green in the three builds, its parity rows, its page in
`docs/api/`, and a golden-rules review by a sub-agent. Each is then tried on the bench
with the plugin's own client, hb-deconz-tools' `deconz` command, against p4 on 5037. That
client is installed by `npm` into a directory of its own in the scratchpad. A step that
changes a light names it, and sets it back.

1. **Connect.** The basic config to a caller without a known key; `devicename` and
   `fwversion` in it and in `/config`; `bridgeid` before the coordinator is known
   (`unit.rest_config`, `integration.rest_actor`: the plugin's checks of `Discovery.js`
   as a case). Bench: `deconz -H <host>:5037 config`, then `get /config`, `eventlog`.
2. **A group's colour.** The group action takes deCONZ v2's other keys, each a command
   p4 has: `hue`, `sat`, `xy`, `ct_inc`, `bri_inc`, `alert`, `effect`, `colorloopspeed`
   (`unit.rest_groups`, `sim.model`). Bench: bulbs 5 and 6's group set to an `xy` and a
   `hue`, then back.
3. **A light's name and config.** `PUT /lights/<id>` `name`, kept in `nodes`, its `attr`
   event; `PUT /lights/<id>/config` through each item's DDF `write`, as `/sensors`' config
   is written (`unit.api_write_light`, `unit.model_keep`). `powerup`, `reverse` and
   `calibration` come with step 5. Bench: light 5 renamed and named back; its
   `color.execute_if_off` set and set back.
4. **Events.** `capabilities` when a `cap/` item changes; `scene-called` for a Recall
   Scene heard, as `groups-plan.md` step 5 has it (`unit.rest_resource_json`,
   `sim.model` a switch's recall). Bench: `deconz eventlog` while p4 starts and reads the
   bulbs' `cap/` items.
5. **Coverings, sirens, `ontime`.** Generic commands for Window Covering and IAS WD, a
   light's keys of its type as §2's, and `on` with `ontime` as On With Timed Off, a light's
   and a group's (`ddf-commands.md`, `unit.api_write_light`, `sim.model`). The bench has
   neither a covering nor a siren, so suites and the simulated devices of `testing.md` §2
   alone.
6. **Switches' introspect.** After `release-plan.md` §1.2 holds a DDF's `buttonevents`:
   `GET /devices/<uniqueid>/<item>/introspect`, a sensor's only, as deCONZ v2
   (`unit.rest_devices`). Bench: the introspect of the Hue motion sensor's and of a switch's
   items if one is paired.
7. **The DDF of a device.** `GET /devices/<mac>/ddf` from the compiled DDF (`unit.rest_devices`).
8. **The gateway.** `DELETE /config/whitelist/<key>`; `POST /config/restartapp`
   (`unit.rest_config`, `integration.rest_actor`). Bench: a key made by the plugin's
   `getApiKey` and deleted by it.
9. **Discovery.** SSDP and `/description.xml` as an actor of their own
   (`integration.discovery`). Bench: `deconz discover --stealth`, SSDP alone.
10. **Alarm systems.** A plan of their own first, then built as it says.
11. **HTTPS.** A listener on the TLS layer that is built, and `websocketport_wss`.

After step 1 the plugin connects. After step 3 it does everything it does with deCONZ v2's
lights. Running Homebridge itself with the plugin on the bench, its HomeKit bridge
announced on the LAN, is §7's question 4.

## 7. Questions for the owner

1. **`fwversion`.** How phoscon_rcp's version text is written as 8 hex digits. Proposed:
   deCONZ v2's layout: phoscon_rcp's minor and patch in the first two pairs, the board's
   platform in the third as deCONZ v2's, `00` last, so the plugin shows
   `platform.minor.patch` as it does for deCONZ v2's firmware. Its major is lost while it
   is 0. Never all zero once the radio answers.
2. **`restartapp`.** p4 has no supervisor. Proposed: it answers as deCONZ v2's, writes the
   store, and exits with 41, which the systemd unit of `release-plan.md` §5 restarts; run
   by hand, p4 stops.
3. **`/groups/0`'s action.** It is served only with `--all-group`, still pending the
   owner's word in `groups-plan.md` §4.2. The plugin's "all lights" accessory reads it
   without the flag and switches it only with it.
4. **Homebridge on the bench.** Running Homebridge with the plugin, from `npm`, announcing a
   HomeKit bridge on the LAN, after step 3. Proposed: yes, in the scratchpad, unpaired
   unless the owner pairs it.
