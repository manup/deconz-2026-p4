# Home Assistant's deCONZ integration on p4

The owner, 2026-12-02: "lets research on compatibility but for the home assistent deconz
client from robban, if we are missing parts he is using"; of this plan: "yes write it in
docs/internal".

Home Assistant's deCONZ integration brings a deCONZ gateway's lights, sensors, groups,
scenes and alarm systems into Home Assistant, through Robert Svensson's library pydeconz.
**After reading** you know what the two call and read, what each gap does to Home Assistant,
which document owns each gap, and the steps that try it on the bench.

This plan owns the order alone. Each gap's deCONZ v2 behaviour, what p4 does of it and the
owner's decisions stay in the document §2 names.

## 1. What Home Assistant calls

Read at pydeconz `131c1aa` (version 120, which Home Assistant pins) and Home Assistant's
`homeassistant/components/deconz` at `2f26419`, 2026-12-02; pydeconz 121 differs in type
annotations alone. The bench's answers were checked against it at `972573f`. The integration
sends no `vnd.ddel` Accept, so it is answered in API version 1, as p4 does.

pydeconz looks at no HTTP status: an answer is checked by its content type
(`application/json`) and by the `error` of its first element. It keeps no optimistic state:
Home Assistant shows a write only when its `changed` event comes over the WebSocket.

| Home Assistant | p4 today | To Home Assistant |
| --- | --- | --- |
| SSDP: a `/description.xml` of manufacturer `Royal Philips Electronics` and manufacturerURL `http://www.dresden-elektronik.de`, the bridge id from `serialNumber`, host and port from `LOCATION`; else phoscon.de, or a host typed in with port 80 by default | the description's fields, `serialNumber` the bridge id's first and last six digits | works on a LAN, by SSDP or by hand |
| `POST /api {"devicetype": "pydeconz"}`, the key from `[0].success.username`; error 101 shown as linking not possible; no `unlock` sent | 101 until the web app's Unlock | works: the user unlocks in p4's web app, as in Phoscon |
| `GET /api/<key>/config`'s `bridgeid`, 16 digits with `FFFF` at the seventh taken to 12; the config entry named by it | the kept bridge id | works |
| At every start one `GET /api/<key>`: `config`, `groups`, `lights`, `sensors` required, `alarmsystems` read when there; ids decimal strings; `config.websocketport`, else no WebSocket | all of them | works |
| A light: `state.reachable` and a uniqueid of seven colons required; its features by the state keys it has; `"xy": null` a TypeError | as required, no null `xy` on the bench | works |
| A sensor: a `state` and a `config` object, its type's own state key (`temperature`, `presence`, `lightlevel`, …) | both objects always (`http-parity.md` /sensors) | works |
| A group: `scenes` a list, `state`, `lights` of string ids; a scene's `id` and `name` | served | works |
| The WebSocket on `/` of `websocketport`, pings answered; `r` one of `alarmsystems`, `config`, `groups`, `lights`, `scenes`, `sensors`, `e` one of `added`, `changed`, `deleted`, `scene-called`; of `changed` only `state`, `config` and `name` taken | that stream alone, the requests', APS and graphics events only to sockets that ask | works; `attr`, `deleted`, `scene-called` and `capabilities` unused |
| `PUT /lights/<id>/state` and `/groups/<id>/action` of `on`, `bri`, `ct`, `xy`, `hue` and `sat`, `transitiontime`, `alert`, `effect`; scenes' `recall` and `store` | served | works |
| The same with `transitiontime` 0 to a light whose manufacturer holds `IKEA`, when no transition is asked | not tried; `bri` and `ct` at once end IKEA bulbs at bri 3 to 5 (`groups-plan.md` §4.4) | **unknown** |
| A switch's `deconz_event` on each `changed` event with `state`; device triggers from Home Assistant's own table of `buttonevent` values by `modelid`, never introspect | `buttonevent` where the DDF parses it; `button_maps.json` and deCONZ v2's C++ handlers not read (`release-plan.md` §1.2) | **degrades**: a remote whose buttons only those give fires nothing |
| A thermostat's `PUT /sensors/<id>/config`: `heatsetpoint` or `coolsetpoint` as a float (`2150.0`, at times `2010.0000000000002`), `mode`, `preset`, `fanmode`, `on` | written where the DDF writes the item; a fraction rounded when an integer item is set; whether a DDF's write sends the rounded value not checked | **degrades** for a model whose deCONZ v2 code is C |
| A fan: `PUT …/state {"speed": 0..4}`, `state.speed` read as 0 to 6 | `speed` not available (6) | **fails** for fans |
| A lock that is a light: `PUT …/state {"on": bool}` | not served (`setDoorLockState`, `release-plan.md` §2) | **fails** for those locks |
| A door lock sensor's `config {"lock": bool}` | served (`homebridge-plan.md` step 9), not tried on air | **degrades**: not tried on air |
| A covering's `open`, `stop`, `lift`, `tilt`; a siren's `alert` `lselect` with `ontime`, `none` | built, not tried on air; inverted lifts not put right (`release-plan.md` §2) | **degrades**: not tried on air |
| A presence sensor's `resetpresence`, `devicemode`, `triggerdistance`, `sensitivity`, `delay`, `duration`; an air purifier's `mode` | written where the DDF writes the item | **degrades** for a model whose deCONZ v2 code is C |
| An alarm system's `devices`, a keypad's `state.panel` and `action`; `arm_away`, `arm_stay`, `arm_night`, `disarm` with `code0` | served (`alarm-plan.md`) | works |
| The Daylight sensor's `state.status` | `null` until `lat` and `long` are set | a warning logged; its entity is off by default |
| The service `deconz.configure`, any PUT; `device_refresh`, the full state again | served as each path is | works |
| The network's size | 64 devices (`release-plan.md` §1.4) | **fails** for a larger network |

Two things Home Assistant does on any gateway: a scene made after the start appears only after
`device_refresh`, and after a WebSocket reconnect the state is not read again.

## 2. Who owns each gap

| Gap | Owner |
| --- | --- |
| IKEA's `bri` and `ct` at once | `groups-plan.md` §4.4, open |
| Switches' `buttonevent` | `release-plan.md` §1.2 |
| Thermostats, presence sensors, air purifiers per model | `release-plan.md` §2, `sensors-plan.md` §5 |
| A fan's `speed`, a lock that is a light | `release-plan.md` §2 |
| Coverings and sirens on air | `homebridge-plan.md` step 4 |
| The network's size | `release-plan.md` §1.4 |

## 3. Steps

Each step ends with its suites green in the three builds, its parity rows, and a sub-agent's
golden-rules review. The bench's rules are `AGENTS.local.md`'s: zll.db copied first where a
step writes rows, a light's state read first and set back after.

1. **Home Assistant against the bench.** Home Assistant installed into the scratchpad, its
   deCONZ integration added by hand at `127.0.0.1:5037`, its key taken while the web app's
   Unlock is open. Passes when:
   - every light and sensor of `GET /api/<key>` is an entity and no platform logs an error;
   - a bulb switched, dimmed and its colour temperature set from Home Assistant shows each
     change after its `changed` event;
   - the motion sensor's presence and the plug's power follow the device.

   Then the key is deleted from `auth` and Home Assistant's state removed.
2. **IKEA bulbs from Home Assistant.** Bulbs 5 and 6 given brightness and colour temperature
   at once, as Home Assistant sends them with `transitiontime` 0. It decides whether
   `groups-plan.md` §4.4 holds for Home Assistant too.
3. **A thermostat's setpoint.** A simulated thermostat (`testing.md` §2) given
   `heatsetpoint` 2010.0000000000002: passes when the attribute written is 2010.
4. **A remote.** A switch whose DDF parses its buttons, paired on the bench: passes when each
   press fires `deconz_event` with the `buttonevent` Home Assistant's table holds for its
   model, and its device triggers are listed.
