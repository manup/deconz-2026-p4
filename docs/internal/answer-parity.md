# What p4 answers to a device's frames: p4 against legacy

What legacy deCONZ sends back to a frame a device sends it unasked, or that asks for an
answer (`aps_controller_wrapper.cpp`, `ZclDefaultResponder`, its OTA plugin `std_otau2`),
what p4 sends (`ZclCodec_DefaultStatus` in `src/zcl/zcl_codec.h`, the answers in
`src/zcl_server/zcl_server.h`, `zcl-server-plan.md`), and the test that holds it. A row where p4 does otherwise is
marked **deviation**, and one not done yet **open**. The answer to a Query Next Image
Request is `interview-parity.md`'s (`attr/otaversion`). 2026-11-26.

The owner, 2026-11-26, asked whether a device asking for a ZCL Default Response gets one,
and of the choice between legacy's SUCCESS to everything and the Cluster Library's
statuses: "Yes lets do this spec correct". In `layers-plan.md` the decision is
`aps_router`'s, once every behaviour has had the frame; until that layer is built
`zcl_server` makes it, the device layer having had the frame first.

## A frame's Default Response

ZCL R8 2.5.12.2: a Default Response to a unicast command that is not one itself, when no
other command answers it with its sequence number, when its default response is not
disabled or an error results, and not to a frame in error sent by broadcast or groupcast.

| Legacy | p4 | Held by |
| --- | --- | --- |
| A Default Response to a ZCL frame (not ZDP, not of the OTA cluster) sent to the coordinator's network address, not itself one, its default response not disabled, unless the frame's handling sent a frame to the sender of its cluster and sequence number | The same frames, to the coordinator's network or IEEE address, never to a broadcast address (0xfff8 and up), to its endpoint or to the broadcast endpoint, of any profile but ZDP and Green Power; the OTA cluster's too, but for a Query Next Image Request, which its own answer answers | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| SUCCESS, always | **Deviation** (the owner's choice): SUCCESS to a frame an item's parse took, and to the general commands a client receives, Report Attributes and the responses to Read and Write Attributes, Configure Reporting and Read Reporting Configuration; else UNSUPPORTED_CLUSTER (0xc3) to a frame to the server side of a cluster the coordinator's endpoint does not serve (Time, say), MALFORMED_COMMAND (0x80) to a Query Next Image Request of a length none has, UNSUP_COMMAND (0x81) to any other, as R8 deprecates the general and manufacturer statuses for it | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| Only when the frame's default response is not disabled | **Deviation**, as 2.5.12.2 asks: an error is answered whether or not it is disabled; a SUCCESS only when it is not | `unit.zcl_codec` Default Response |
| A frame to the broadcast endpoint answered as any | **Deviation**, as 2.3.2.1 asks: a SUCCESS, no error | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| Its frame: general, the direction turned, default response disabled, the frame's manufacturer code when it had one, its sequence number; the frame's command and the status; to the sender's endpoint from the one it came to, radius 0 | The same, from the coordinator's endpoint, APS acknowledged as p4's answers are | `unit.zcl_codec` Default Response; `sim.model` Default Responses |
| No count, no log | Counted by status, and the frames to senders the model does not know, which are not answered; each device's first of a status in a run logged with the cluster and command it answered, the counts logged at the stop | `sim.model` Default Responses |

## Where the reading is p4's

- The coordinator's endpoint is legacy's (`zcl-server-plan.md` §1): the server of Basic,
  On/Off, Time, OTA and IAS ACE, the client of Power Configuration, Poll Control, IAS
  Zone and IAS WD. A frame from a server (a report, a response, a server's command) is
  taken as to the coordinator as the client of every cluster, so it never draws
  UNSUPPORTED_CLUSTER, as devices bind clusters to the coordinator that no endpoint lists;
  read strictly, R8 would have nearly every report answered so.
- A server declared whose requests are not answered yet (Basic's and Time's reads, IAS
  ACE's commands, `zcl-server-plan.md` §3) draws UNSUP_COMMAND until its step is built.
- A command known whose fields are wrong draws MALFORMED_COMMAND only where p4 checks
  them, the Query Next Image Request; a report whose records end early is SUCCESS.
