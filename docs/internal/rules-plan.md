# Rules and schedules

The owner, 2026-11-27: "lets plan to make more feature parity for a public release. the
rest-api should support sensors rules and schedules as well, for sensors in the same
manner as lights layered on top of /devices". Sensors are `sensors-plan.md`.

A rule runs actions when its conditions on items hold; a schedule runs one command at a
time. Both are deCONZ v2's REST writes, run by p4 itself. **After reading** you know what
deCONZ v2 does, where each part sits in p4's layers, which of deCONZ v2's bugs p4 is proposed
to keep, and the order it is built in.

## 1. What deCONZ v2 does

`rest_rules.cpp` and `rule.cpp`, about 2 400 lines; `rest_schedules.cpp`, 1 400. deCONZ v2 is
de_web `ebb7216`.

**Rules.**

| Part | deCONZ v2 |
| --- | --- |
| Calls | `GET /rules`, `GET /rules/<id>`, `POST /rules`, `PUT` (or `PATCH`) and `DELETE /rules/<id>`; 1 to 8 conditions and actions (5, 11), a name of 1 to 64 characters, `status` `enabled` or `disabled`, `periodic` an integer; a PUT's success per key, `periodic` none |
| The object | `name`, `owner` (the key that made it), `created`, `lasttriggered` (`"none"` until then), `timestriggered`, `status`, `periodic`, `conditions` (each `value` as text), `actions`, `etag` |
| Conditions | an address of `/sensors`, `/lights`, `/groups`, `/config` or `/alarmsystems`, its item found by the address's end; `eq`, `ne`, `gt`, `lt`, `dx`, `ddx`, `stable`, `in`, `not in`; values as integers |
| Triggers | an item's event on every set, its previous value with it; a `dx` condition the only trigger of its rule, a `ddx` one the 1 s `config/localtime` tick; a rule fires when every condition holds and the event's item is a trigger; `periodic` a least interval, not a timer |
| Actions | in order, at once, each a REST call with the owner's key put into its path, to groups, lights, scenes, schedules, sensors, rules, config or alarm systems, or a webhook (`http…`); a GET, a DELETE, or an answer other than 200 ends the rest |
| zll.db | `rules`: `rid`, name, created, etag, lasttriggered, owner, status, timestriggered, actions, conditions, periodic; `lasttriggered` and `timestriggered` not read back |
| Events | none |

**Schedules.**

| Part | deCONZ v2 |
| --- | --- |
| Calls | `GET /schedules`, `GET /schedules/<id>`, `POST /schedules`, `PUT` (or `PATCH`) and `DELETE /schedules/<id>`; `command` (`address`, `method`, `body`) and `time` or `localtime` required (5) |
| The object | `name`, `description`, `command`, `time`, `localtime` when set, `status`, `activation`, `autodelete`, `created`, `starttime` of a timer, `etag` |
| Times | `YYYY-MM-DDThh:mm:ss` once; `W<bbb>/Thh:mm:ss` on weekdays (Monday 64, Sunday 1); `PThh:mm:ss` a timer, `R<nn>/PT…` repeated (`R` or `R00` without end); `A hh:mm:ss` a random delay added; `time` UTC, `localtime` the process's local time |
| Firing | a tick each second; once a time is reached, within 5 s, its command, as a REST call without a key check, its address the whole `/api/<key>/…`, to lights, groups or sensors; then deleted (`autodelete`) or disabled, a repeat counted down |
| zll.db | `schedules`: `id`, `json` |
| Events | none |

Neither Home Assistant's library nor any other public client found reads rules or
schedules; Phoscon's app writes rules for switches, and a gateway moved from deCONZ v2 brings
its file's rules and schedules with it, which p4 has to run as deCONZ v2 ran them.

## 2. The shape

As `layers-plan.md` §1 lays it out:

- **`api_write`** makes a deCONZ v2 write, an address, a method and a body, a typed action
  once, and gives it to the behaviour that owns it. REST's own writes go through it too
  ("Read the view; write through `api_write`"), so a rule's action and a client's PUT of
  the same address are one path: `PUT /lights/<id>/state` today, sensors' and groups'
  writes as they come.
- **`rule` and `schedule`** are behaviours on the model's events, peers of `device` and
  `zcl_server`. A rule's conditions read items through the model's view; its trigger is
  `MODEL_EVENT_ITEM_SET` and `…_CHANGED`. A schedule's and a rule's time is the core's one
  deadline (`layers-plan.md`, `core`).
- **REST** holds the routes `rest_rules.c` and `rest_schedules.c`: validation and the
  objects, the rule or schedule given to its behaviour.
- **`keep`** reads and writes `rules` and `schedules` as deCONZ v2's columns, its values
  bound, never spliced into the SQL as deCONZ v2's are.
- **Local time** is the platform's (`pl_posix.c`, `DcTime_OffsetAt` across a change),
  `config/localtime` and `config/timezone` the gateway's.

What the model has not yet: an item's value before its last set, which `eq`, `gt`, `lt`
and `dx` compare against (`ModelEvent` carries the item, not its previous value); the
wall time of its last set, beside `changedAtS`, for `stable` and `ddx`. Both are step 1's.

## 3. deCONZ v2's bugs: kept or not

Each a proposed row of `http-parity.md`; the owner's to settle in the golden rules.

| deCONZ v2 | Proposed |
| --- | --- |
| `not stable` not parsed: 607 on a POST, the condition dropped when read back | **deviation**: parsed |
| `gt` and `lt` of `state/localtime` against a localtime compare the other way round | **open**: kept until what Phoscon's app writes is known |
| `GET /rules` leaves out an action whose body does not parse, `GET /rules/<id>` keeps it | **deviation**: both keep it |
| An action's body has every space removed, inside strings too | **deviation**: kept as written |
| An action's GET or DELETE, or an answer other than 200, ends the actions after it | the same |
| `lasttriggered` and `timestriggered` not read back | the same |
| A PUT without `status` enables the rule | the same |
| One schedule fired a tick; the sixth due in one second and later disabled unfired | **deviation**: every one due fires |
| A PUT of `PT…` drops its seconds | **deviation**: kept |
| A schedule disabled and enabled again without a time fires at once | **deviation**: its next time from the enable |
| A timer's next run `now + timeout`, so it drifts | **deviation**: from its last end |
| A duplicate name's suffix kept in memory, never written | **deviation**: written |
| `DELETE` of an unknown schedule: two errors | **deviation**: resource not available alone |
| A schedule's address read without a length check | **deviation**: a short one invalid value (7) |
| A `'` in a name or a body breaks the SQL | **deviation**: values bound |
| A 1 s tick always, for rules' `config/localtime` | **deviation**: a deadline only while a rule or schedule waits on time |

## 4. Questions for the owner

1. **`/groups` before rules and schedules?** Phoscon's rules for switches and most
   schedules act on `/groups/<id>/action` and `/scenes`, which p4 does not serve; without
   them a rule or schedule can act on lights and sensors only. Proposed: a plan of
   `/groups` and scenes, as a face of the model's groups (`model_group.c`), between
   sensors' steps 1 to 5 and schedules.
2. **Sizes.** deCONZ v2's caps are 500 rules and 500 schedules, which it never enforces, 8
   conditions and 8 actions; a body has no bound. Proposed: 500 of each, each body 512
   octets at most (7 past it), the text in one pool, a full pool 502 (list full),
   counted; checked against the budget with `memory-map.py`. Since 2026-12-10 the counts are
   the memory configuration's (`docs/concepts/memory.md`), more rules than deCONZ v2's 500.
3. **Webhooks** (an action of `http…`) need `http_client`, which is not built. Proposed:
   refused with 608 until it is.

The owner's answers, 2026-11-27: of 1, "groups rest api should also be a part of the plan
yes" (`groups-plan.md`); of 2 and 3, "yes lets start with that".

Of a rule's and a schedule's actions run through the REST API's routes (the runner) or
through a typed `api_write` (then named `rule_action`), the owner, 2026-11-28: "Ok let's do as you suggest", to the
proposal: `api_write` built step by step, lights' state and groups' action first, as
Phoscon's switch rules use them, a client's `PUT` of the same address through it too; the
runner kept for every other address until its write is mapped.

## 5. Steps

Each with its suites, green in the three builds, and its rows in `http-parity.md` and
`keep-parity.md`.

1. **The model's part**: an item's previous value with its set event, the time of its last
   set; deCONZ v2's `config/localtime` and `config/timezone` (`unit.model`). *Built 2026-11-27*:
   `ModelEvent.previous`, `ModelItem.setAtS`; `/config`'s `UTC`, `localtime` and `timezone`
   from the system's zone.
2. **`api_write`**: an address, a method and a body a typed action; `PUT /lights/<id>/state`
   through it, unchanged on the wire (`unit.api_write`, `unit.rest_lights`). *Begun 2026-11-28*,
   as the owner chose: `src/api_write/` reads `PUT /lights/<id>/state` and
   `PUT /groups/<id>/action`, with deCONZ v2's `/api/<key>` or without, into a light's or a group's
   commands, which REST's calls and a rule's or a schedule's action both take; a light not
   reachable or a request refused answers 200 as deCONZ v2's, so a rule's next action runs.
   *Built 2026-11-28*: every write of the API's but `/devices` mapped (§6), the runner and its
   placeholder key removed; each write's effects through one sink the core gives
   (`core_action.c`), the REST API's calls and a rule's or a schedule's action alike
   (`unit.api_write`, `unit.model`, the REST suites, `integration.rest_actor`).
3. **Schedules**: `schedules` kept; the calls; the times and their next firing, local and
   UTC, across a change of offset; firing through `api_write` (`unit.schedule`,
   `unit.rest_schedules`, `sim.model` a timer that switches a plug). *Built 2026-11-27*,
   before step 1 and step 2, which schedules do not need, its command first run through the
   REST API's routes, now through `api_write` (step 2). The `schedule` module (`src/schedule/schedule.h`) beside
   `group`; `unit.schedule`, `unit.model_keep`, `integration.rest_actor` a timer that sets a
   CLIP flag. On the bench (1c2a67b): two timers on bulb 5, bri 200 after 5 s and 254 after
   12 s, each run at its time and deleted after, as `autodelete` asks.
   A call's answers are written by `rest_schedules.c` (`unit.rest_schedules`) from the
   schedule's typed refusals and each key's outcome; reading its times stays the schedule's,
   whose JSON is its row (2026-11-28).
4. **Rules**: `rules` kept; the calls and their validation; the conditions and triggers,
   every operator; the actions through `api_write` (`unit.rule`, `unit.rest_rules`,
   `sim.model` a RODRET's `buttonevent` switching a light). *Built 2026-11-27*, the actions
   run through the REST actor's routes as a schedule's command is (step 3), after the event,
   never within it. The `rule` module (`src/rule/rule.h`) beside `schedule`; the owner column,
   which holds a key, never read; `unit.rule`, `unit.model_keep`, `integration.rest_actor` a
   rule that sets one CLIP flag when another turns true. A call's body is read and answered by
   `rest_rules.c` (`unit.rest_rules`), the rule taking a typed `RuleInput`, its conditions and
   actions checked by `rule` (2026-11-28). On the bench (d7398eb): a rule on
   bulb 5's `bri` eq 200 set bulb 6 to 200 as bulb 5 reported 200, counted once; then
   deleted, both bulbs back at 254, its row gone.
5. **Later**: webhooks with `http_client`; `/alarmsystems`. Actions on `/rules`,
   `/schedules` and `/config` are no longer later: the owner, 2026-11-28, "Let's implement
   the remaining so we get clean rules and schedules code", every write the runner reaches
   mapped by `api_write` and the runner removed (§6).

## 6. `api_write`'s writes

Every write a rule's or a schedule's action can reach: each of the REST API's but `/devices`, a
rule's of the resources `Rules_CheckActions` takes, a schedule's of any. PATCH is PUT where p4's
REST API takes it. `/alarmsystems` and a top-level `/scenes` have no route in p4: a 404 either
way. A path is routed by `api_path`'s one table of deCONZ v2's paths, the REST API's calls and a
rule's or a schedule's action alike. A GET changes nothing and answers 200 for a path that has GET
and its object there, a scene its own; a rule never runs one, as deCONZ v2's `triggerRule` runs PUT
and POST alone, and a schedule's answer is only counted. Each write's answers are given by `api_write`
as deCONZ v2's list, its errors and its successes with their values, and the status deCONZ v2 answers
with, which a rule's next action depends on; the REST API writes them out.

| Write | Made by | Pinned by |
| --- | --- | --- |
| `PUT /lights/<id>/state` | `api_write_light.c` | `unit.model` |
| `PUT /groups/<id>/action`; `POST /groups`, `PUT` and `DELETE /groups/<id>` | `api_write_group.c` | `unit.rest_groups`, `unit.api_write` |
| `POST /groups/<id>/scenes`, `PUT` and `DELETE …/scenes/<sid>`, `…/store`, `…/recall` | `api_write_scene.c` | `unit.rest_groups`, `unit.api_write` |
| `POST /sensors`, `PUT` and `DELETE /sensors/<id>`, `…/config`, `…/state` | `api_write_sensor.c` | `unit.rest_sensors`, `integration.rest_actor` |
| `POST /rules`, `PUT` and `DELETE /rules/<id>` | `api_write_rule.c` | `unit.rest_rules`, `unit.api_write` |
| `POST /schedules`, `PUT` and `DELETE /schedules/<id>` | `api_write_schedule.c`, the schedule's own reading | `unit.rest_schedules`, `unit.api_write` |
| `PUT /config` | `api_write_config.c` | `integration.rest_actor` |

A rule's or a schedule's action that writes rules or schedules runs while they are turned
(`unit.api_write`): a rule's action disabling the rule itself or another, each counted once; a
schedule's command making a rule, its owner the key in the command's address; one deleting its
own schedule, gone; one giving its own timer a new time, ended with the run as a timer's last
run is. A rule's action of `/rules` alone is refused, as deCONZ v2's address of fewer than two
parts, so a rule makes no rule.

Schedules come first: one command, no conditions, and the time and `api_write` they need
are the rules'. A gateway moved from deCONZ v2 runs its rules and schedules once steps 1 to 4
and `/groups` are built.
