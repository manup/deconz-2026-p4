# What p4 answers to a device's frames: p4 against deCONZ v2

What deCONZ v2 sends back to a frame a device sends it unasked, or that asks for an
answer (`aps_controller_wrapper.cpp`, `ZclDefaultResponder`, its OTA plugin `std_otau2`),
what p4 sends (`ZclCodec_DefaultStatus` in `src/zcl/zcl_codec.h`, the answers in
`src/zcl_server/zcl_server.h`, `zcl-server-plan.md`), and the test that holds it. A row where p4 does otherwise is
marked **deviation**, and one not done yet **open**. The answer to a Query Next Image
Request is `interview-parity.md`'s (`attr/otaversion`). 2026-11-26.

The owner, 2026-11-26, asked whether a device asking for a ZCL Default Response gets one,
and of the choice between deCONZ v2's SUCCESS to everything and the Cluster Library's
statuses: "Yes lets do this spec correct". In `layers-plan.md` the decision is
`aps_router`'s, once every behaviour has had the frame; until that layer is built
`zcl_server` makes it, the device layer having had the frame first.

## A frame's Default Response

ZCL R8 2.5.12.2: a Default Response to a unicast command that is not one itself, when no
other command answers it with its sequence number, when its default response is not
disabled or an error results, and not to a frame in error sent by broadcast or groupcast.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A Default Response to a ZCL frame (not ZDP, not of the OTA cluster) sent to the coordinator's network address, not itself one, its default response not disabled, unless the frame's handling sent a frame to the sender of its cluster and sequence number | The same frames, to the coordinator's network or IEEE address, never to a broadcast address (0xfff8 and up), to its endpoint or to the broadcast endpoint, of any profile but ZDP and Green Power; the OTA cluster's too, but for a Query Next Image Request, which its own answer answers | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| SUCCESS, always | **Deviation** (the owner's choice): SUCCESS to a frame an item's parse took, and to the general commands a client receives, Report Attributes and the responses to Read and Write Attributes, Configure Reporting and Read Reporting Configuration; else UNSUPPORTED_CLUSTER (0xc3) to a frame to the server side of a cluster the coordinator's endpoint does not serve (Time, say), MALFORMED_COMMAND (0x80) to a Query Next Image Request of a length none has, UNSUP_COMMAND (0x81) to any other, as R8 deprecates the general and manufacturer statuses for it | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| Only when the frame's default response is not disabled | **Deviation**, as 2.5.12.2 asks: an error is answered whether or not it is disabled; a SUCCESS only when it is not | `unit.zcl_codec` Default Response |
| A frame to the broadcast endpoint answered as any | **Deviation**, as 2.3.2.1 asks: a SUCCESS, no error | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| Its frame: general, the direction turned, default response disabled, the frame's manufacturer code when it had one, its sequence number; the frame's command and the status; to the sender's endpoint from the one it came to, radius 0 | The same, from the coordinator's endpoint, APS acknowledged as p4's answers are | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| No count, no log | Counted by status, and the frames to senders the model does not know, which are not answered; each device's first of a status in a run logged with the cluster and command it answered, the counts logged at the stop | `sim.model` Default Responses |

## A server's Read Attributes

Read Attributes is every cluster's (R8 2.5.1): a Read Attributes of a server the
coordinator declares and gives no attributes of here, On/Off's, OTA's and IAS ACE's, is
answered with its Read Attributes Response, each attribute UNSUPPORTED_ATTRIBUTE, as
Basic's and Time's answer one they do not give; deCONZ v2 answers none of them, so a
Default Response SUCCESS. **Deviation**, held by `unit.zcl_server`. 2026-11-27.

## Basic, server

deCONZ v2's `basic.cpp`, `handleBasicClusterIndication`, `sendBasicClusterResponse`. 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A Read Attributes of Basic answered whatever its direction | **Deviation:** only client to server, to the coordinator's Basic server; one server to client, of a client that has no attributes, draws UNSUP_COMMAND | `unit.zcl_server` Basic |
| A Read Attributes Response, server to client, default response disabled, its sequence number, the request's manufacturer code when it had one; each attribute asked in its order | The same | `unit.zcl_server` Basic; `sim.model` Default Responses |
| ZCL version 2, application version 0 (17 to a TRADFRI remote control), stack and hardware version 0, manufacturer "dresden elektronik", power source 0x04 (DC); 0xF000 0x000000D5 to Legrand's code (0x1021); any other UNSUPPORTED_ATTRIBUTE | The same, the TRADFRI remote's and Legrand's answers as `devices/quirks/` gives them, by the device's names, not in the C code (`ddf-quirks.md`) | `unit.zcl_server` Basic; `unit.ddf_quirks` |
| Model identifier: the radio's name, as its firmware says it ("ConBee II", "RaspBee") | The radio's name as p4 finds it: a ConBee's kind, else "RaspBee", deCONZ v2's rule for a port that is no ConBee | `unit.zcl_server` Basic |
| SW build id: the radio's firmware version ("0x26780700") | **Deviation:** p4's version, as p4 reads no firmware version of the radio | `unit.zcl_server` Basic |
| Any payload read attribute by attribute to its end | **Deviation:** a payload of an odd length, or of more than 16 attributes, draws MALFORMED_COMMAND | `unit.zcl_server` Basic |

## Time, server

deCONZ v2's `time.cpp`, `handleTimeClusterIndication`, `sendTimeClusterResponse`, `getTime`.
The client side, a device's own clock read and set, is the DDFs' `time` function's and not
here. 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A Read Attributes of Time answered whatever its direction | **Deviation:** only client to server, as Basic's | `unit.zcl_server` Time |
| A Read Attributes Response as Basic's; each attribute asked: Time (UTC, 0xE2) and LastSetTime the seconds since 2000-01-01, TimeStatus 0x0D (bitmap8), TimeZone (int32), DstStart and DstEnd (uint32), DstShift (int32), StandardTime and LocalTime (uint32), ValidUntilTime 360 days on (UTC); any other UNSUPPORTED_ATTRIBUTE | The same | `unit.zcl_server` Time |
| The zone the system's (`QTimeZone::systemTimeZoneId`); DstStart the first transition after the year's start, DstEnd the next, DstShift the first's daylight offset | The zone the system's (`Pl_UtcOffset`, local time against UTC); the year's two transitions found by a search, day by day and then to the second, once a UTC day; the one that puts the clock forward is DstStart, in either hemisphere | `unit.zcl_server` Time; `unit.pl_time` |
| TimeZone the offset at the year's start, which in the southern hemisphere has DST in it | **Deviation:** the standard offset, outside DST, in either hemisphere; StandardTime from it, LocalTime with DstShift while DST holds | `unit.zcl_server` Time |
| A zone without transitions: StandardTime and LocalTime the UTC time, no offset added | **Deviation:** the zone's offset added, so a zone without DST has its local time | `unit.zcl_server` Time |
| A clock not set: answered all the same | **Deviation:** no wall clock, or one before 2000: every time 0xFFFFFFFF, TimeStatus 0, not the master; a platform that tells no zone (Windows for now) answers as UTC | `unit.zcl_server` Time |

## IAS Zone, client

deCONZ v2's `ias_zone.cpp`, `handleIasZoneClusterIndication`, `checkIasEnrollmentStatus`; the
owner, 2026-11-27, of when the enrolment moves: "As legacy" (`zcl-server-plan.md` §4).
The zone's status items are the device layer's `ias:zonestatus` (`status.md`). 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Frames client to server dropped; a frame from a sensor with no `config/enrolled` and `config/pending` dropped | Frames client to server not taken: UNSUPPORTED_CLUSTER, the coordinator being IAS Zone's client; a device that serves IAS Zone in a simple descriptor is a zone, its enrolment `zcl_server`'s own and not kept in items | `unit.zcl_server` IAS Zone |
| Enroll Request: in the enrolment's delay or its Enroll Response step, the state machine's own Enroll Response, a sequence number of its own; else an Enroll Response with the request's | **Deviation:** always the Enroll Response at once, with the request's sequence number, as R8 8.2.2.4.2 answers a request; the enrolment's own then no longer due. Its frame as deCONZ v2's: client to server, default response disabled, `00 64`, success and zone id 100, the same for every zone | `unit.zcl_server` IAS Zone |
| Status Change Notification: the sensor's items set, not answered | Taken, a SUCCESS when asked for one; its items the device layer's | `unit.zcl_server` IAS Zone; `unit.model` zone status |
| The enrolment's states, kept in `config/enrolled`, set to INIT at each start: read ZoneState, ZoneType and the CIE address; write the coordinator's IEEE address to it where it is 0 or all FF, never over another coordinator's; 5 s later the Enroll Response unasked; 2 s later read again; enrolled once ZoneState is 1 and the address set; a read or write unanswered more than 8 s starts again; a send not taken tried at the next call | The same states, held by `zcl_server`, so each run starts again as deCONZ v2's | `unit.zcl_server` IAS Zone |
| Moved only when called: the zone's frames, its polls while a search is open, the binding check, a sensor's probe | The same: the zone's frames, its polls while joining is open, its interview done, its binding round done | `unit.zcl_server` IAS Zone |

## Poll Control, client

deCONZ v2's `poll_control.cpp`, `handlePollControlIndication`. Not of the owner's list of
2026-11-27, but of deCONZ v2's endpoint, which declares the coordinator Poll Control's client,
so a sleeper may bind it and check in. 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A Check-in: the sensor's `state/lastcheckin` stamped, its check-in and long poll intervals written when pending; no Check-in Response, the Default Response SUCCESS standing for it | **Deviation:** a Check-in Response, client to server, default response disabled, its sequence number, that starts no fast poll (R8 3.16.5.1), as deCONZ v2 asks for none. **Open:** `state/lastcheckin` and the intervals | `unit.zcl_server` Poll Control |

## IAS ACE, server

deCONZ v2's `ias_ace.cpp`, `IAS_IasAceClusterIndication`, without an alarm system: the owner,
2026-11-27, "Not ready now, alarms later" (`zcl-server-plan.md` §4). 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Frames server to client and Default Responses dropped; a frame from a device with no ZHAAncillaryControl of its source endpoint dropped (a keyfob's go through its buttons) | The same frames taken by no server: a keyfob's, its items' to take; one nothing took draws its Default Response's error | `unit.zcl_server` ACE |
| Arm: its mode, code length, code, zone; answered with the Arm Response, server to client, default response disabled, its sequence number: 0x05 not ready without an alarm system, 0x04 for a code longer than the frame | The same | `unit.zcl_server` ACE |
| An Arm shorter than two octets, or of a mode past 3, logged and not answered | **Deviation:** MALFORMED_COMMAND | `unit.zcl_server` ACE |
| Get Panel Status: its response (0x05), `06 00 01 00` without an alarm system, its default response not disabled | **Deviation:** the same octets, its default response disabled, as R8 2.4.1.1.4 asks of a response | `unit.zcl_server` ACE |
| Emergency, Fire and Panic: `state/action` set, not answered; a trigger of the system the keypad is in, when its arm mask holds the mode armed | The same, a SUCCESS when asked for one | `unit.zcl_server` ACE |
| Bypass and the zone lists: logged, a Default Response SUCCESS | **Deviation:** UNSUP_COMMAND, as they are not done | `unit.zcl_server` ACE |
| With an alarm system (`ias_ace.cpp`, `alarm_system.cpp`): an Arm from a keypad added checked by its code, the mode set and answered by its value; 0x04 for another code, 0x06 disarming what is disarmed, 0x05 from a keypad in no system; `state/action` set to the answer's name | The same (2026-12-01, `alarm-plan.md`) | `unit.zcl_server` ACE, `unit.alarm` |
| Get Panel Status with an alarm system: its status, its seconds left in the exit or entry delay, audible notification 1, alarm status 3 in alarm | The same | `unit.zcl_server` ACE, `unit.alarm` |
| An Arm's `state/action` event numbered by the mode asked, so an Arm night (2) or away (3) passes the filter of emergency, fire and panic and may start the entry delay | **Deviation** (the owner, 2026-12-01): only Emergency, Fire and Panic trigger | `unit.alarm` |

## Tuya's private cluster

deCONZ v2's `tuya.cpp`, `handleTuyaTimeSyncRequest`. 2026-11-27.

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| A time sync request (cluster 0xEF00, command 0x24, no Default Response) of any device answered: command 0x24, a cluster command client to server without a Default Response, to its endpoint; big-endian, the request's 16-bit sequence number, UTC and local time in seconds since 1970 | The same, by `devices/quirks/tuya_time_sync.json`, its reply a script (`ddf-quirks.md`); answered to a device of p4's table alone, as p4 sends by network address | `unit.zcl_server` the quirk of a frame; `unit.ddf_quirks` |

## Where the reading is p4's

- The coordinator's endpoint is deCONZ v2's (`zcl-server-plan.md` §1): the server of Basic,
  On/Off, Time, OTA and IAS ACE, the client of Power Configuration, Poll Control, IAS
  Zone and IAS WD. A frame from a server (a report, a response, a server's command) is
  taken as to the coordinator as the client of every cluster, so it never draws
  UNSUPPORTED_CLUSTER, as devices bind clusters to the coordinator that no endpoint lists;
  read strictly, R8 would have nearly every report answered so.
- A command known whose fields are wrong draws MALFORMED_COMMAND only where p4 checks
  them, the Query Next Image Request; a report whose records end early is SUCCESS.
