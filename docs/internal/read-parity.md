# Reads: p4 against deCONZ v2

What deCONZ v2 does to read a device's items (`device.cpp`: `DEV_GetPollItems` and
the poll states `DEV_PollIdleStateHandler`, `DEV_PollNextStateHandler`,
`DEV_PollBusyStateHandler`; `device_tick.cpp`, which visits the devices;
`device_access_fn.cpp`, `readZclAttribute`), what p4's does (`src/device/item_read.h`,
its answers matched in `src/device/device_read.c`), and the test that holds it. 2026-11-19.

The owner, 2026-11-19, of the next steps proposed ("2. The DDF read and write functions
… the State column would then fill within seconds of a restart, instead of waiting for
each device's next report"): "lets proceed on your suggestions". As for the bindings,
p4 does at least what deCONZ v2 does with each outcome; a row where p4 does otherwise is
marked **deviation**, one not done yet **open**.

## When a device is visited

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| The device tick starts 8 s after the plugin (`DEV_TICK_BOOT_TIME`), then visits one device a second (`TICK_INTERVAL_IDLE`), round robin, while fewer than 4 APS requests are unconfirmed (`DA_ApsUnconfirmedRequests`); a visit is `REventPoll` | The same: 8 s after the network is up, one device a second, round robin over those with resources, while fewer than 4 of the model's requests are unconfirmed (`ITEM_READ_REQUESTS_OUT_MAX`, every request of the model's counted, as deCONZ v2 counts every APS request) | `unit.item_read`; `sim.model` reads |
| The tick skips a device that is not reachable (`Device::reachable`): its receiver on and `state/reachable` false, or a sleeper not heard in the last 8 s | The same: a device not reachable is not visited; a sleeper only when heard | `sim.model` reads |
| A device turns unreachable after more than 16 APS confirms failed in a row (`MaxIdleApsConfirmErrors`), any request's; reachable again when heard | The same count, of every request the model sends (`ModelDevice.confirmsFailed`), reachable again on any frame from it | `unit.model` testReachable |
| A device is read when it is awake (`REventAwake`): a frame that set an item its DDF marks `awake`, a Power Configuration frame, or a MAC Data Request; a sleeper only so, not by the tick | The same (`DeviceParse_Indication`'s answer, `Device_OnPolled`) | `sim.model` reads |
| The tick waits for the visit's end, or 10 s (`TICK_INTERVAL_POLL_TIMOUT`) | It moves on when the visit ends or after 10 s; a visit still running carries on | `unit.item_read` |

## Which items

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| An item with read parameters whose function is not `none` | The same, `zcl:attr` only (`DdfItem.read`) | `unit.item_read` due |
| Its refresh interval the DDF's or the generic item's `refresh.interval`; none, or 0, with a read function: 30 s (`device_ddf_init.cpp`) | The same | `unit.item_read` due |
| Due when no ZCL report came within the interval, and no value from the device was set within it | Due when no value came from the device within it (`ModelItem.heardAtMs`): a report and a read's answer both set it. **deviation**: nor when its read was answered within it (`ModelItem.answeredAtMs`), its value set or not. On the bench the IKEA bulbs' `attr/productid`, Basic's 0x000A, an octet string, to which p4 gives a script no `Attr.val` (what deCONZ v2's library makes of one is not known), was set never and read on every visit, about 15 times a minute, where its interval is a day | `unit.item_read` due |
| An item restored from zll.db is set at its row's time (`lastSet`), so read once its interval has passed since | The same (`docs/internal/db-parity.md`) | `sim.model` kept plug's items |
| An attribute the device answered as unsupported (0x86) is never read again in the run (`setZclUnsupportedAttribute`) | The same (`ModelItem.isUnsupported`) | `unit.item_read`; `sim.model` reads |

## A read

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| One item at a time: a Read Attributes of its attributes, to its endpoint (0: the sub-device's), of its manufacturer code, default response disabled, without an APS acknowledgement (`ZCL_ReadAttributes`, its `ApsTxAcknowledgedTransmission` commented out) | The same (`ZclCodec_ReadAttributesMfr`) | `unit.item_read`; `sim.model` reads |
| The confirm waited for 20 s (`MaxConfirmTimeout`), the answer then 2 s, or 8 s for a sleeper (`maxResponseTime`) | The same | `unit.item_read` |
| The answer is a ZCL response of the read's cluster and sequence number (or any, with `noseq`); its value set by the item's parse function as any frame's | The same, `noseq` too; a cluster command server to client answers a `zcl:cmd` read, as deCONZ v2's response event takes one | `sim.model` reads; `unit.model` zcl:cmd read |
| A `zcl:cmd` read: `sendZclCommand`, the function's cluster and command, a cluster command client to server without a Default Response (manufacturer specific with an `mf`), `fc` in its place; its payload the `eval`'s result as hex text (`QByteArray::fromHex`) | The same (`Device_CommandControl`, `DeviceParse_CommandText`) | `unit.model` zcl:cmd read |
| A confirm failed, no confirm, or no answer: tried again, three times at most (`MaxPollItemRetries`), then the next item | The same | `unit.item_read` |
| A request the network did not take: tried again after the answer's wait | The same | `unit.item_read` |

## A device that answers nothing

| deCONZ v2 | p4 | Held by |
| --- | --- | --- |
| Read on: each visit every item due, three attempts each; its reads, unacknowledged, are confirmed, so it does not turn unreachable by them | **deviation** (the owner, 2026-11-19, of the binding rounds: "indeed this should be exponatial backoff"): a visit ends once an item is given up and nothing in it was answered; after such a visit the device's reads rest 5 s, twice as long after each that follows, an hour at most; any frame from it ends the rest. In the sim, two silent hours cost the plug at most 39 reads, where reading on cost about 3 300 | `unit.item_read` quiet; `sim.model` reads |

## Not done

- **open**: deCONZ v2's 15 s between two `tuya` reads, across every device; a `tuya` read is
  the function file's frame, Tuya's data query to endpoint 1 (`ddf-function-scripts.md`),
  sent when the item is due as any read is.
- **open**: an octet string's `Attr.val` (`DeviceParse_AttrValue` gives none: what deCONZ v2's
  library makes of one is not known). The IKEA bulbs' `attr/productid`, Basic's 0x000A,
  is one: its read is answered, and its item is never set.
- **open**: writes, each a state change, verified by the reads' answers
  (`state-change-parity.md`).
