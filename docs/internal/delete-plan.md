# Deleting a device

The owner, 2026-11-27, of a light sensor that, reset, could not join again because the
network kept its link key from an earlier join (`status.md` Z8): "Let's support the
automatic fix via delete in api and also the webapp". Asked whether a delete also tells
the device to leave, as deCONZ v2's REST delete of a light or sensor does: "Send a leave".
And whether it works for a device only the network knows, one that never finished
joining and so is in p4's table only while heard: "Yes, forget it too".

## 1. deCONZ v2

- No `DELETE /devices`: a device is deleted from its GUI (`NodeRemoved`), which calls
  `RestDevices::deleteDevice`: each of its sensors and lights marked deleted (`deleteSensor`,
  `deleteLight`, their `nodes` and `sensors` rows' state "deleted"), its `devices` row
  deleted with every row that cascades from it (`deleteDeviceDb`), a `deleted` event.
- `DELETE /lights/<id>` and `/sensors/<id>` mark the one resource deleted and send the
  device a ZDP leave ("reset"), tried up to 10 times (`resetRetryCount`).
- Its firmware keeps no link key of a device's own, so nothing like Z8 arises there.

## 2. p4

`DELETE /api/<key>/devices/<uniqueid>`, p4's own, a draft for comment, and a Delete in the
web app's device panel, which asks once more before it calls it. For a device of the
model:

1. a ZDP Mgmt_Leave_req (0x0034) to it, no rejoin, its children kept, APS acknowledged,
   sent once: a sleeper's waits at its parent for its next poll;
2. the device released as one that leaves is, its resources and requests ended, but not
   kept as known for the rest of the run;
3. its rows deleted from zll.db as deCONZ v2's `deleteDeviceDb` deletes them, the `devices`
   row and all that cascades from it (`device_descriptors`, `device_gui`, `sub_devices`,
   `resource_items`, `dev_resource_items`, `zcl_values`), its lights' `nodes` rows marked
   deleted as deCONZ v2's `deleteLight` marks them, their ids not given again;
4. the network's link key of it forgotten (`Zb_CoreForgetLinkKey`, through a new
   `ZIGBEE_M_FORGET_LINK_KEY` to network 0), which saves its state soon after.

For an IEEE address only the network knows (its `net_keypair` or `net_child`), step 4
alone. Anything else: deCONZ v2's 404, resource not available. The answer, as deCONZ v2's
deletes: `[{"success": {"id": "<uniqueid>"}}]`.

## 3. Open

- The NWK frame counter window kept for the device. phoscon-zbstack-41, 2026-11-27: a
  new join to the coordinator as parent clears it already (its D-219); a device that joins
  through a router and later reaches the coordinator directly is dropped as a replay
  until a public call drops it, which that project proposes to its owner
  (`Zb_CoreForgetDevice`). Until then `Zb_CoreForgetLinkKey` alone.
- The leave tried more than once, as deCONZ v2's 10.
- A `deleted` event on the deCONZ v2 stream.
