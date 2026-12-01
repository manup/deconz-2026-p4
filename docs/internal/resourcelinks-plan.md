# /resourcelinks

The owner, 2026-11-30: "now lets plan to also support /resourcelinks rest api, and review
with sub agent and golden rules".

A resource link is a named list of addresses that a client keeps on the gateway to tie its
own setups together; the gateway stores it and never acts on it. **After reading** you know
what deCONZ v2 does, who writes links, where they sit in p4's layers, which of deCONZ v2's
bugs p4 is proposed to keep, what the owner decided, and the order it is built in.

## 1. What deCONZ v2 does

`rest_resourcelinks.cpp`, 360 lines; the rows in `database.cpp`. deCONZ v2 is de_web
`ebb7216`.

| Part | deCONZ v2 |
| --- | --- |
| Calls | `GET /resourcelinks`, `GET /resourcelinks/<id>`, `POST /resourcelinks`, `PUT` (or `PATCH`) and `DELETE /resourcelinks/<id>`; any other path or method not handled |
| The object | the body as it was posted, `type` set to `"Link"`, `owner` the API key of the path, `description` `""` and `recycle` false when not given; served as a QVariantMap, its members in their names' order: `classid`, `description`, `links`, `name`, `owner`, `recycle`, `type`; numbers and strings written again as `Json::serialize` writes them |
| `GET /resourcelinks` | every link not deleted, in a QMap's order of the ids' text; `{}` when none |
| `GET /resourcelinks/<id>` | the link, its id compared as text; else 404, 3 |
| A body | any JSON value, text after it ignored, taken by `toMap()`: one that is no object is an object of no key; one that does not parse 400, 2, at `/resourcelinks` |
| `POST /resourcelinks` | `name`, `classid`, `links` required, each missing one listed in that order, 5 `invalid/missing parameters in body` at `/resourcelinks/<key>`, nothing else checked then; then each key in its name's order, every fault listed: one not of `name`, `description`, `type`, `classid`, `links`, `recycle` 6, one of the wrong type 7 (`name`, `description`, `type` a string, `classid` a number, `links` a list, `recycle` a bool), its text `QVariant::toString`'s, whole, empty of a list, an object or null; a list's items never checked; the lowest id from 1 that no link has, a deleted one's included, so an id is not given twice in a run; `[{"success": {"id": "<id>"}}]` |
| `PUT /resourcelinks/<id>` | an unknown id 404, 3, before the body is read; `type` not available (6), every other check as a POST's, every fault listed; then each key set, its success `{"/resourcelinks/<id>/<key>": value}` in the keys' order; a body of no key `[]`, the link saved again |
| `DELETE /resourcelinks/<id>` | marked deleted, `[{"success": "/resourcelinks/<id> deleted."}]`; an unknown id 404, 3 |
| Caps | `MAX_RESOURCELINKS` 100, shown by `/capabilities`, never enforced; no bound on a name, a list or a body |
| Full state | `GET /api/<apikey>`'s `resourcelinks`, the same map as `GET /resourcelinks` |
| zll.db | `resourcelinks (id TEXT PRIMARY KEY, json TEXT)`, made where it is not; every row read whole and served by its id as it is, an empty or NULL one's too (its empty-id check is never reached); a `json` that does not parse skips the row, an empty or NULL one is a link of `description` alone; `description` `""` where it is missing, null, a list or an object; written by `REPLACE INTO` and `DELETE`, its values spliced into the SQL |
| Events | none |

deCONZ v2 reads no link: no rule, schedule or delete looks into one. A rule's action on
`/resourcelinks` is refused (608), as `checkActions` has no such resource; a schedule's
command of one does nothing, as `scheduleTimerFired` hands lights, groups and sensors alone.

**Who writes them.** Phoscon's app: a switch's setup (`classid` 3001 to 3100) links its
group, its sensor, the rules it made and links of its own; a motion sensor's control (2020)
links a group and a `/userparameter/<id>`. The app reads `classid`, `links`, `name` and
`description`, never `owner`. homebridge-deconz (`lib/DeconzAccessory/Gateway.js`,
`0d82ea5`) reads `GET /resourcelinks` at every poll but the first, which reads the full
state; it keeps a link of its own, `name` `homebridge-deconz`, `description` `migration`,
`classid` 1, its `links` every resource it shows, sorted, made by a POST, its `links` set
by a PUT at each change, deleted at the end; it takes that link for its own only while
`owner` is its own key, and makes a new one when not. It also reads links of that name
with `description` `blacklist` or `splitdevice` that a user makes, their `links` the
lights and sensors to hide or to split. Hue-style apps write their own classids. In the reference
`zll.db` of `phoscon_analyzer`: 43 links, ids up to 65, each a number, each JSON at most
382 octets and 18 addresses, every address a string of `/groups`, `/lights`, `/sensors`,
`/scenes`, `/rules`, `/resourcelinks` or `/userparameter`, every row of the seven members
deCONZ v2 writes.

p4 today answers `{}` in the full state and 404 for `/resourcelinks`, and leaves the table
as it is: a gateway moved from deCONZ v2 keeps its links, unseen, and homebridge-deconz's
every poll after the first ends at the 404.

## 2. The shape

As `layers-plan.md` §1 lays it out:

- **The model** holds the links as data (`model_resourcelink.c`, `ModelResourceLinks`),
  beside its groups and scenes: a link has no behaviour, so no behaviour module owns it.
  Each link is its id, its JSON in deCONZ v2's order (`json_canon.h`) in one pool of text,
  and whether its row is to be written or deleted. It takes the values a call gives, each a JSON
  value as deCONZ v2 writes it, never a body. Pure, the caller's struct.
- **`api_path`** routes `/resourcelinks` and `/resourcelinks/<id>` in its one table
  (`API_ROUTE_RESOURCELINKS`, `API_ROUTE_RESOURCELINK`), the id by `ModelRestId_Parse`.
- **`api_write`** reads and checks a body and answers it (`api_write_resourcelink.c`): every
  fault of §1 listed, deCONZ v2's errors and successes as `ApiWriteAnswer`, a PUT's echo
  of `links` from the body's own text; the typed values then go to the core's sink,
  `makeResourceLink`, `setResourceLink`, `deleteResourceLink` (`core_action.c`). A rule's
  action of `/resourcelinks` stays refused (608), as deCONZ v2's; a schedule's command
  reaches it (§3).
- **`api_state`** finds a link for a GET; **REST** holds `rest_resourcelinks_api.c`, the
  routes, and `rest_resourcelinks.c`, the objects alone, as `/schedules` has them;
  `rest_config_api.c` writes them into the full state.
- **The core** restores the links at the start, as `coreActorRestoreSchedules`, and hands
  the rows due to the store with the schedules'.
- **Keep**: `model_keep_resourcelink.c`, `ModelKeptResourceLinks` in `ModelKept`, the table
  in `model_keep.c`'s schema, `CREATE TABLE IF NOT EXISTS` as deCONZ v2 makes it, values
  bound.

**A link's `owner` is an API key**, the one of the path that made it, inside `json`, kept
and served as deCONZ v2 does, to every API key (the owner, 2026-11-30: "lets keep it
simple for now and dont use a hash but the actual field like v2 does"). Phoscon's app
never reads it; homebridge-deconz takes its link for its own while `owner` is its key, so
it finds it again after a restart of p4 as after one of deCONZ v2. As every key, it is
never logged, nor any row's text, a failed write's included.

JSON is read by p4's own parser alone, never by SQLite's JSON functions (the owner,
2026-11-30: "lets not use sqlite json functions but our own"). A row is read as
`SELECT id, json FROM resourcelinks`, written again by `json_canon.h` in deCONZ v2's
order, and kept whole; a row of bad JSON, of no object, of none or of a member twice is
skipped and counted, and the read goes on. A link's row is written whole, bound, as
deCONZ v2's `REPLACE INTO`.

A link's addresses are kept as text: p4 checks none, follows none and changes none when a
group, a rule or a sensor they name is deleted, as deCONZ v2.

## 3. deCONZ v2's bugs: kept or not

Each a proposed row of `http-parity.md` and `keep-parity.md`.

| deCONZ v2 | Proposed |
| --- | --- |
| Every missing key and every bad key listed, not the first alone | the same, where rules and groups answer the first alone: a link's checks are few and cheap, and a client may read all of them |
| A body that is no object, or an object of no key: a POST's three 5, a PUT's `[]` | the same, read by the body's reader, which answers 2 for it in every other write |
| Every key of a body listed whole, its error text whole | **deviation**: the body's reader's 24 keys and names of 32 octets, as every write of p4's; the text of a value cut at 47 octets |
| Text after a body's JSON ignored | as p4's other writes read a body |
| An id not given again in a run, given again after a restart | the same: a link naming `/resourcelinks/<id>` of one deleted names no new one in the run; every id of the table marked at the read, a row skipped or past the cap included, so no row is overwritten |
| A row of an empty, NULL or non-numeric id, or an id past 65535, served by it | **deviation**: skipped, counted, left in the table, its id held; deCONZ v2 draws numbers alone |
| A row of empty, NULL or non-object `json` served as a link of `description` alone | **deviation**: skipped, counted, left in the table |
| A row of a member twice read as its last | **deviation**: skipped, counted, left in the table |
| `description` `""` where null, a list or an object | the same |
| `MAX_RESOURCELINKS` never enforced; no bound on a link | **deviation**: bounds, §4 |
| Numbers written as a double (`classid` `3001.0` as `3001`), a POST's, a PUT's echo and a kept row's | the same for `classid`; **deviation**: a number within `links`, which no client writes, as it was written |
| Strings written again (`\/` as `/`, `é` as `é`) | **deviation**: as they were written, as `json_canon.h` keeps them |
| A `'` in a name or a description breaks the SQL; the link served, its row never written | **deviation**: values bound |
| A schedule's command of `/resourcelinks` does nothing | **deviation**: it writes the link, as p4's schedules reach every write (`http-parity.md` /schedules); its `owner` the key in the command's address, else `""` |
| `owner` served to every API key | the same (§2) |

## 4. Sizes

The owner, 2026-11-30: "lets go with 100 for now but make this a cmake compile time
option". So the count is `MODEL_RESOURCELINKS_MAX`, 100, deCONZ v2's cap, set by the cache
variable `DECONZ_RESOURCELINKS_MAX` (empty: 100), as `DECONZ_HTTP_STORE_BYTES` sets the
http actor's store, but defined `PUBLIC` on the model's target, so every module and suite
that includes the model's header sees one value. The pool is sized from it.

The rest decided 2026-11-30 at the owner's word, "for the open question decide on your own,
we can always raise the limits later":

1. **A link's size.** Its JSON at most 4096 octets, room for homebridge-deconz's link of
   about 300 resources, ten times the largest of the reference `zll.db`; the pool 1280
   octets a link, 128 KiB at 100, Phoscon's 43 links taking about 10 KiB. A POST or a PUT
   whose link would pass 4096 octets refused 7 at `/resourcelinks` or
   `/resourcelinks/<id>`, the link unchanged; a kept row past it skipped, counted and left.
2. **Full.** A POST past the count, or with the pool full, refused 11, `too many items in
   list`, at `/resourcelinks`. deCONZ v2 has no code for a full list of links; p4's caps
   answer 601 for rules, deCONZ v2's, and 502 for schedules, p4's choice; 11 is the one
   deCONZ v2 code that names a list too long. Schedules keep 502: changing an answer a
   client may already see is no part of this plan. A kept table of more rows than the count: the first by id's number served, the
   rest counted and left.

Ids are those `ModelRestId_Parse` reads, 1 to 65535, an id given in the run marked in a
bitmap of 8 KiB, so no id bound follows from the count. Each refusal counted; the sizes
checked against the budget with `memory-map.py`, at 100 and at a build's own count.

The owner, 2026-12-01, of a graphic's links, one for each instance bound
(`graphics-plan.md` §7): "we might need to raise the limits on desktop we have no memory
issue". A desktop build's count is proposed at 1000, the pool then 1.25 MiB.

## 5. Steps

Each with its suites, green in the three builds, and its rows in `http-parity.md`,
`keep-parity.md` and `status.md`. Steps 1 to 4 *built 2026-11-30* on `feature/resourcelinks`.

1. **The model's links**: `model_resourcelink.c`, the ids, the pool and the bounds
   (`unit.model_resourcelink`: made in deCONZ v2's order with its defaults, set, deleted, the
   lowest id never given twice in a run, rows taken back and refused, too long, full);
   `DECONZ_RESOURCELINKS_MAX` in `CMakeLists.txt` and the README; `modules/model.md`. The
   model's figure shows none of its smaller parts, scenes neither, so it is unchanged.
2. **Keep**: `model_keep_resourcelink.c`, the table in the schema; rows read by their ids'
   number, every id held, written whole and bound (`unit.model_keep` resource links: a row as
   Phoscon's app writes it, ids `x` and `05`, a row of no JSON, a quote, a delete).
3. **The calls**: `api_path`'s routes, `api_write_resourcelink.c` reading a body into the
   values the model takes (`JsonKeys_Read` of a parsed object, its own tokens for a link's
   longest list), the core's sink, its restore and its save, `api_state`'s find,
   `rest_resourcelinks.c` and its routes, the full state (`unit.api_path`, `unit.api_state`,
   `unit.api_write_resourcelink` every check and its order, a body of no object, too long,
   full, a schedule's command; `unit.rest_rules` a rule's action 608; `unit.rest_config`;
   `integration.rest_actor` homebridge-deconz's way: a row of zll.db served, a link made,
   read with its owner, changed, deleted, its id not given again, its row after the run).
   No log line is written of a link. `integration.rest_actor`'s case of a resource p4 has
   not is `/touchlink`.
4. **The documentation**: `docs/api/resourcelinks.md` and its figure of paths, no call of it
   tagged, as they are deCONZ v2's; `docs/rest-api.md`'s rows, the coverage figure,
   `modules/rest.md`, `release-plan.md` §4.
5. **On the bench**: a link made through p4's API, read back after a restart; with the
   owner's yes, a copy of a zll.db with Phoscon's links served. *Done 2026-11-30* on a copy
   of the owner's channel 15 network's zll.db, run with `--dev=none` (7566aee): its 43
   links served whole, classids 3002 to 3011 and 6000 among them, the longest 412 octets;
   a link made at id 24, the lowest free, and read back after a restart.

`/userparameter`, which a motion sensor's link names, and `/capabilities`, which shows the
cap, stay `release-plan.md` §4's.
