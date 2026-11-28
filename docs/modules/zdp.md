# ZDP

## Overview

The zdp module turns the frames of Zigbee's device profile into fields, and fields back into frames. These are the requests p4 sends to a device's endpoint 0 and the responses it reads back. Like [zcl](zcl.md), it keeps nothing and sends nothing: the device module builds and reads its frames through it, and does the sending itself. zcl_server only reads a device's manufacturer code from its node descriptor.

![The zdp module in the middle: zdp_codec, highlighted, for descriptors, bindings, neighbour tables and leave. Above it, the device module passes in what it wants to send and the frames received. It gets back the octets to send and what each frame holds. Only device exchanges frames with net, to their right; the codec never reaches the network. Model, beside the codec, hands it a descriptor kept in zll.db and gets one back, to read or to store. Under the codec is base, the only module it builds on.](../images/zdp-overview.png)

## Parts

**zdp_codec** makes the requests and reads their responses:

- **The interview:** the node descriptor, the active endpoints and each endpoint's simple descriptor.
- **Bindings:** Bind and Unbind, to a device or to a group, and the binding table a device reports.
- **The network map:** the neighbour table each router reports, a page at a time.
- **Leave:** the request that tells a device to leave the network when it is deleted.

The model also uses it to read and store a simple descriptor in zll.db the way legacy deCONZ keeps it.

**zdp_spec** names the device profile's identifiers as the specification names them: the profile, its request and response clusters, status codes and a binding's address modes. Every module takes them from here.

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
- The headers: `zdp_codec.h` and `zdp_spec.h` in `src/zdp`.
