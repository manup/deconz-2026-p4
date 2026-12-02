# The coordinator answering devices: zcl_server

The owner, 2026-11-26: "yes we need a basic cluster some devices depend on it also on
time cluster and IAS Zone IAS Ace cluster, like deCONZ legacy handles it, note the
difference between client and server clusters".

`layers-plan.md` names the place: `zcl_server`, a behaviour beside `device`, "the
coordinator answering devices: OTA, Time, Basic, IAS enrolment, Poll Control". This plan
builds it for Basic, Time, IAS Zone and IAS ACE, as deCONZ v2's `basic.cpp`, `time.cpp`,
`ias_zone.cpp` and `ias_ace.cpp` do, and moves the OTA answer and the Default Response
(`answer-parity.md`) into it.

## 1. Server and client

A cluster has two sides. The coordinator's endpoint 0x01 declares which it plays, and a
frame's direction bit says which side it is for: client to server, a request to the
coordinator's server; server to client, a device's server telling the coordinator as
its client.

deCONZ v2's endpoint, as p3 kept it from the deCONZ v2 firmware (`aps_adapter.cpp`,
`defaultEndpoints`), HA profile, device 0x0005 (configuration tool):

| Side | Clusters | What the coordinator does |
| --- | --- | --- |
| server | Basic 0x0000, On/Off 0x0006, Time 0x000A, OTA 0x0019, IAS ACE 0x0501 | answers a device's requests: Basic's and Time's attributes read, OTA's query, a keypad's Arm and Get Panel Status; On/Off takes a remote's commands bound to it |
| client | Power Configuration 0x0001, Poll Control 0x0020, IAS Zone 0x0500, IAS WD 0x0502 | is told by a device's server: a zone's status and enrol request; and sends to it: the CIE address written, the Enroll Response |

p4's endpoint declares Basic and OTA as servers and no client (`app_setup.c`). It takes
deCONZ v2's, one table in `zcl_server` that `app_setup.c` gives the network, so the
Default Response's "the endpoint does not serve it" reads the same table.

## 2. What deCONZ v2 does, cluster by cluster

**Basic, server** (`basic.cpp`). A Read Attributes is answered with a Read Attributes
Response, the request's sequence number and manufacturer code, server to client, default
response disabled; each attribute asked in turn: ZCL version 2, application version 0
(17 to a TRADFRI remote control, whose buttons stop sending hold without it), stack and
hardware version 0, manufacturer "dresden elektronik", model the RCP's name, power
source 0x04 (DC), SW build id the firmware's version; 0xF000 as 0x000000D5 to Legrand's
manufacturer code, which its devices read to pair; any other UNSUPPORTED_ATTRIBUTE.
deCONZ v2 answers whatever the direction. p4 gives the TRADFRI remote's and Legrand's
answers, and Busch-Jaeger's OTA abort, from `devices/quirks/` (`ddf-quirks.md`).

**Time, server** (`time.cpp`). A Read Attributes answered the same way: Time (UTC
seconds since 2000-01-01), TimeStatus 0x0D (master, master zone DST, superseding),
TimeZone (the offset at the year's start), DstStart and DstEnd (the year's two
transitions), DstShift, StandardTime, LocalTime, LastSetTime (now), ValidUntilTime
(now and 360 days). The client side, a device's own clock that deCONZ v2 reads and writes
when it drifts more than 10 s (ZHATime, `addTaskSyncTime`), is the DDFs' `time`
function's and not this plan's.

**IAS Zone, client** (`ias_zone.cpp`). The coordinator is the zone's CIE:
- every frame without the server-to-client bit is dropped;
- a Zone Enroll Request (0x01) is answered with a Zone Enroll Response (0x00, client to
  server, default response disabled), its sequence number, `00 64`: success, zone id
  100, the same for every device;
- a Zone Status Change Notification (0x00) and ZoneStatus (0x0002) reported or read set
  the sensor's alarm, tampered, low battery and test items: the DDFs' `ias:zonestatus`;
- an enrolment it drives itself, a state each sensor: read ZoneState, ZoneType and the
  CIE address (0x0000, 0x0001, 0x0010); write the coordinator's IEEE address to the CIE
  address where it is 0 or all FF, never over another coordinator's; 5 s later an Enroll
  Response unasked; 2 s later read again; enrolled once ZoneState is 1 and the CIE
  address set; a read or write unanswered in 10 s starts again, past a request held for a save. deCONZ v2 runs it only when
  called: on the zone's frames, on polls during a search, from the binding check.

**IAS ACE, server** (`ias_ace.cpp`). The coordinator is the keypad's panel:
- frames server to client and Default Responses are dropped;
- Arm (0x00) is answered with an Arm Response (0x00, server to client), its sequence
  number: the mode armed, or 0x04 invalid code, 0x05 not ready, 0x06 already disarmed;
- Get Panel Status (0x07) with its response (0x05): status, seconds left, audible
  notification 0x01, alarm status;
- Emergency, Fire and Panic (0x02 to 0x04) set the keypad's `state/action`, unanswered;
- the rest (Bypass, the zone lists) unhandled.
Without an alarm system, which a keypad with a DDF must be added to by REST
(`alarm-plan.md` §1), every Arm draws "not ready" (0x05) and Get Panel Status
`06 00 01 00`: what deCONZ v2 answers out of the box.
The alarm systems (`/alarmsystems`, their codes, exit and entry delays, the panel's
states) are `layers-plan.md`'s `alarm` behaviour, planned in `alarm-plan.md`.

## 3. Steps

1. **`zcl_server` and the endpoint.** The module, given each frame after `device`, with
   what `device` made of it; the OTA answer and the Default Response moved into it; the
   endpoint's table, deCONZ v2's. `docs/architecture.md` and its figure in the same change.
   Built 2026-11-27.
2. **Basic server**, as deCONZ v2, but a Read Attributes only client to server. Built 2026-11-27 (`answer-parity.md`).
3. **Time server**, the time zone and its transitions from the platform (a
   `Pl_UtcOffset`; the transitions found by search, as no C library gives them), only
   client to server. Built 2026-11-27 (`answer-parity.md`).
4. **IAS Zone client**: the Enroll Request answered; the enrolment, its state
   `zcl_server`'s; and the `ias:zonestatus` parse function in `device`, which 26 DDFs
   use and p4 compiles but does not run (`status.md`). The parse built 2026-11-27, its
   bits by p4's own key: the generic items of tampered, low battery and test carry their
   `mask` (`tamper`, `battery`, `test`), as the item files are the items' definition
   (`layers-plan.md` §2), and a DDF's `ias:zonestatus` without one takes its generic
   item's. The Enroll Request and the enrolment built the same day
   (`answer-parity.md`).
5. **IAS ACE server**: Arm and Get Panel Status answered. Built 2026-11-27, before step 4 (`answer-parity.md`).

Each against deCONZ v2 in `answer-parity.md`, a row each, with its suites: `unit` for the
answers' octets, `sim.model` for a device's frames end to end.

## 4. Decided

The owner, 2026-11-27, asked whether IAS ACE should answer "not ready" now and the alarm
systems come later, or the alarm systems first: "Not ready now, alarms later". And
whether the enrolment runs, as deCONZ v2's, only when the zone is heard, or on a timer of
its own: "As legacy". So step 5 answers as deCONZ v2 does without an alarm system, and the
enrolment of step 4 moves on the zone's frames and polls alone.
