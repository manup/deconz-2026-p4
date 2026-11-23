# The interview: p4 against legacy

When legacy deCONZ's device state machine (`device.cpp`, `DEV_InitStateHandler` and the
states up to `DEV_BasicClusterStateHandler`; devices made in `de_web_plugin.cpp`) asks a
device what it is, what p4's (`src/model/interview.h`, started in `src/model/model.c`)
does, and the test that holds it; then the match of the device to its DDF that ends it
(legacy's `DeviceDescriptions::get`, `device_descriptions.cpp`; p4's `src/ddf/ddf_index.h`
and `ModelParse_MatchExpr`). A row where p4 does otherwise is marked **deviation**, and
one not done yet **open**. 2026-11-17, the match 2026-11-23.

## Which devices

| Legacy | p4 | Held by |
| --- | --- | --- |
| A device is made when the core adds a node (`NodeAdded`), at a sleeper's MAC Data Request, in the light and sensor paths, and from the database at startup; a frame alone makes none (`apsdeDataIndication` only looks one up). The core (legacy's `zm_controller.cpp`, `d9bf0bd` of the deCONZ tree) adds a node at a Device_annce, for each neighbour a router's Mgmt_Lqi table lists that it does not hold, and for an IEEE_addr or NWK_addr answer's associated devices, by its device discovery queue | **Deviation:** one that announces; one whose frame comes from an address the network knows by IEEE address (its children, its link-key holders, what its address map learnt from frames), told as heard; a child whose poll comes, as legacy makes one at a MAC Data Request; each kept in zll.db | `unit.model` heard device, polls; `sim.model` heard plug |
| A frame from a node the core knows by no IEEE address finds no device (`DEV_GetDevice` by the source's IEEE) | The same: counted as unknown | `unit.model` heard device |
| The coordinator's own node is no device (`DEV_DeadStateHandler`) | The same | `unit.model` heard device |
| A device heard at another address is that device | The same: moved there, told as a new address | `unit.model` heard device |
| No room: legacy's container has no bound | **Deviation:** 64 devices; the next is counted as refused, and the removal of bindings to unknown devices stops (`binding-parity.md`) | `unit.model` heard device, table full |

## When it is asked

| Legacy | p4 | Held by |
| --- | --- | --- |
| The init state goes on at a poll (the device tick's, about one device a second in turn), an awake event, a change of `state/reachable`, or its own timeout, while the device can be reached: awake in the last 8 s, or not a sleeper and reachable | At an announcement, and whenever the device is heard and its interview is not done: a frame is an awake event | `unit.model` heard device; `sim.model` heard plug |
| A device of the database whose descriptors or names are missing is asked at startup once its tick comes, if reachable | A kept device without them: asked as the network comes up when its kept node descriptor says receiver on; a sleeper when it is heard | `sim.model` kept without names |
| A sleeper is awake on a MAC Data Request (`handleMacDataRequest`), a frame that sets an item marked awake, or one of the Power Configuration cluster | On any frame from it, and on each MAC Data Request it sends its parent, the coordinator (`ZB_EVENT_CHILD_POLL`, `NET_M_POLLED`, `Model_OnPolled`; `docs/status.md` Z7); a child of another router is heard on its frames only, its polls going to that router | `unit.model` heard device, polls; `sim.model` kept devices gone; `sim.devices` sleeper polls |
| A sleeper's capability (`cap/sleeper`) from its node descriptor | The node descriptor's MAC capability flags, unless it announced | `unit.model` heard device; `sim.model` heard plug |

## The steps

| Legacy | p4 | Held by |
| --- | --- | --- |
| Node descriptor, active endpoints, each simple descriptor, then Basic's manufacturer and model | The same order | `unit.model`, `sim.model` plug interviewed |
| Nothing more is read before the match: a matchexpr reads the device's items as they are, 0 when not yet set or kept (§ The match) | **Deviation** (the owner, 2026-11-23: "yes I'd do that during interview, we need to determine the "needs to be read as well" from the DDF, e.g. if the match expression asks for it this is becomes a further interview step"): after Basic, each item of the device's own that a candidate DDF's matchexpr names in `R.item('…')` is read by its generic item's read function, one step each, on the first endpoint serving the cluster as a server, as legacy's `DEV_ResolveDestinationEndpoint` resolves endpoint 0 without a frame control; none is read where none serves it. A device none of whose DDFs has such a matchexpr is asked nothing more | `unit.interview` reads; `unit.model` read before the match |
| | An answer of the attribute's value sets the item; an unsupported attribute or a Default Response that refuses is answered, and the match sees 0; no answer costs attempts as any step's, and fails the interview after the last | `unit.interview` reads; `unit.model` read before the match |
| A step whose answer is kept (the core's node holds its descriptors) is not asked again | **Deviation:** a kept device without names is asked every step again, its descriptors too | `sim.model` kept without names |
| A step's answer waited 2 s, a sleeper's 8 s, after a confirm waited 20 s; a timeout or a failed confirm goes back to init, which asks again at the next event, without a limit | Each step has 3 attempts, its answer waited 10 s, its confirm 31 s; then the interview fails, and starts again when the device is next heard or announces | `unit.model` deadlines, heard device; `sim.model` quiet device |
| A receiver-on device whose init did not end is asked again at its ticks for as long as it is reachable | **Deviation:** once failed, it is asked again only when it is heard or announces | `unit.model` heard device |
| `device.cpp`'s init states set no limit of devices asked at once | At most 4 at once; the others wait their turn | `unit.model` at once and waiting |

## The match

Legacy at deCONZ `d35ca41`, de_web `ebb7216`. In legacy's corpus 25 DDFs, all Gold, have a
matchexpr, 15 distinct; they tell apart 5 pairs: the SNZB-03 and the FireAngel alarm by
`attr/zonetype`, the TRADFRI on/off switch by `attr/otaversion`, the Sunricher and
Xiaomi switches and plugs by `R.endpoints`; Philips' lights ask `R.hasCluster(0x0b,
0xfc03)` and share their pairs with no other DDF. No plain DDF shares a pair with one.

| Legacy | p4 | Held by |
| --- | --- | --- |
| The DDFs are walked in their order, each found by a pair of the device's model and manufacturer (but for case); one with a matchexpr is evaluated then (`DDF_EvalMatchExpr`) and kept only when its result is true; 16 kept at most | The same (`DdfIndex_MatchAtoms` with the model's test); a DDF two of whose pairs match is evaluated once. The order is each one's reading order: where two are true, as `lumi.plug.mmeu01`'s two would be for a plug of endpoints 0x15, 0x16 and 0x1F, the first read wins in both | `unit.ddf_index` tested choice; `unit.model` matchexpr |
| Of those kept, the first, replaced by a later one when it is a Draft or a user's over a system one: a true matchexpr's DDF is one like any other | The same | `unit.ddf_index` tested choice |
| The script's `R` is the device's own resource (`setResource(parentResource ?: resource)`); no `Item`, `SrcEp` 255, `ClusterId` 0xFFFF; `R.endpoints` the core node's endpoints; `R.hasCluster(ep, cl)` a server cluster of the endpoint's simple descriptor | The same: the active endpoints in their order, the kept or read simple descriptors; `R.hasCluster`'s third argument, the client side, is not taken (no matchexpr gives one) | `unit.model` matchexpr |
| `R.item(name).val` of the device's items (`Device::Device`): `state/reachable`, `cap/sleeper`, `attr/extaddress` (UInt64: its decimal text), `attr/nwkaddress`, `attr/uniqueid`, `attr/manufacturername`, `attr/modelid`, `attr/ddf_policy`, `attr/ddf_hash`, `attr/otaversion`, and `attr/zonetype` when it has one; any other name throws a ReferenceError, the run fails, and the DDF is not kept | The same names and types; `state/reachable` is p4's reachability, `cap/sleeper` its capability's receiver off, `attr/ddf_policy` legacy's default `latest_prefer_stable`, `attr/ddf_hash` empty: those four are not held against legacy, and no matchexpr reads them | `unit.model` matchexpr; `sim.model` zone type |
| The result: a number as a double, a bool, anything else as its text, then `QVariant::toBool`: a script whose completion is undefined is the text `undefined`, true | The same, with Qt 6's `toBool` (`ModelItem_QtBool`, as the setter's: 0.4 is false) | `unit.model` matchexpr; `unit.model_item` |
| `attr/otaversion`: always an item, UInt32, 0 until set; when the node is added, `DEV_InitDeviceBasic` loads it from `zcl_values` (cluster 0x0019, attribute 0x0002, `DB_LoadZclValue`): of any endpoint, the last row's, none when that is 0, none when a row is no integer. An OTA Query Next Image Request (`de_otau.cpp`) sets it too, writes a row, and for a device with a DDF whose matchexpr exists reloads the DDF | The same from `zcl_values` (`ModelKeep_Read`); and read in the interview where an endpoint serves the OTA cluster as a server, which a device seldom does: the version is a client attribute, and legacy's read of it names no direction. **Open:** p4 has no OTA cluster, so neither the request's version nor the reload | `unit.model_keep` zcl_values; `unit.model` matchexpr |
| `attr/zonetype`: an item, UInt16, 0 until set, when an endpoint serves IAS Zone (`DEV_GetDeviceDescriptionHandler`) or `zcl_values` holds a row of it (0x0500, 0x0001) that is not 0, as above. For a device with a DDF, the device's own items parse frames by their generic items (`attr_zonetype_item.json`), and a zone type set is written to `zcl_values` | The same from `zcl_values`; and read in the interview, before the match, by the generic item's read (the steps above), then written to `zcl_values` as legacy's `DB_StoreZclValue` writes a row: when the last of its endpoint holds another, 0 never. **Open:** p4 parses no frame into the device's own items after the interview | `unit.model_keep` zcl_values, written; `unit.model` read before the match; `sim.model` zone type |
| A new device is matched when its interview ends, its zone type and OTA version 0 unless kept. A new SNZB-03 matches neither of its DDFs, and since a zone type is written only for a device with a DDF, it gets none from its own frames. A new FireAngel alarm is given `generic_alarm.json`, whose matchexpr is true of 0; as a sensor is joined, legacy's IAS enrollment reads its zone type (`ias_zone.cpp`, with the zone's state and CIE address), the device's own `attr/zonetype` takes it and writes it to `zcl_values`, and from the next start the alarm is matched to `smoke_alarm.json` or `co_alarm.json` | **Deviation:** the zone type is read in the interview (the steps above), so a new SNZB-03 that answers it gets its DDF at once, where legacy gives it none, and a new FireAngel alarm its smoke or CO alarm's at once, where legacy's comes at the next start. A device that refuses the attribute is matched with 0, as legacy's | `unit.model` read before the match |
| The match runs again whenever the device's init state is entered, and at a DDF reload: an OTA version changed, a bundle added, a DDF set over REST, a sensor's `config/group` written | **Open:** p4 matches once, when the interview ends or the device is restored | |
| `DBG_DDF` logs each matchexpr and its result, or its failure | The match's log line names the DDF chosen and `(its matchexpr true)`, and how many were left out by theirs; `matchExprRuns` and `matchExprErrors` count the runs | |
| A matchexpr of any length | **Deviation:** 255 octets at most (`DDF_MATCHEXPR_MAX`), the DDF refused beyond; the corpus's longest is 73 | |
