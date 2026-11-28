# ZDP

## Overview

The zdp module turns the frames of Zigbee's device profile into fields, and fields back into frames. These are the requests p4 sends to a device's endpoint 0 and the responses it reads back. Like [zcl](zcl.md), it keeps nothing and sends nothing: the device module and zcl_server build and read their frames through it, and do the sending themselves.

![The zdp module in the middle: zdp_codec, highlighted, for descriptors, bindings, neighbour tables and leave. Above it, the device module and zcl_server pass in what they want to send and the frames received. They get back the octets to send and what each frame holds. Only they exchange frames with net, to their right; the codec never reaches the network. Model, beside the codec, hands it a descriptor kept in zll.db and gets one back, to read or to store. Under the codec is base, the only module it builds on.](../images/zdp-overview.png)

## Parts

**zdp_codec** makes the requests and reads their responses:

- **The interview:** the node descriptor, the active endpoints and each endpoint's simple descriptor. zcl_server reads a device's manufacturer code from its node descriptor.
- **Bindings:** Bind and Unbind, to a device or to a group, and the binding table a device reports.
- **The network map:** the neighbour table each router reports, a page at a time.
- **Leave:** the request that tells a device to leave the network when it is deleted.

The model also uses it to read and store a simple descriptor in zll.db the way legacy deCONZ keeps it.

## Interface

The Overview shows everything that crosses the boundary. The codec takes and returns only octets and plain structs.

## Rules

- Every response is untrusted: a response cut short is refused, and a refusal leaves the output as it was.
- What a response holds is taken only up to the codec's limits on endpoints and clusters, beyond which it is refused.
- A simple descriptor is kept as legacy deCONZ keeps it, so zll.db stays readable by both.
- A new parser reads through a bounded stream and gets a fuzz target.

## Testing

```sh
cd build
ctest -R zdp_codec
```

This runs the codec's unit test, and its fuzz target on fixed inputs.

## Related docs

- [Architecture](../architecture.md): where zdp sits among the modules.
- [device](device.md): the module that sends and reads every frame.
- [model](model.md): what is kept in zll.db, descriptors among it.
- [zcl](zcl.md): the Cluster Library's frames.
- [Interview parity](../internal/interview-parity.md), [binding parity](../internal/binding-parity.md), [network map plan](../internal/network-map-plan.md), [keep parity](../internal/keep-parity.md): how the frames are meant to match legacy deCONZ.
- The header: `zdp_codec.h` in `src/zdp`.
