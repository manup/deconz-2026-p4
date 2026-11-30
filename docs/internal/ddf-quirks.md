# Vendor quirks: what the coordinator answers a device unlike every other

The C code knows no vendor: a quirk is data, in this tree's `devices/quirks/`, one file
a quirk, built into the program (`cmake/embed_files.cmake`). The owner, 2026-11-27: "the
c code shouldn't know about Busch Jaeger or vendors (at least as general rule) so
ideally vendor specific quirks are part of the DDFs"; asked where, since deCONZ v2's DDFs
are never edited here, Legrand has five and Busch-Jaeger none: an overlay in this tree,
files matched as a DDF is that hold only p4's keys. Without the devices to try, the
owner: "assume that it works for now and keep in DDF".

Tuya's time sync, a frame every Tuya device may send whatever its DDF, is answered the
same way, by a quirk matched by the frame rather than the device, its answer a script's;
asked where it should live, the owner, 2026-11-27: "devices/quirks is ok lets do this".

## The file

```json
{
  "manufacturername": "Legrand",
  "modelid": "Contactor",
  "manufacturercode": "0x1021",
  "coordinator": {
    "answers": [
      { "cluster": "0x0000", "attribute": "0xf000", "mf": "0x1021", "type": "0x23", "value": "0xd5" }
    ],
    "ota": { "status": "ABORT" }
  }
}
```

- **Its match**: `manufacturername`, a `$MF_` constant resolved, compared as a DDF's is,
  but for case; `modelid`, only beside a manufacturer; `manufacturercode`, the node
  descriptor's, for a vendor whose devices Basic does not name (deCONZ v2 names
  Busch-Jaeger's by it). One at least, every one given must hold. Of the files that
  match a device, the one naming its model is its, then one naming its manufacturer,
  then one naming its code alone.
- **`answers`**: an attribute of a cluster the coordinator serves, Basic or Time, read
  by the device, answered with `value` of `type` in place of the coordinator's own. `mf`
  is the read's manufacturer code, none for a read that is not manufacturer specific. A
  type of a fixed length, an integer of up to 8 octets; numbers as a DDF writes them, a
  JSON integer or a hex string.
- **`ota`**: the status a Query Next Image Request is answered with in place of
  NO_IMAGE_AVAILABLE, by R8's name: `ABORT` or `NO_IMAGE_AVAILABLE`.

A quirk of a frame names no device and answers every one that sends the frame, as deCONZ v2
answers Tuya's time sync whoever sends it:

```json
{
  "frame": { "cl": "0xef00", "cmd": "0x24" },
  "coordinator": {
    "reply": { "cmd": "0x24", "fc": "0x11", "script": "tuya_time_sync_reply.js" }
  }
}
```

- **`frame`**: the cluster command answered, of a device p4's table holds, whatever else
  took it; it then gets no Default Response.
- **`reply`**: the answer's command and frame control, to the sender's endpoint, its
  payload the script's result as hex text. The script, beside the file, has `ZclFrame`
  (the request), `Param.utc` and `Param.local` (seconds since 1970, the zone's offset at
  now added). The name is `reply`, `answers` being an attribute's above.

A file of another shape is refused whole, and the start's log names the first refused.

## The quirks

| File | What | deCONZ v2 |
| --- | --- | --- |
| `ikea_tradfri_remote_control.json` | Basic's application version 17: its left and right buttons send no hold or long press without it (firmware 2.3.014 and later) | `basic.cpp` |
| `legrand.json` | Basic's 0xF000, manufacturer specific to Legrand's 0x1021, as 0x000000D5, which its devices read to pair | `basic.cpp`, by the frame's manufacturer code |
| `busch_jaeger.json` | an OTA query answered ABORT, by the node descriptor's code 0x112E | `std_otau2`, by the query's manufacturer code |
| `tuya_time_sync.json` | a time sync request (0xEF00, 0x24) answered: its sequence number, UTC and local time, big-endian | `tuya.cpp`'s `handleTuyaTimeSyncRequest`, every device |

Built: `src/ddf/ddf_quirks.h` (`unit.ddf_quirks`), answered by `zcl_server`
(`unit.zcl_server` OTA, Basic and the quirk of a frame).
