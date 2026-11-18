# The interview: p4 against legacy

When legacy deCONZ's device state machine (`device.cpp`, `DEV_InitStateHandler` and the
states up to `DEV_BasicClusterStateHandler`; devices made in `de_web_plugin.cpp`) asks a
device what it is, what p4's (`src/model/interview.h`, started in `src/model/model.c`)
does, and the test that holds it. A row where p4 does otherwise is marked
**deviation**, and one not done yet **open**. 2026-11-17.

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
| A step whose answer is kept (the core's node holds its descriptors) is not asked again | **Deviation:** a kept device without names is asked every step again, its descriptors too | `sim.model` kept without names |
| A step's answer waited 2 s, a sleeper's 8 s, after a confirm waited 20 s; a timeout or a failed confirm goes back to init, which asks again at the next event, without a limit | Each step has 3 attempts, its answer waited 10 s, its confirm 31 s; then the interview fails, and starts again when the device is next heard or announces | `unit.model` deadlines, heard device; `sim.model` quiet device |
| A receiver-on device whose init did not end is asked again at its ticks for as long as it is reachable | **Deviation:** once failed, it is asked again only when it is heard or announces | `unit.model` heard device |
| `device.cpp`'s init states set no limit of devices asked at once | At most 4 at once; the others wait their turn | `unit.model` at once and waiting |
