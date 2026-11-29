# The wire: p4 against legacy

What legacy deCONZ writes and answers on the wire, what p4 does, and the test that holds
it, row by row, as `interview-parity.md` and `binding-parity.md` keep theirs. A client
sees the REST API and the WebSocket as legacy's, so a row where p4 does otherwise is
marked **deviation**, with why; one not built yet **open**. Legacy is de_web
`ebb7216` and deCONZ `d35ca41`. 2026-11-18. The plan behind it is `http-plan.md`.

## JSON

Legacy's `Json::serialize` (`json.cpp`) of a `QVariant`; p4's `src/json/json_write.h`.

| Legacy | p4 | Held by |
| --- | --- | --- |
| An object's keys in a QMap's order of QString keys, by UTF-16 code units | the same; a key out of that order, or twice, refused | `unit.json_write` keys, 68 cases |
| Text as `QString::fromUtf8` reads it: a leading byte order mark dropped, every octet of an ill-formed sequence a U+FFFD | the same | `unit.json_write` strings, 285 cases |
| `\\ \" \b \f \n \r \t` escaped, `/` and U+2028 not | the same | `unit.json_write` |
| Any other control, NUL among them, written as it is | **Deviation:** `\u00xx`. Legacy's text then is no JSON that a strict parser (JavaScript's `JSON.parse`, Python's `json`) takes, so no client can have relied on it | `unit.json_write`, `fuzz.json_write` |
| A double in fixed notation, the fewest digits that read back, never an exponent; -0 as `0` | the same | `unit.json_write` doubles, 380 cases |
| NaN as `nan`, the infinities as `inf` and `-inf` | **Deviation:** `null`, as JavaScript's `JSON.stringify` writes them; legacy's is no JSON | `unit.json_write`, `fuzz.json_write` |
| No space after `:` or `,` | the same | `unit.json_write` |

## HTTP and WebSocket

Legacy's request handling (`http-plan.md` §1, its row of requests); p4's
`src/http/http_parse.h` and `http_answer.h`. Rows still to come with the connection
machine and the routes are marked open.

| Legacy | p4 | Held by |
| --- | --- | --- |
| A head found by peeking for CRLFCRLF in 8 KB, 2048 octets or more refused with 431 | **Deviation:** 8192 octets and 64 fields, more refused with 431; a proxy's own fields make 2048 short. A lone LF also ends a line, as RFC 9112 lets a server | `unit.http_parse`, `fuzz.http_parse` |
| `HttpHead` and `HttpOptions` both 6, so a HEAD gets the CORS preflight answer | **Deviation:** HEAD is HEAD (its routes come with the REST API: open) | `unit.http_parse` |
| No chunked body, no `Expect` | **Deviation:** `Expect: 100-continue` answered with 100 before the body; a body of Content-Length up to 16 KiB less the head, more 413; a chunked body 501 for now (its reader comes with the REST API's writes: open); another coding 501; both a length and a coding 400, as RFC 9112 asks against smuggling | `unit.http_parse`, `unit.http_conn` |
| A pipelined request swallowed into the body of the one before | **Deviation:** a head ends where it ends, and the next is read once the answer before it is sent, so answers keep the requests' order | `unit.http_parse`, `unit.http_conn` |
| Kept alive, 10 s idle | the same: 10 s for a whole head and between requests, from the state's start, an octet not restarting it; 30 s for a body and for sending an answer; a head or body late 408, an idle connection closed without a word | `unit.http_conn`, `fuzz.http_conn` |
| A malformed request a bare status line and a close | the status with `Content-Length: 0` and `Connection: close`; 400, 431, 501 and 505 as the reader says | `unit.http_parse` |
| `QWebSocketServer`'s handshake: any path, any version it knows | **Deviation:** RFC 6455 §4.2 checked here: version 13 or 426 with `Sec-WebSocket-Version: 13`, a key of 16 octets or 400; the path the handler's to take (101) or refuse. No Origin check, as legacy | `unit.http_ws`, `integration.http_actor` |
| Incoming messages ignored; Qt's frames as Qt reads them | the same, read and left; a frame RFC 6455 forbids (unmasked, a continuation of nothing, a reserved bit, a broken close) closed with 1002, one past 16 KiB with 1009; a ping answered, a close given back | `unit.http_conn`, `fuzz.http_conn` |
| No server ping; a socket buffered without bound | **Deviation:** a ping after 30 s idle, which keeps a proxy's socket open; an event that must arrive queued per socket, 32 at most (since 2026-11-23 the store's objects, `http_store.h`), a socket whose queue is full closed with 1008 and counted; one that replaces the last sent as the newest only, so a slow reader skips and holds no other back; a socket that takes no frame in 30 s gone | `unit.http_events`, `unit.http_store`, `unit.http_conn`, `integration.http_actor` |

## The REST API: keys, errors and the preflight

Legacy's `authorisation.cpp`, `rest_configuration.cpp` (`createUser`) and the request
dispatch of `de_web_plugin.cpp`; p4's `src/rest/`. 2026-11-20.

| Legacy | p4 | Held by |
| --- | --- | --- |
| Port 8080 by default (`--http-port`), every IPv4 address | 8080, `--http-port=0` none; every IPv4 and IPv6 address, or `--http-listen`'s (http-plan.md §8) | |
| Phoscon's files on the same port, from `--http-root`; the WebSocket's upgrade on any path when `--ws-port` names none | **deviation**: p4's own page instead (`webapp-plan.md`), its files at `/`, `/index.html`, `/js/…` and `/css/…`, and `/stats`; every other path the API's, a WebSocket on any other path too (http-plan.md §3), answered 404 until the events (step 8) | `integration.rest_actor`, `integration.process.webapp` |
| No WebSocket but its event stream, every event to every socket, no key asked | **addition** (2026-11-20): a WebSocket on `/api/<key>/devices/requests`, its key known, else 403; a request's handled event there alone, a stream of its own the legacy stream never has (`state-change-parity.md` §7) | `integration.rest_actor`, `integration.http_actor`, `sim.model` |
| The keys of zll.db's `auth` table, read at the start | the same, by column; a key is compared, never logged | `integration.rest_actor` |
| A key of /api/<key>/… not known: 403, `[{"error":{"address":"/<the path after the key>","description":"unauthorized user","type":1}}]` | the same | `integration.rest_actor` |
| `POST /api` without the link button: made only from 127.0.0.1 with a Host of 127.0.0.1 or localhost while `--allow-local` holds (on by default) | **deviation**: from 127.0.0.1, ::1 or ::ffff:127.0.0.1, and only when the request names no proxy's forwarding (`http_view.h`, §4 of the plan); `--allow-local` is on, the option not read yet | `unit.http_view`; `integration.rest_actor` |
| Else the link button, HTTP Basic with the gateway's password, or the HMAC challenge; none of them: 403, link button not pressed (101) | the 403 alone: **open** the link button, Basic and the challenge (MD5-crypt and SHA-256's HMAC) | `integration.rest_actor` |
| `devicetype` required (5, missing parameters); a `username` of ten or more characters taken as the key; else five random octets in upper-case hex; `[{"success":{"username":"…"}}]` | the same | `integration.rest_actor` |
| A body that is no JSON: 400, invalid JSON (2) | the same | `integration.rest_actor` |
| The same devicetype again within 30 s: the key made then, given again (Amazon Echo's glitch) | **open** | |
| A key's `lastusedate` written on every request, the table saved every 30 minutes | **deviation**: written with the key only, as it was made; nothing written per request | |
| A key inserted into `auth` | the same, the table made with legacy's columns when zll.db has none | `integration.rest_actor` |
| A resource it has not: 404, resource not available (3); a method one has not: method not available (4), their texts; a GET of a module's path it leaves, one of other methods alone too, 3 | the same | `integration.rest_actor`; each path's shape of `/lights`, `/sensors`, `/groups`, `/rules`, `/schedules` and `/config` for each method, `unit.rest_routes` |
| OPTIONS on any path: 200, the request's Origin or `*`, its methods and headers, `Gateway-Name` and `Gateway-Uuid`, the connection closed | the same, **open** `Gateway-Name` and `Gateway-Uuid`: p4 has no gateway name yet | `integration.rest_actor` |
| Every answer `Access-Control-Allow-Origin: *`, JSON `application/json; charset=utf-8` | the same | `integration.rest_actor` |
| An ETag on every answer | **open** | |
| `GET /config`'s `UTC`, `localtime` and `timezone`: the wall clock in UTC and in the gateway's zone, its name | the same, the zone the system's (`TZ`, else `/etc/localtime`), set by no call yet | `unit.rest_config`; `integration.rest_actor` config |
| `PUT /api/<key>/config`: `permitjoin`, its seconds, any of 0 and up, opened again past 254 by legacy's own timer, 0 closing only for the key that opened; `[{"success":{"/config/permitjoin":<n>}}]`; a value no integer of 0 and up, invalid value (7), `invalid value, <v>, for parameter, permitjoin` | the same answer and error, since 2026-11-24 (the web app's control); **deviation**: 254 at most, one Mgmt_Permit_Joining_req's, more invalid value; 0 closes for any key; no light and sensor search started with it; while the network is not up, 503 with 951. **open**: `/config`'s other keys, `GET /config` | `integration.rest_actor` config |
| `PUT /config`'s `unlock`: 0 to 600 seconds, key making open to every host (the link button) until then, 0 closing it; its success after permitjoin's | the same; the web app's "Unlock" for 60 s, as the Phoscon App's unlock gateway (the owner, 2026-11-26: "the unlock can be done with a webapp unlock gateway button thats also how the phoscon app does it") | `integration.rest_actor` |
| `GET /api/<key>/devices`: every device's uniqueid | the same, every device of the model's table | `integration.rest_actor` |
| `GET /api/<key>/devices/<uniqueid>`: the device's attr/ names at the top (lastannounced, lastseen, manufacturername, modelid, name, swversion, from its first sub-device that has them), `subdevices`, `uniqueid`; each sub-device its public items of two parts, attr/ ones by name and the rest as `{"lastupdated", "value"}` under their prefix; attr/id and state/lastupdated left out; keys in a QMap's order | the same (`rest_devices.c`); manufacturername, modelid and uniqueid the device's own resource's (`item-definitions.md` §6), so the interview's, a sub-device's uniqueid and type the model's | `sim.model` commands; `integration.rest_actor` |
| A device not known: 404, no body | the same | `integration.rest_actor` |
| `lastupdated`: when the item last changed, else when it was set; an item set by its default at the start has one | **deviation**: when it was last heard from the device, by the wall clock less the time since; `""` for one not heard in this run, its default's time not kept. A jump of the wall clock moves every lastupdated with it | `sim.model` commands |
| `productid` (the DDF's product), `ddf_policy`, `ddf_hash` of a bundle's | `ddf_policy` the same, the device's own item, its file's default `latest_prefer_stable`, since 2026-11-24; **open**: `productid`, the compiled DDF keeps no product yet; `ddf_hash`, bundles are not read | `sim.model` commands |
| attr/name, attr/swversion, attr/lastseen and attr/lastannounced with their values | **open**: p4 sets none of them yet, so `""` | |
| No commands, no requests: `/devices` is read only | **new**, p4's extension (`ddf-commands.md` §10): a sub-device's commands listed and asked for, a request's state and its cancel | `unit.rest`; `sim.model` commands; `integration.rest_actor` |
| The event stream: every event to every socket; a client's text frames ignored | **addition** (2026-11-26, `network-map-plan.md` §7): a socket's `{"aps": true}` gets it the APS events, a draft for comment, droppable, at most 20 a second; other sockets as before | `unit.rest_aps`, `unit.core_aps`, `unit.http_conn`, `integration.http_actor` |
| No neighbour tables | **new** (2026-11-26, `network-map-plan.md`): `GET /devices/<uniqueid>/neighbors`, a draft for comment, the table the device's last Mgmt_Lqi read gave, and the coordinator's by its uniqueid, which `/devices` does not list; a device not known 404 of no body | `unit.rest`; `sim.model` (the round); `integration.rest_actor` |
| A device deleted from its GUI only (`NodeRemoved`, `RestDevices::deleteDevice`); `DELETE /lights/<id>` and `/sensors/<id>` a resource each, with a ZDP leave tried up to 10 times | **new** (2026-11-27, `delete-plan.md`): `DELETE /devices/<uniqueid>`, a draft for comment: the device asked to leave once, released, its rows deleted as legacy's `deleteDeviceDb`, its lights' rows marked deleted, network 0's link key of it forgotten; one the network alone knows forgotten there; `[{"success": {"id": "<uniqueid>"}}]`; not known, resource not available; 8 waiting for the store, 503 with 951 | `unit.rest`; `unit.model` delete; `unit.model_keep` delete; `sim.net`; `integration.process.delete` |
| A node's place only in its GUI, kept in zll.db's `device_gui` | **new** (2026-11-26, `network-map-plan.md` §5): `GET /devices/<uniqueid>/position`, `{"pinned": true, "x", "y"}` or `{"pinned": false}`, and its PUT, `{"x", "y"}` whole numbers within ±100000 to pin it, `{"pinned": false}` to let it go, answered `[{"success": {"/devices/<uniqueid>/position": …}}]`; a draft for comment; kept in `device_gui` (`keep-parity.md`); a device not known resource not available; one still interviewed holds its place, kept once its interview is done | `unit.rest`; `unit.model_keep`; `sim.model` kept plug; `integration.rest_actor`; `integration.process.pins` |

## /lights

A face of `/devices` (`lights-plan.md`): a light is a sub-device whose DDF says `restapi`
`/lights`, found by its legacy id (`keep-parity.md`, a light's id and name). 2026-11-25.

| Legacy | p4 | Held by |
| --- | --- | --- |
| `GET /lights`: every light by its id, a QMap's order of the ids' text | the same (`rest_lights.c`) | `unit.rest_lights` list; `sim.model` plug |
| `GET /lights/<id>` (`lightToMap`): the light's public items, attr/ ones at the top, cap/ as `capabilities`, the rest under their prefix; the device's public items set, where the light has none, but `ddf_hash` and `ddf_policy` | the same | `unit.rest_lights`; `sim.model` plug |
| An item never set: `""` for a string, else `null` | the same | `unit.rest_lights` |
| `state.alert` always `"none"`, `capabilities.alerts` its values (with `cap/alert/trigger_effect` the long list); `state.xy` and the `xy` startup and primaries as `[x, y]` of four decimals; `cap/bri/min_dim_level` in hundredths; a startup value of all ones `"previous"`; `ctmin` and `ctmax` beside `capabilities.color.ct` | the same | `unit.rest_lights` |
| `colorcapabilities` its number (API version 1), `capabilities.color.modes` from its bits: ct, effect, gradient, hs, xy; `effects` with colour loop | **deviation**: ct, hs and xy; `effects` with colour loop as `["none","colorloop"]`; Philips' and Müller's effects, the gradient and the Xmas strip's not yet | `unit.rest_lights` |
| `config.groups`: the groups it is in, the All group as `"0"` | the same, from its `nodes` row's groups | `unit.rest_groups` |
| `hascolor`: it has `state/colormode` | the same | `unit.rest_lights` |
| `etag`: an MD5 of the time of its last change | **deviation**: 32 hex digits of a hash of the light's JSON but its etag, so it changes whenever anything the light shows does (the owner, 2026-11-25: "etag is fine as long as it's simple and actually changes when a item or resource is changed") | `unit.rest_lights` etag |
| `attr/lastseen` and `attr/lastannounced` never 0: the device's creation time when they are | **open** | |
| `state.reachable` of a light: the device's, which its code copies into each sub-device | **deviation**: the device's own, read through the light's item, which holds no value of its own (the cascade, `item-definitions.md` §7); `attr/lastseen`, `attr/lastannounced` and `attr/swversion` the same | `unit.rest_lights` cascade |
| API version 2 and 3 (`_links`, no `colorcapabilities`, `ctmin`, `ctmax`, `hascolor`), Amazon Echo's mode | **open**: version 1 alone | |
| A light not known: 404, resource not available (3) | the same | `integration.rest_actor` |
| A light of a device with no DDF, made from its descriptors | **open**: a light is a DDF's sub-device | |
| `PUT /lights/<id>/state` (`setLightState`): each key checked in a QMap's order of the keys, an error each of a key the light has not (6), a bad value (7), `colormode` (8); no key that does something, missing parameter (5); then what the good ones set, their successes in a fixed order: on, bri or bri_inc, effect none, one colour (xy, ct, ct_inc, hue and sat), effect colorloop, alert, off | the same, each key a light is offered its command for, one request of the light's commands (`rest_lights.h`); `gradient`, `music_sync`, `speed` and `ontime` answered not available (6), as no command is written for them (2026-11-29) | `sim.model` plug's state; `unit.model` light state, colour state |
| A key taken by the light's items: `xy` with `state/x` and `state/y`, `hue` and `sat` with both, `effect` and `colorloopspeed` with `state/effect`, `alert` with `state/alert`; `ct` by every light (its FIXME) | **deviation**: by the command a light is offered, whose `requires` are those items (`ddf-commands.md` §6); `ct` only with `state/ct` | `unit.model` colour state |
| `hue` and `sat` read by `toUInt`, of any JSON type; `colorloopspeed` too | **deviation**: a whole number, as `bri` | |
| `xy` a list of two numbers of 0 to 1, each above 0.9961 as 0.9961; out of range its own error, `invalid value, [<x>,<y>], for parameter, xy`; Move to Color of `x * 65535` cut, within 1 to 65279 | the same, `<x>` and `<y>` as the body writes them | `unit.model` colour state |
| `hue` alone Enhanced Move to Hue (0x40), the shortest way; `sat` alone Move to Saturation, 255 as 254; both Move to Hue and Saturation (0x06) of `hue / 256` | the same | `unit.model` colour state |
| `bri_inc` -255 to 255, as ±254 Step (0x02), 0 Stop; `wrap` round the ends; its success the brightness it gives at `/state/bri`; `ct_inc` Step Color Temperature (0x4c), 0 Stop Move Step (0x47), its success at `/state/ct` within 0 to 0xfeff and the light's range | the same, from the item as it is to be (`Device_ItemToBe`); the step verifies nothing, as legacy's | `unit.model` colour state |
| A colour while the light is off, without `config/color/execute_if_off`: device off (201); while the colour loop runs: not modifiable (8), `effect: none` in the same body stopping it first | the same, the loop by `state/effect` as heard, where legacy's is its own flag set at the send | `unit.model` colour state |
| `effect`: `none` and `colorloop`, Philips' and Müller's own of theirs; `colorloop` Color Loop Set from the current hue upwards, its speed of 8 bits, 25 by default; a light without the enhanced hue and colour loop capabilities answered internal error (901) | **deviation**: `none` and `colorloop` alone; the vendors' effects wait for their DDFs' commands (`layers-plan.md`, no vendor in C) | `unit.model` colour state |
| `alert`: `none`, `select` and `lselect` an Identify of 0, 2 and 15 s (`ontime` the last's), the others a Trigger Effect; nothing kept | the same, `lselect` always 15 s, as `ontime` is not taken; the request of its frame alone done once confirmed (`ddf-commands.md` §9) | `unit.model` colour state; `sim.model` plug's state |
| `on: false` while the loop runs: the loop stopped first | the same | `unit.model` colour state |
| Each key's value set on the light at once (`setValue`), read from it later by the poll manager | **deviation**: verified as every request is (`ddf-commands.md` §7); `xy` verified by `state/colormode` alone, as a light takes a point into its own gamut and reports that; `hs` by `state/sat` and the mode, as its eight-bit hue reaches `state/hue` (EnhancedCurrentHue) only as its upper octet; a move's targets judged a second after its `transitiontime` | `unit.model` colour state |
| `on`: a bool; `bri` a number of 0 to 255, 255 taken as 254; `ct` 0 to 65535, taken into the light's `cap/color/ct` range; `transitiontime` 0 to 65535, 65535 as 65534 | the same; `bri` and `ct` then taken into their command's range, so 0 is 1 and a `ct` past 500 is 500 | `unit.model` light state |
| `bri` or `bri_inc` while the light is off, without `on: true` or `config/bri/execute_if_off`: device off (201) | the same | `unit.model` light state |
| `bri` Move to Level (0x00), so a light off with `config/bri/execute_if_off` stays off | the same, the generic `bri`; a group's `bri` beside `on` is `bri/on`, Move to Level with On/Off, as legacy's | `unit.model` level commands |
| `on: false` with `transitiontime` and `bri`: Move to Level with On/Off to 0, if the light moves with on/off | **deviation**: Off, and no `bri` answer, as legacy gives none | `unit.model` light state |
| A light not reachable: 200, not reachable (202), nothing sent | the same | `unit.model` light state |
| A command the queue does not take: internal error (901) "Internal error, 951" | the same for each key, when the request is refused whole | |
| `on`, `bri` and `ct` each a task of legacy's queue | **deviation**: one request of p4's (`ddf-commands.md` §7), verified as every request is; its answer at once | `unit.model` light state |
| A light not known: 404, resource not available (3) | the same | `integration.rest_actor` |
| `GET /api/<key>/config` (`configToMap`): some 70 keys of the gateway, its network, its software, its WiFi and its portal | **partly**: the ones a client needs, in a QMap's order: `apiversion` and `swversion` p4's version, `bridgeid` the coordinator's IEEE address in 16 hex digits as legacy's, `datastoreversion`, `factorynew`, `linkbutton` (unlocked), `modelid` `deCONZ`, `name` legacy's default `Phoscon-GW`, `panid`, `permitjoin`, `replacesbridgeid`, `starterkitid`, `websocketnotifyall`, `websocketport` (the HTTP port, p4's one), `zigbeechannel`; `whitelist` `{}`, as legacy lists every key there | `integration.rest_actor` |
| `GET /api/<key>` (`getFullState`): `config`, `groups`, `lights`, `resourcelinks`, `rules`, `schedules`, `sensors` | the same, `resourcelinks` `{}` | `unit.rest_config`; `integration.rest_actor` |
| The event stream: a WebSocket on its own port (`websocketport`), every client every event, no key | on the HTTP port, `websocketport` saying so, on any path but `/api/<key>/devices/requests` (`/` as Home Assistant opens it), no key | `integration.rest_actor` |
| A light's `changed` event: `{"e", "id", "r": "lights", "state"|"config"|"attr", "t": "event", "uniqueid"}`, the whole object of its prefix with `websocketnotifyall`, on each change of an item of it | the same, on a change of an item of the light, and of its state when its device turns unreachable or is heard again (its reachable the device's, `item-definitions.md` §7); told once the frame that set it is done, one event a part, from the values the frame left, as legacy's event queue tells it after the frame | `unit.rest_lights` events |
| `attr` events of `lastseen` as it is stamped | **open**: a stamp of the device's own items tells no event yet | |
| A light's `added` event, its whole object under `light`, while a search or joining is open, and its `deleted` | the same as a sensor's (/sensors below), `deleted` of a device deleted alone | `unit.rest_lights` added |
| A group's `changed` event at a light's change (`handleGroupEvent`): its `state`, `any_on` and `all_on` of its reachable lights, `id` its address | the same, one the same as the group's last left out | `unit.rest_groups` |
| `scene-called` events | **open** | |

## /sensors

A face of `/devices` (`sensors-plan.md`), as `/lights` is, the object written by the same
code (`rest_resource_json.h`): a sensor is a sub-device whose DDF says `restapi` `/sensors`,
found by its legacy id (`keep-parity.md`, a sensor's id and name). 2026-11-27.

| Legacy | p4 | Held by |
| --- | --- | --- |
| `GET /sensors`: every sensor by its id, a QMap's order of the ids' text, none deleted and none of an empty modelid | the same, none of a device with no model id (`rest_sensors.c`) | `unit.rest_sensors` list; `integration.rest_actor` |
| `GET /sensors/<id>`, the id or a uniqueid of 26 characters or more | the same, a uniqueid in either case | `unit.rest_sensors` |
| `sensorToMap`: the sensor's public items, attr/ ones at the top, cap/ as `capabilities`, the rest under their prefixes; the device's set ones merged, not its `state/reachable`, `ddf_hash` or `ddf_policy`; an item never set `null` (`""` a string) | the same, the merge as `/lights`' | `unit.rest_sensors` |
| `ep` of a valid endpoint; `mode` of a type that ends in `Switch` alone, legacy's default 1; `etag` | the same; `etag` p4's, as a light's | `unit.rest_sensors` |
| `state.lastupdated`: `"none"`, or when a state item was last set, `yyyy-MM-ddTHH:mm:ss.zzz` in UTC | the same, of its state items last heard, by the wall clock less the time since, as `/devices` tells it | `unit.rest_sensors` lastupdated |
| `config.on` and `config.reachable` legacy's default items of every sensor | where the DDF gives none, `on` true and `reachable` the device's `state/reachable`, so `config` is never empty, which Home Assistant reads | `unit.rest_sensors` |
| A CLIP or the Daylight sensor in `GET /sensors` and `/sensors/<id>`: its items, its own names (`name`, `modelid`, `manufacturername`, `swversion`), no `ep`; `lastupdated` its row's | the same, its items its type's resource file's (`model_virtual.h`), `lat` and `long` of the Daylight not public as legacy's; by its uniqueid too | `unit.rest_sensors` virtual |
| The Daylight sensor made at the start when none is: `PHDL00` of Philips, its uniqueid the gateway's mac and `-01`, `configured` false, its offsets 30 and -30 | the same, made once the coordinator is known and what was kept is restored | `unit.core_daylight` |
| Every 10 s, while `lat` and `long` read as numbers (`configured`): `sunrise` and `sunset` of the day, `daylight` between them moved by its offsets, `dark` outside dawn and dusk moved the same, `status` the day's phase (`daylight.cpp`, a port of suncalc); each set when it changed | the same, suncalc ported again (`core_daylight.c`), each time within a second of suncalc's own test | `unit.core_daylight` |
| `lat` and `long` refused (7) unless they read as numbers | **deviation**: taken as text, `configured` false until they read | |
| `reachable` left out of a ZGP sensor | **open**: no ZGP device is served | |
| `lastseen` and `lastannounced` the device's creation time while unset | **open**, as a light's | |
| A sensor not known: 404, resource not available (3) | the same | `integration.rest_actor` |
| A sensor's `changed` event, `r: "sensors"`, one per prefix, the whole prefix with `websocketnotifyall`; a state one on every set of a state item, as each stamps `state/lastupdated` (`de_web_plugin.cpp`), a config or attr one on a change | the same; a config event when its device turns unreachable or is heard again, its `config.reachable` the device's | `unit.rest_sensors` events |
| A pending event the same as one queued dropped (`event_emitter.cpp`) | the same: a light's or a sensor's parts changed in one frame told once it is done, one event a part, and one the same as the last told of its part left out, as nothing it shows changed (a sensor's `lastupdated` to the millisecond among it); of any stream, an event the same as one still waiting to be sent left out | |
| A DDF sensor's `added` event, `{"e": "added", "id", "r": "sensors", "sensor", "t": "event", "uniqueid"}` with its whole object, while a search or joining is open; none for a CLIP sensor | the same, when its device's sub-devices are made while joining is open (`permitjoin`) | `unit.rest_sensors` added |
| `deleted`, `{"e": "deleted", "id", "r": "sensors", "t": "event", "uniqueid"}`, of `DELETE /sensors/<id>` and a device deleted | the same, of a device deleted (`DELETE /devices/<uniqueid>`); **open**: `DELETE /sensors/<id>` | `unit.rest_sensors` deleted |
| `PUT /sensors/<id>` (`updateSensor`): `name`, 1 to 32 characters, `mode`, `config`; an attribute's key not modifiable (8), any other not available (6), the first fault alone with 400 | the same, `name` kept in the sensor's `attr/name` and its `sensors` row; `mode` not modifiable (8) of every sensor, legacy's SYMFONISK's alone **open**; a name's length counted in octets, where legacy counts UTF-16 units | `unit.rest_sensors` writes |
| `PUT /sensors/<id>/config` (`changeSensorConfig`): each key in a QMap's order, its success or error, 200; not on the sensor 6, read only 8, a value not taken 7, no branch 608; a key a DDF writes a state change, a stored one set at once | the same, by the item and not its name: one its DDF writes to the device a request of it (`Device_Request`), one whose value comes from the device not modifiable (8), any other writable one set at once and kept (`Device_SetItem`); legacy's per-device C keys (`sensors-plan.md` §5) where their DDFs write them | `unit.rest_sensors` writes; `unit.model` rest ids |
| `PUT /sensors/<id>/state` (`changeSensorState`) of a device's sensor: `buttonevent` set, another state key it knows skipped, one it does not not available (6) with 400; the successes in one, `[{}]` for none | the same, a known key one of the item files'; `buttonevent` a whole number, else invalid value (7) with 400 | `unit.rest_sensors` state |
| `POST /sensors` of a body that is no object of a key, none, `{}`, any other JSON or none at all, as its parse's map is empty (`searchNewSensors`): joining opened for `gwNetworkOpenDuration`, 60 s by default; `[{"success": {"/sensors": "Searching for new devices", "/sensors/duration": 60}}]`; not in the network 503 with 950 | the same | `unit.api_write` its bodies, `unit.rest_sensors` search |
| `GET /sensors/new` (`getNewSensors`): the sensors added since the search began, each `{"name"}`, and `lastscan` `"active"`, the search's start in UTC (`yyyy-MM-ddTHH:mm:ss`), or `"none"` | the same, a search open while joining is | `unit.rest_sensors` search |
| `POST /sensors` with a body (`createSensor`): a CLIP sensor of 18 types, six keys required (5), others not available (6), a type not CLIP 501, one not known 7, a uniqueid known 100, its state and config keys of legacy's lists; `[{"success": {"id"}}]`; no `added` event | the same, its items its type's resource file's, its id drawn as a sensor's; a state or config key refused before anything is made | `unit.rest_sensors` virtual; `integration.rest_actor` |
| A CLIP sensor's `PUT …/state`: every state item it has but `lux`, `dark` and `daylight`, derived from `lightlevel`; `config/offset` applied to a temperature; a presence's `duration` timer | **deviation**: every state item it has, `lux`, `dark` and `daylight` too, nothing derived and no timer (**open**: as evals of its type's file); `state.lastupdated` stamped by the item its file marks `"stamp": "state"` | `unit.rest_sensors` virtual |
| A CLIP sensor's `PUT …/config`: its keys; `battery`, `reachable` and `url` answered 608, legacy having no branch for them | **deviation**: every config item it has set | `unit.rest_sensors` virtual |
| `DELETE /sensors/<id>` of a CLIP sensor: deleted, its `deleted` event, its row deleted | the same | `unit.rest_sensors` virtual; `integration.rest_actor` |
| `DELETE /sensors/<id>` of a device's sensor (`deleteSensor`): the sensor marked deleted, its `deleted` event, its row deleted, then `reset` read, a reset asking the device to leave ten times; `{"id"}` or `{"/sensors/<id>/reset": bool}`; the sensor back with a new id when its device joins again | the same without a reset: the sensor hidden, its row deleted, its id never given again in this run, back with a new id when its device announces again; **deviation** with `reset: true`: the whole device deleted, as `DELETE /devices` (`delete-plan.md`; the owner, 2026-11-27, `sensors-plan.md` §4.3); `reset` checked before anything is deleted, where legacy deletes first; p4's own, which legacy has not: the core refusing the hide, 503 with internal error (901) "Internal error, 951", the queue's refusal | `unit.rest_sensors` delete; `unit.model` hidden |

## /schedules

The schedules (`schedule.h`, legacy's `schedules` table), as `rules-plan.md` maps them.
2026-11-27.

| Legacy | p4 | Suite |
| --- | --- | --- |
| `GET /schedules`: each schedule by its id, a QMap's order of the ids' text; `{}` for none | the same | `integration.rest_actor` |
| The object: `activation`, `autodelete`, `command` as given, `created`, `description`, `etag`, `localtime` when it has one, `name`, `starttime` of a timer, `status`, `time` (a time once's in UTC when only `localtime` was given) | the same | `integration.rest_actor`, `unit.schedule` |
| `POST /schedules` (`createSchedule`, `jsonToSchedule`): `command` with `address`, `method`, `body` and `time` or `localtime` required (5); a bad command or time 7; `name` at most 32, `description` at most 64, else ignored; `status`, `activation`, `autodelete`; id the lowest from 1 none holds; `[{"success": {"id"}}]` | the same; **deviations** (`rules-plan.md` §3): a duplicate name's suffix written; a body past 512 octets 7; 500 schedules, then 502 | `unit.schedule`, `unit.rest_schedules`, `integration.rest_actor` |
| Times: `YYYY-MM-DDThh:mm:ss`, `W<bbb>/Thh:mm:ss`, `PThh:mm:ss`, `R<nn>/PThh:mm:ss`, `A hh:mm:ss` a random delay; `time` UTC, `localtime` local | the same, local time at each time's offset | `unit.schedule` |
| `PUT /schedules/<id>` (`setScheduleAttributes`): `name`, `description`, `status`, `activation`, `command`, `autodelete`, `time` or `localtime`, each key's success; a bad value its error, 400; a time refused ends the call | the same; **deviations:** enabled again without a time its next firing from then, where legacy's fires at once; `PT…` keeps its seconds | `unit.schedule`, `unit.rest_schedules` |
| `DELETE /schedules/<id>`: `[{"success": "/schedules/<id> deleted."}]`; an unknown one two errors | the same; **deviation:** an unknown one resource not available alone | `integration.rest_actor` |
| Firing: a tick each second; a schedule due fires its command as a REST call to the lights', groups' and sensors' handlers, without a key check; a time once then deleted (`autodelete`) or disabled; a timer's repeats counted, its next run from now; late by 5 s or more not fired, a time once or a timer disabled; one schedule a tick | the same through `api_write`, every write of the API's; **deviations:** fired at its time on the core's deadline, no tick; every schedule due fires; a timer's next run from its last | `unit.schedule`, `integration.rest_actor` |
| `schedules` in `GET /api/<key>` | the same | `integration.rest_actor` |

## /rules

The rules (`rule.h`, legacy's `rules` table), as `rules-plan.md` maps them. 2026-11-27.

| Legacy | p4 | Suite |
| --- | --- | --- |
| `GET /rules`, `GET /rules/<id>`: `actions`, `conditions` each `value` as text, `created`, `etag`, `lasttriggered` (`"none"` before one), `name`, `owner` the key that made it, `periodic`, `status`, `timestriggered`; a QMap's order of the ids' text | the same; **deviation:** `owner` empty of a rule read from zll.db, whose owner column is never read (it holds a key) | `integration.rest_actor` |
| `POST /rules` (`createRule`): `name` (5; 1 to 64, else 7), 1 to 8 conditions and actions (5, 11), `status`, `periodic`; actions on groups, lights, schedules, scenes, sensors, rules or alarm systems or a webhook (608), PUT, POST, DELETE or GET (7), a body of JSON (2); conditions of an item there is (607); the lowest id from 1; owner the key; every error found listed | the same; **deviations:** the first error alone; a webhook 608 until `http_client` (`rules-plan.md` §4.3); a body past 512 octets 7; 500 rules, then 601 | `unit.rest_rules`, `integration.rest_actor` |
| Conditions: `eq`, `ne` (and the item changed when the event is its own), `gt`, `lt` (and it became so), `dx` (the one trigger; lastupdated and lastannounced at every set), `ddx`, `stable`, `in` and `not in` of `config/localtime` with weekdays; a sensor with `config/on` false holds none | the same | `unit.rule` |
| Triggers (`indexRuleTriggers`): a dx's item alone, a ddx's the localtime tick, else each condition's item but stable's; `periodic` a least interval | the same | `unit.rule` |
| `gt` and `lt` of `state/localtime` against a localtime | **open**: refused (607) until what Phoscon's app writes is known (`rules-plan.md` §3) | |
| Actions (`triggerRule`): in order, a REST call with the owner's key; a GET or DELETE, or an answer other than 200, ends the rest; `lasttriggered`, `timestriggered` | the same, through `api_write` after the event, never within it; a kept rule's action, its owner not read, of its own address | `unit.rule`, `unit.api_write`, `integration.rest_actor` |
| A condition's sensor or light by its id or its uniqueid; a resource missing disables the rule, an item missing holds no condition | the same | `unit.rule` |
| A kept rule's condition legacy's load cannot read: dropped, the rule run on the rest | **deviation:** the rule kept and never fired, as it would fire on fewer conditions than its maker wrote | `unit.rule` |
| A sensor's `state/lastupdated`, stamped at each state set, its own event a `dx` trigger | the same: told the rules at each state set | `integration.rest_actor` a switch's rule pressed twice |
| A 1 s tick of `config/localtime` always | **deviation:** a tick only while a rule waits on time (ddx, in, not in) | `unit.rule` |
| `PUT /rules/<id>` (`updateRule`): `name`, `status`, `periodic`, `actions`, `conditions`; one success holding each key's, `periodic` none; a key legacy has not 6; a PUT without `status` enables the rule | the same, the first error alone | `unit.rest_rules` |
| `DELETE /rules/<id>`: `[{"success": {"id"}}]` | the same | `integration.rest_actor` |
| `rules` in `GET /api/<key>` | the same | `integration.rest_actor` |

## /groups

The model's groups (`model_group.h`, legacy's `groups` table) and the groups its lights list
(their `nodes` rows' `groups`), as `groups-plan.md` maps them. 2026-11-27.

| Legacy | p4 | Held by |
| --- | --- | --- |
| `GET /groups`: every group by its id, a QMap's order of the ids' text, none deleted and not the All group (config `group0`) | the same | `unit.rest_groups` |
| `GET /groups/<id>`, `/groups/0` the All group, its `id` its address | the same | `unit.rest_groups` |
| `groupToMap`: `action` the last command's cached values (`on` false, `bri` and `sat` 127, `colormode` `hs` by default), `class` of a Room, `devicemembership`, `etag`, `id`, `lights` the lights that list it, `name`, `scenes`, `state` `any_on` and `all_on` of its reachable lights, `type`, `uniqueid` when set | the same; `etag` p4's, as a light's; `scenes` `[]` until scenes are served (`groups-plan.md` step 5) | `unit.rest_groups` |
| `hidden`, `multideviceids`, `lightsequence` with Phoscon's `Accept: vnd.ddel.v1` | **open**: the REST layer reads no `Accept` yet | |
| A group not known: 404, resource not available (3) | the same | `unit.rest_groups` |
| `POST /groups` (`createGroup`): `name` required (5), a string not empty once trimmed, of any length (7); `type` LightGroup, Luminaire, Lightsource or Room (7); a Room's `class`; `uniqueid` of 11 or 14 characters (7); the lowest address from 1 no group holds, a deleted one's included; `[{"success": {"id"}}]`; the table full 301 | **Deviation:** a name of at most 32 characters, as PUT takes (`groups-plan.md` §3); else the same | `unit.rest_groups` |
| `PUT /groups/<id>` (`setGroupAttributes`): `class`, `name` (trimmed, at most 32), `hidden`, `lights`, `multideviceids`, `lightsequence`, each key's success with its value; `lights` the group's lights after the call: a light not known its error (7) and no success of `lights`, none removed, 200; an element not a text 400; a light at its groups' limit 302 beside the success | the same; a group deleted 404 where legacy answers (`groups-plan.md` §3); a light's limit the model's 16 groups, where legacy counts the capacity a light's membership answer tells; a bad value's error alone, before anything is set; `lights`, `multideviceids` and `lightsequence` told as the body wrote them, where legacy writes them again from its parse | `unit.rest_groups` |
| `DELETE /groups/<id>` (`deleteGroup`): state deleted, its lights removed from it; `[{"success": {"id"}}]`; the All group, or a deleted one, 404 | the same; its scenes when scenes are served (`groups-plan.md` step 5); p4's own, which legacy has not: the core refusing it, 503 with internal error (901) "Internal error, 951", the queue's refusal | `unit.rest_groups` |
| A light added to a group or removed from it: Add Group, Remove Group to the light (`processGroupTasks`), one each 250 ms; Get Group Membership in the idle check, a group the light holds learnt, one no row has made as "Group <id>", one it lost added again | the same (`group.h`); a command sent again after 10 s, three times; **deviation:** a client's Remove Group sent again at each membership read that shows the light still holds the group, and a deleted group a light holds removed, not learnt (`groups-plan.md` §3); a Default Response of another status than SUCCESS ends it, as a light that has no Get Group Membership answers one | `unit.group` |
| `PUT /groups/<id>/action` (`setGroupState`): each key's command to the group's address, its success at `/groups/<id>/action/<key>`; `on` On or Off, `bri` below 256 Move to Level, with On/Off when `on` is beside it (and no On then), `ct`, `transitiontime`, `toggle` on when `any_on` is not; every member's items set at once | the same for `on`, `bri`, `ct`, `transitiontime`, `toggle`, one groupcast each, the generic command's frame; **deviations** (`groups-plan.md` §3, §4): every key checked first, the first fault alone; `{"on": false, "bri"}` off; `ct` taken into the command's range; a key not served `not available` (6); nothing set at once, each reachable member read back once the transition has passed; `/groups/0` served only with `--all-group`, which keeps every light in the All group as legacy does; **deviation:** no All group made where config2 has no `group0`, where legacy makes one at the first free address down from 0xfff0 | `unit.rest_groups`, `unit.model` group commands, `unit.group` read back |
| `GET /groups/<id>/scenes` (`getAllScenes`): each scene by its id, a QMap's order of the ids' text, its `lights`, `name`, `transitiontime`; `{}` for none | the same | `unit.rest_groups` |
| `GET …/scenes/<sid>` (`getSceneAttributes`): `lights` each `id`, `on`, `bri`, `transitiontime`, its colour (`colormode`, `ct`, `x` and `y` at most 0.9961, `hue` and `sat`) of a light with colour, `name`, `state` 0 | the same, a light with colour one with `state/colormode` | `unit.rest_groups` |
| A group's `scenes`: `id`, `name`, `transitiontime`, `lightcount`, the order they were made in; `action.scene` the last recalled | the same, by their id | `unit.rest_groups` |
| `POST /groups/<id>/scenes` (`createScene`): `name` (trimmed, at most 32; another scene's 100), `id` (0 to 255; one held 100), else the lowest free id from 1 (a deleted one's taken back), "Scene <id>" without a name; each reachable member's `on`, `bri` (at most 254), colour mode and its values, transition time 1 s; stored by groupcast: an empty Add Scene of its transition time (Enhanced in tenths below 1 s), then Store Scene; a light at its scene capacity 402 | the same; **deviations:** no 402, p4 keeps no light's scene capacity; Lighting Switch's scenes 2 and 3 not skipped | `unit.rest_groups`, `unit.group` |
| `PUT …/scenes/<sid>` (`setSceneAttributes`): `name` (trimmed, at most 32) | the same | `unit.rest_groups` |
| `PUT …/store` (`storeScene`): `transitiontime`, each reachable member's state taken anew, every light's transition time the scene's, stored again | the same | `unit.rest_groups`, `unit.group` |
| `PUT …/recall` (`recallScene`): Recall Scene groupcast; `next` and `prev` step from the last recalled among the group's scenes; `action.scene`; the members' items set from the scene at once | the same; **deviation** (`groups-plan.md` §4.1): nothing set at once, each reachable member read back after the scene's transition | `unit.rest_groups`, `unit.group` |
| `DELETE …/scenes/<sid>` (`deleteScene`): deleted, Remove Scene queued to each member, reachable or not | the same, each Remove Scene sent again without its answer, three times | `unit.rest_groups`, `unit.group` |
| A light taken out of a group (`deleteLightFromScenes`): out of the group's scenes, Remove Scene of each queued | out of its scenes; **deviation:** no Remove Scene, its Remove Group removes the group's scenes on the light (ZCL Groups cluster) | `unit.group` |
| `PUT …/scenes/<sid>/lights/<lid>/state` (`modifyScene`) | **open**: Add Scene with a light's extension fields | |
