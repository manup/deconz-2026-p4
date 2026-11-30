# Bindings: p4 against deCONZ v2

What deCONZ v2's binding sub-state machine (`device.cpp`, `DEV_BindingHandler` and
the states after it) does with each outcome, what p4's (`src/device/bind_round.h`, its
answers matched in `src/device/device_bind.c`) does, and the test that holds it. 2026-11-16.

Settled by the owner on 2026-11-16:

- **At least as robust as deCONZ v2's** ("for the bind/unbind machinery it should work at
  least as good as the legacy device.cpp since it was very robust"): every outcome
  deCONZ v2 handles, p4 handles at least as well, each held by a test; a row where p4
  does otherwise is marked **deviation** and is no weaker, one not done yet **open**.
  Answers are matched no stricter than deCONZ v2 matches them, except a Read Reporting
  Configuration Response, which must be of the binding's cluster. deCONZ v2's removals
  and groupcast bindings come in the order that keeps them safe: devices kept between
  runs, then groups allocated and kept, then groupcast bindings and the two removals.
- **Unbinding stays in the rounds** ("unbind has a reason to be there, if a ddf is
  updated and changes bindings"; "the DDF is the ground truth of what should be
  configured"): a round ends by removing a device's binding to the coordinator that no
  binding of its DDF names by cluster, source and destination endpoint, only from a
  table read whole in that round, at most 16 between two rounds done. A binding to
  another device or a group is not the DDF's to judge: one a user made is kept, as
  deCONZ v2 keeps it.

## A round

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A round starts on a poll, awake or binding tick, when the device has bindings and no more than 4 APS requests are unconfirmed; one that fails is tried again on the next tick, without end | A deadline or the device heard starts one, at most 4 rounds at once; one that fails is tried again 5 s later, each failing after it twice as long as the one before, an hour at most, until a round is done or the device announces itself again (the owner, 2026-11-19: "indeed this should be exponatial backoff", after a switched-off plug was asked every 15 s through a night, about 3 700 frames failed) | `unit.bind_round` failures, backoff; `sim.model` bindings retried |
| A sleeper's round starts when it is awake | When it is heard, a kept one's too, which is not taken as heard at startup; its answers waited for 8 s, not 2 s | `unit.bind_round` sleeper; `sim.model` kept devices that are gone |
| The next round 1 h after one done (`BindingAutoCheckInterval`) | The same | `sim.model` bindings an hour later |
| Round 0, every report read back, after each init of the device: at startup for every device in its database, after an announce, when an interview step sends it back to init, on a DDF reload | At startup for every kept device; after the interview; on each announce. p4 reloads no DDF | `sim.model` restored plug, kept plug restarts |
| Many devices that do not answer, as a departed one deCONZ v2 keeps: each round holds back a device's while more than 4 APS requests are unconfirmed | Each holds one of the 4 round slots for up to 31 s, then waits 5 s; a device that answers takes a slot in between, its retry 1 s | `sim.model` kept devices that are gone |

## The table

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Mgmt_Bind_req page by page while the entries exceed index and count | The same | `unit.bind_round` round |
| A page of no records short of the entries: the same page asked again, for as long as the device answers | **Deviation:** the table ends there | `unit.bind_round` device answers |
| NOT_SUPPORTED or NOT_PERMITTED: no table read from then on; the round ends | The same | `unit.bind_round` failures |
| Another error status, a timeout, a failed confirm: the round ends | The same | `unit.bind_round` failures, device answers |
| The DDF's `supportsMgmtBind: false`: no table read | The same | `unit.bind_round` chunks |
| Group records in the table | Neither ours nor strays | `unit.bind_round` device answers |

## A binding

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Bind_req when the table lacks the binding, or it was made or seen more than 1800 s ago | The same; one seen in this round's table counts from the read | `unit.bind_round` round, chunks; `sim.model` an hour later |
| A Bind_rsp of SUCCESS: the core adds the binding to its table | Bound at once; without it Verify would ask again and again | `unit.bind_round` round |
| Any other status, a timeout: the round ends | The same | `unit.bind_round` device answers |
| The Bind_rsp is any ZDP response of the sequence number | The same | none: the simulated device's stack answers Bind_req itself, always with a Bind_rsp |
| A groupcast binding: its group from the first sub-device's `config/group` at its index, skipped when that names none; no reports read | The same | `unit.bind_round` groupcast; `sim.model` dimmer bound to its group |
| `config/group` allocated by `DEV_AllocateGroup`: the default taken and padded, `auto` found by uniqueid or made at the first free id from 20000, a missing group made at its id, a uniqueid put right; stored when something was allocated | The same (`model_group.h`), kept in deCONZ v2's `groups` and `resource_items` | `unit.model_group`, `unit.model_keep` groups; `sim.model` dimmer's group kept |
| A group made gets the sub-device's REST id as its device membership, and its REST name and " i" as its name | **Open until M5:** no membership, and the device's model in place of the REST name. deCONZ v2, reading the file again, adds no membership to a group found by its id; only a group it makes, finds by uniqueid, or a change of `config/group` gets one | `unit.model_keep` groups |
| A config/group entry in hex beside the same group's decimal id: a second group made at an address in use, whose save overwrites the first's row | **Deviation:** no group made at an address a normal group holds; the entry names that group | `fuzz.model_group` |
| A group of a deleted row's gid: `REPLACE INTO` writes it normal | The same: the row made normal with p4's name and uniqueid, its other columns kept | `unit.model_keep` groups |
| `config/group`'s `auto` replaced by a group the device is heard sending to (`DEV_CheckConfigGroupIndication`), run from `checkSensorButtonEvent` for a sub-device with a button map; the coordinator hears every groupcast, as the plugin handles group frames of groups it never joins | **Open, with button events:** p4 has no `zcl:cmd` parse or button maps yet, which the check runs inside. Then the network is to deliver every group frame, the stack's `APS_GROUP_DELIVERY_UNFILTERED` (one indication at endpoint 0xff); before, no part of p4 would take them | |
| Bindings merged by `isSame`: cluster and source endpoint, unicast apart from groupcast, groupcast by `config.group` index; the reports by attribute, the first kept; destination endpoint 0 is 0x01 | The same | `unit.bind_round` merge |

## Reporting

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Reports read back in frames of one manufacturer code, at most 6; the loop leaves before it counts the sixth | The same | `unit.bind_round` chunks |
| Round 0 reads back every report; a later one only those not checked within the hour | The same | `unit.bind_round` chunks; `sim.model` an hour later |
| A valid read marks every report marked busy as checked | The same, a weakness seen on air too: a read that timed out leaves its reports busy, the next valid read of another report counts them checked unread, and a round after round 0 skips them for an hour | `unit.bind_round` chunks, busy counted once; `sim.model` an hour later |
| Valid: each record asked comes back SUCCESS, of the manufacturer code, intervals and reportable change the DDF has | The same | `unit.bind_round` round |
| A Read Reporting Configuration Response of any cluster, endpoint and sequence number | **Deviation:** of the binding's cluster, any endpoint and sequence number. Otherwise On/Off's attribute 0x0000 could pass for Metering's | `sim.model` quirky reporting answers |
| A Default Response to the read: not taken. The round times out, every round, and the reports are never configured | **Deviation:** a refusal counts as nothing read back, so the reports are configured | `sim.model` read refused; `unit.bind_round` device answers |
| Configure Reporting of the reports read, from configIter to reportIter, at most 6 | The same | `unit.bind_round` chunks |
| The Configure Reporting Response by its sequence number alone, its first status | The same, from any endpoint and cluster | `sim.model` quirky reporting answers |
| A Default Response to the configure: not taken, so the round times out | **Deviation:** its status taken | `sim.model` configured by a Default Response |
| A status other than SUCCESS, a timeout: the round ends | The same | `unit.bind_round` failures |

## Removal

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A group binding of a cluster and endpoint the DDF binds to a group, but to another group, or to any while `config/group` names none: Unbind_req | The same | `unit.bind_round` groupcast; `sim.model` dimmer's group kept |
| A binding to a device the core does not know: Unbind_req | The same, "known" meaning the coordinator, a device of the table (kept or joined in this run), a node the network's own state keeps (`net_child`, `net_keypair`), a node whose address the network learnt, or a device that left in this run, as deCONZ v2's core keeps the node. **Deviation:** none is removed unless the kept devices were read whole, and none after a device or a learnt address found no room, so that a node missed is never taken for one gone | `unit.bind_round` unknown device; `sim.model` unknown device removed |
| A binding to the coordinator the DDF does not name: kept | **Deviation (the owner: the DDF is the ground truth):** removed, from a table read whole in the round | `unit.bind_round` round; `sim.model` stray removed |
| After an Unbind_rsp of any status, a round at once. A device that refuses is asked again forever | **Deviation:** SUCCESS starts a round at once, at most 16 between two rounds done; a refusal ends the round | `unit.bind_round` unbind refused |
