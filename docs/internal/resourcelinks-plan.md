# /resourcelinks

The owner, 2026-11-30: "now lets plan to also support /resourcelinks rest api, and review
with sub agent and golden rules".

A resource link is a named list of addresses that a client keeps on the gateway to tie its
own setups together; the gateway stores it and never acts on it. **After reading** you know
what deCONZ v2 does, who writes links, where they sit in p4's layers, which of deCONZ v2's
bugs p4 is proposed to keep, what is the owner's to decide, and the order it is built in.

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
  and whether its row is to be inserted, updated or deleted. It takes typed values (a name,
  a description, a `classid`, the links' text, `recycle`, each with whether it is given),
  never a body. Pure, the caller's struct.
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
  bound. A new link's row is inserted, a kept one's updated, as a rule's (`isNew`).

**A link's `owner` is an API key**, inside `json`. p4 holds the keys of `auth` already; what
the design keeps is that no link's key is served, logged or held beyond its write.

JSON is read by p4's own parser alone, never by SQLite's JSON functions (the owner,
2026-11-30: "lets not use sqlite json functions but our own").

- A row is read as `SELECT id, json FROM resourcelinks` into keep's buffer and written
  again by `json_canon.h` with its `owner` taken out, so the model never has it. A row of
  bad JSON, of no object or of none is skipped and counted, and the read goes on; so is
  one holding `owner` twice, which only a hand can write, as `JsonCanon_Write` takes out
  one member of a name.
- A kept link's row is written in one transaction: its `json` read by its id, its `owner`
  member's text taken by `json_parse.h`, p4's JSON written by `json_canon.h` with that
  `owner` set (`""` where the row had none), the row updated with it, bound. The row is
  p4's text in deCONZ v2's order, its owner as it was; the key in keep's buffers for that
  write alone.
- A link holds its owner as a 64-bit digest of the key (`DcFnv1a_64`), the row's taken
  by keep as it reads it, a new link's from its path: enough to tell the key that made it
  (§4.1), whose own text the answer then names, never a key's text kept.
- A new link's key is held in its entry until its row is inserted, then dropped; a PUT
  before then keeps it. It is never logged, a failed write's included, nor any row's text.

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
| A row of an empty, NULL or non-numeric id, or an id past 1023, served by it | **deviation**: skipped, counted, left in the table, its id held; deCONZ v2 draws numbers alone |
| A row of empty, NULL or non-object `json` served as a link of `description` alone | **deviation**: skipped, counted, left in the table |
| A row of `owner` twice read as its last | **deviation**: skipped, counted, left in the table |
| `description` `""` where null, a list or an object | the same |
| `MAX_RESOURCELINKS` never enforced; no bound on a link | **deviation**: bounds, §4.2 |
| Numbers written as a double (`classid` `3001.0` as `3001`), a POST's, a PUT's echo and a kept row's | the same for `classid`; **deviation**: a number within `links`, which no client writes, as it was written |
| Strings written again (`\/` as `/`, `é` as `é`) | **deviation**: as they were written, as `json_canon.h` keeps them |
| A `'` in a name or a description breaks the SQL; the link served, its row never written | **deviation**: values bound |
| A schedule's command of `/resourcelinks` does nothing | **deviation**: it writes the link, as p4's schedules reach every write (`http-parity.md` /schedules); its `owner` the key in the command's address, else `""` |
| `owner` served to every API key | **open**, §4.1 |

## 4. Questions for the owner

1. **A link's `owner`.** deCONZ v2 serves it, one client's key, to every API key, and a
   rule's `owner` likewise; p4 serves a rule made in the run its maker's key, a kept one
   `""`. Phoscon's app never reads a link's `owner`; homebridge-deconz does, and makes a new
   link whenever its own does not show its key, so `""` served to all would make it one
   link more at every change until the list is full, and rules' way one more at every
   restart of p4. Proposed, for links and rules alike: `owner` served to the key whose
   digest it holds, as that key's text from the request's path, `""` to every other key, a
   **deviation**: no answer hands one client's key to another, and "is this mine" works
   across restarts. A digest that two keys share would show each its own key, harmless. A
   kept rule's `owner` column is then read for its digest alone, where today it is never
   read (`keep-parity.md`).
2. **Sizes.** Proposed: 100 links, deCONZ v2's cap; a link's JSON without its owner at most
   4096 octets, room for homebridge-deconz's link of about 300 resources, ten times the
   largest of the reference `zll.db`; a pool of 128 KiB, Phoscon's 43 links taking about
   10 KiB. A POST past 100, with no id left below 1024 or the pool full, refused 11,
   `too many items in list`, at `/resourcelinks`; a POST or a PUT whose link would pass
   4096 octets refused 7 at `/resourcelinks` or `/resourcelinks/<id>`, the link
   unchanged. Each counted, and checked against the budget with `memory-map.py`. A
   kept table of more rows: the first 100 by id's number served, the rest counted and left;
   a kept row past 4096 octets skipped, counted and left.
   deCONZ v2 has no code for a full list of links; p4's caps answer 601 for rules,
   deCONZ v2's, and 502 for schedules, p4's choice; 11 is proposed here as the one
   deCONZ v2 code that names a list too long, schedules' to follow if the owner agrees.

## 5. Steps

Each with its suites, green in the three builds, and its rows in `http-parity.md`,
`keep-parity.md`, `testing.md` and `status.md`.

1. **The model's links**: `model_resourcelink.c`, the typed values, the ids, the pool and
   the bounds (`unit.model` resource links: the lowest id, an id not given again, a full
   table, a link too long left as it was); `model-overview.py` and `modules/model.md`.
2. **Keep**: the table made where it is not; read without the owner, a new link inserted,
   a kept one updated, a deleted one's row deleted (`unit.model_keep` resource links: a row
   as Phoscon's app writes it, key `12345`, its owner still in the row after a PUT and
   never in the model, its digest there; rows of bad JSON, of no object, of an id `x`, and two `owner`
   members, each skipped or cleaned, counted, the rows after them read).
3. **The calls**: `api_path`'s routes, `api_write_resourcelink.c`, the core's sink,
   `api_state`'s find, `rest_resourcelinks.c` and its routes, the full state
   (`unit.api_path`, `unit.rest_routes` every path and method, `unit.api_write` every
   check of §1 and its order, a body of no object, a schedule's command making a link,
   `unit.rest_rules` a rule's action on `/resourcelinks` 608, `unit.rest_resourcelinks`,
   `unit.rest_config`, `integration.rest_actor`: a link made, read, changed, deleted,
   served again after a restart, its key in no log line; homebridge-deconz's way: its link
   made, its `links` set, its `owner` its own key and `""` to another key, after a restart
   too). The tests that expect
   `"resourcelinks":{}` change; `integration.rest_actor`'s case of a resource p4 has not
   moves to `/touchlink`.
4. **The documentation**: `docs/api/resourcelinks.md`, no call of it tagged, as they are
   deCONZ v2's; `docs/rest-api.md`'s rows, the coverage figure, `http-parity.md`'s full
   state row, `release-plan.md` §4; `all.py --check`.
5. **On the bench**: a link made through p4's API, read back after a restart; with the
   owner's yes, a copy of a zll.db with Phoscon's links served.

`/userparameter`, which a motion sensor's link names, and `/capabilities`, which shows the
cap, stay `release-plan.md` §4's.
