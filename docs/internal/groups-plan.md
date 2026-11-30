# /groups and scenes

The owner, 2026-11-27, of whether `/groups` comes before rules and schedules: "groups rest
api should also be a part of the plan yes" (`rules-plan.md` §4). Sensors are
`sensors-plan.md`.

deCONZ v2's `/groups` and its scenes served from the model's groups (`model_group.h`, which
already keeps deCONZ v2's `groups` table for `config/group`), a light's membership and its
scenes kept on the light by a `group` behaviour (`layers-plan.md` §1). **After reading**
you know what deCONZ v2 does, how p4 maps it, what is the owner's to decide, and the order
it is built in.

## 1. What deCONZ v2 does

`rest_groups.cpp`, about 3 600 lines; `/scenes` at the top is a stub that answers `{}`.
deCONZ v2 is de_web `ebb7216`.

| Call | deCONZ v2 |
| --- | --- |
| `GET /groups`, `GET /groups/<id>` | every group but the deleted and the "All" group, or one; `/groups/0` is "All", its id its address; 304 against the ETag |
| The object | `action` (the last command's values, not the lights'), `state` `any_on` and `all_on`, `name`, `type`, `class` of a Room, `uniqueid`, `id`, `etag`, `devicemembership`, `lights`, `scenes` (`id`, `name`, `transitiontime`, `lightcount`); with Phoscon's `Accept: vnd.ddel.v1` also `hidden`, `multideviceids`, `lightsequence` |
| `POST /groups` | `name` required; `type` LightGroup, Luminaire, Lightsource or Room, `class` of 40 for a Room; the lowest address from 1 that no group has, a deleted one's included; full 301 |
| `PUT /groups/<id>` | `name` (32 at most), `lights`, `hidden`, `class`, `lightsequence`, `multideviceids` |
| `PUT /groups/<id>/action` | `on`, `toggle`, `bri`, `bri_inc`, `hue`, `sat`, `xy`, `ct`, `ct_inc`, `alert`, `effect`, `colorloopspeed`, `transitiontime`, `ontime`; one groupcast, endpoint 0xFF; the members' items set at once, an event each |
| `DELETE /groups/<id>` | marked deleted, its scenes gone, Remove Group queued for each light |
| Scenes | `POST /groups/<id>/scenes` (a name, unique; the reachable members' states taken, Add Scene and Store Scene groupcast); `GET` the list and one; `PUT …/scenes/<sid>` the name; `…/store`, `…/recall` (`<sid>`, `next`, `prev`); `…/lights/<lid>/state`; `DELETE` |
| Membership | each light's groups and scenes to add or remove, one command to one light each 250 ms in turn, paused while the queue is busy; Get Group Membership every 30 min of a light heard in the last 5, which adds groups the light has and re-adds what it lost |
| "All" | at the start the first address free from 0xFFF0 down, kept as config `group0`; every light added to it |
| `any_on`, `all_on` | of the reachable members, at a member's `state/on` or `reachable` change |
| Events | `changed` of `state` and of `name` or `class`; `deleted`; never `added`; `scene-called` only for a Recall Scene heard on air |
| zll.db | `groups` (`gid` in hex, name, state, mids, devicemembership, lightsequence, hidden, type, class, uniqueid), a deleted one kept; `scenes` (`gsid`, gid, sid, name, transitiontime, `lights` as JSON); a light's groups in `nodes.groups` |

deCONZ v2 learns no scene from a device: `readSceneMembership` has no caller.

## 2. The shape

- **Groups in the model**, as now (`model_group.h`): deCONZ v2's rows read and written, ids
  as deCONZ v2 draws them; a group's lights from the lights' memberships, which the model
  holds as data.
- **A `group` behaviour** keeps each light's membership and scenes on the light: Add
  Group, Remove Group, Get Group Membership, the Scenes cluster's commands, each a command
  file in `devices/generic/commands/` as a light's state commands are, paced by the device
  layer's budget until `aps_scheduler` holds it.
- **A group's action is one request to the group's address**, the members' commands of
  `/lights` (`on`, `bri`, `ct`, `xy`, …) sent once as a groupcast, not to each light: the
  device layer's requests take a group address, which `net` already carries.
- **`any_on` and `all_on`** from the members' items, at their events.
- **REST**: `rest_groups.c`, a face of the model's groups as `/lights` is of its lights;
  a write through `api_write` once it exists (`rules-plan.md`).

## 3. deCONZ v2's bugs: kept or not

Each a proposed row of `http-parity.md`, the owner's to settle in the golden rules.

| deCONZ v2 | Proposed |
| --- | --- |
| `{"on": false, "bri": N}` turns the lights on (Move to Level with On/Off) | **deviation**: off, as `/lights` already is |
| An action's keys checked one by one, the ones before a bad one sent | **deviation**: every key checked first, the first fault refusing the call |
| `ct` unchecked; `xy` out of range an error and 200 | **deviation**: `ct` taken into range, `xy` out of 0 to 1 error 7, the call refused |
| `open` of the wrong type: error 7 naming `on` | **deviation**: naming `open` |
| `ct_inc`'s success at `/action/ct`, with the group's `ct`, which its update's inverted test leaves as it was | the same address; **deviation**: the `ct` it leaves, clipped to 153 to 500 as deCONZ v2 means to |
| An unknown key ignored | **deviation**: not available (6), the call refused |
| Off sent first | **deviation**: last, as `/lights` sends it |
| `on` stops each member's colour loop, by a command to it | **deviation**: not stopped; `effect` `none` stops it |
| A group of no light: its keys answered, nothing sent | **deviation**: busy (901, 503), as before |
| `ct_inc` beside `ct`: 8 at `/groups/<id>`, naming `/lights/<id>/ct_inc` | **deviation**: 8 at `/groups/<id>/action/ct_inc`, naming `ct_inc` |
| `POST /groups` takes a name of any length, PUT 32 | **deviation**: 32 both |
| A PUT to a deleted group answered | **deviation**: resource not available (3) |
| No `added` event | **deviation**: sent, as a light's |
| `DEV_AllocateGroup` makes a group at a deleted one's address | **deviation**: a deleted one's address never drawn, as `POST /groups` |
| A lost Remove Group never sent again | **deviation**: sent again until a Get Group Membership shows it gone |
| A light at its groups' limit: error 302 and still in the success | the same |

## 4. Questions for the owner

1. **The members' state after a group action.** deCONZ v2 sets every member's items at once,
   unreachable ones too, and a report corrects them later; p4's items are what the device
   said (`state-change-parity.md`). Proposed: each reachable member read back once its
   groupcast is confirmed, paced, its items set from the answers; nothing set at once.
2. **The "All" group.** deCONZ v2 adds every light to it, a write to every light. Proposed: as
   deCONZ v2, since Phoscon's app and rules use `/groups/0`. The owner, 2026-11-30: "the
   /group/0 is actually not Zigbee group zero but some group with a specifiy ID, and for
   the all off functionality devices need to be explicitly put into that group. it's ok
   not to implement this and just have stub which returns an API error". So
   `/groups/0/action` answers 404, 3, and `--all-group` is removed (the owner, 2026-11-30:
   "yes remove it").
3. **Phoscon's own keys** (`hidden`, `lightsequence`, `multideviceids`). Proposed: kept and
   answered with `Accept: vnd.ddel.v1` alone, as deCONZ v2.

Step 1 built 2026-11-27: `GET /groups`, `/groups/<id>`, `groups` in `GET /api/<key>` and a
light's `config.groups`, from the groups' rows and the lights' `nodes.groups`
(`http-parity.md` /groups).

4. **bri and ct at once on IKEA bulbs.** On the bench (2026-11-27) bulbs 5 and 6 (IKEA)
   given Move to Level with On/Off and Move to Colour Temperature one after the other end
   at bri 3 to 5, whatever bri was asked; each alone lands where asked. `/lights` does the
   same to one bulb, so it is not the groupcast's. deCONZ v2 spaces a group's frames 50 ms apart
   (`groupdelay`) and a light's by its task queue, neither waiting for a transition.
   Proposed: a light's or a group's next command sent once the last one's transition has
   passed, for every light; until the owner says, p4 sends a group's frames one after the
   other as the network takes them, without deCONZ v2's 50 ms between them.
   homebridge-deconz sends such a pair with `transitiontime` 0 to a light whose
   `capabilities.transition_block` is true, a `cap/` item its DDF may list; other clients
   do not.

The owner, 2026-11-27, of the plans as a whole: "ok proceed till finished". The
first three questions above are built as proposed, pending the owner's confirmation, not as
decisions; the fourth is not built.

## 5. Steps

Each with its suites, green in the three builds, and its rows in `http-parity.md` and
`keep-parity.md`.

1. **Membership as data**: a light's groups read from `nodes.groups` and written back;
   `GET /groups`, `GET /groups/<id>`, `groups` in `GET /api/<key>`, a light's
   `config.groups` (`unit.model_group`, `unit.rest_groups`).
2. **`group` keeps the lights**: Add Group, Remove Group, Get Group Membership as command
   files; `POST`, `PUT` and `DELETE /groups/<id>` (`unit.group`, `sim.model` a bulb added
   and removed). *Built 2026-11-27*, with two departures from this step. The three commands
   are written in C by the `group` module (`src/group/group.h`), not as command files: their
   frames are fixed and each answer is matched to the command that asked it, so the interpreter
   would add nothing. The suites are `unit.group` and `unit.rest_groups`, not `sim.model`: the
   simulated air has no bulb that answers the Groups cluster, so the bench checks it on air.
   `integration.rest_actor` holds the calls through the core: a group made, read, renamed,
   listed and deleted, its row left `deleted` (2026-11-28).
   On the bench (9d9489d): a group made, bulb 5 added and removed, each command one request
   and one answer, no Default Response back; the group deleted, its row left `deleted` as
   deCONZ v2 leaves it. The membership reads learnt nothing; light 8 answers Get Group
   Membership with UNSUP_COMMAND, which ends its read.
3. **The action**: a request to a group address; `PUT /groups/<id>/action` for the keys
   `/lights` serves; `any_on`, `all_on` and the events (`unit.rest_groups`, `sim.model` a
   groupcast that switches two bulbs). *Built 2026-11-27*: `Device_RequestGroup` makes each
   generic command's frame with a member it is offered to and sends it to the group's
   address; the group behaviour reads each reachable member back once the transition has
   passed (`Device_ReadNow`), as §4.1 proposes; a group's `changed` event at each change of a
   member's state. Its suites are `unit.model`, `unit.group` and `unit.rest_groups`; the
   simulated air has no bulb, so the bench switches a group of real ones. On the bench
   (0b16575): a group of bulbs 5 and 6 switched on at bri 100 and off, each bulb's reports
   and the group's `any_on` and `all_on` events as they changed; then bri 120 with ct 400 left
   the bulbs at bri 100 and 3, ct 400 (§4.4). deCONZ v2's other keys *built 2026-11-30*
   (`homebridge-plan.md` step 2): `hue`, `sat`, `xy`, `ct_inc`, `bri_inc` and `wrap`,
   `alert`, `effect` and `colorloopspeed`, each a generic command, the colour loop kept in the
   action; each command made with the first member offered it, one none is offered left out
   (`unit.rest_groups`, `unit.model`, `unit.group`).
4. **"All"**, after §4.2. *Built 2026-11-27*: the group read and left alone, its action
   404, 3 by `0` or its own id (`unit.group`, `unit.rest_groups`).
5. **Scenes**: `scenes` kept; create, store, recall, a light's state, delete; `scene-called`
   for a Recall heard (`unit.scene`, `unit.rest_groups` scenes, `sim.model`). *Built
   2026-11-27*, but a light's state in a scene (`…/lights/<lid>/state`) and `scene-called`:
   the scenes in the model (`model_scene.h`) and deCONZ v2's table, rows as deCONZ v2 writes them;
   made, stored and recalled by groupcast as deCONZ v2's, deleted by Remove Scene to each member,
   whose answers the group behaviour takes; a recall's members read back as §4.1 proposes
   (`unit.model_keep`, `unit.group`, `unit.rest_groups`). On the bench (ec7a661): a scene of
   bulbs 5 and 6 made, its row as deCONZ v2 writes one; the group dimmed to 60 and the scene
   recalled, both bulbs back at 254 and their colour temperatures; deleted, each bulb's
   Remove Scene answered and its row deleted; no Default Response UNSUP_COMMAND in the run.
6. **Later**: `DELETE /lights/<id>/groups` and `…/scenes`, a window covering's `open`, cascade
   groups.

Home Assistant reads every group's `state` and `scenes` at its start (`lights-plan.md` §5),
so step 1 is its; a client that switches rooms needs step 3, one that uses scenes step 5.
Built between sensors' steps 1 to 5 and schedules (`rules-plan.md`).
