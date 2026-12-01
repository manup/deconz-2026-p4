# ZDP

## Overview

The zdp module turns the frames of Zigbee's device profile into fields, and fields back into frames. These are the requests p4 sends to a device's endpoint 0 and the responses it reads back. Like [zcl](zcl.md), it keeps nothing and sends nothing: the device module builds and reads its frames through it, and does the sending itself. zcl_server only reads a device's manufacturer code from its node descriptor.

![The zdp module in the middle: zdp_codec, highlighted, for descriptors, bindings, neighbour tables and leave. Above it, the device module passes in what it wants to send and the frames received. It gets back the octets to send and what each frame holds. Only device exchanges frames with net, to their right; the codec never reaches the network. Model, beside the codec, hands it a descriptor kept in zll.db and gets one back, to read or to store. Under the codec is base, the only module it builds on.](../images/zdp-overview.png)

## Parts

**zdp_codec** makes the requests and reads their responses. Its users in the device layer are the interview, the binding round, the network map and a device's delete. The figure shows which requests each one sends, and what it reads back.

![Requests on the left, the responses that answer them on the right, grouped by who sends them. The interview sends Node_Desc_req, Active_EP_req and Simple_Desc_req and reads the device's kind, its endpoints and each endpoint's clusters. The binding round sends Bind_req, Unbind_req and Mgmt_Bind_req and reads a status or a page of the binding table. The network map sends Mgmt_Lqi_req and reads a page of the neighbour table. A delete sends Mgmt_Leave_req once, and nothing waits for an answer. Highlighted above the arrows: each response's cluster is its request's with the top bit, 0x8000, set.](../images/zdp-pairs.png)

A Bind_req or an Unbind_req can name a device's endpoint or a group. The binding round uses a group for a groupcast binding.

The model also uses the codec to read and store a simple descriptor in zll.db the way deCONZ v2 keeps it.

**zdp_spec** names the device profile's identifiers as the specification names them: the profile, its request and response clusters, status codes and a binding's address modes. Every module takes them from here.

## Interface

The Overview shows everything that crosses the boundary. The codec takes and returns only octets and plain structs.

## How it works

### A request and its response

A Simple_Desc_req and its response show how a ZDP request and its answer are laid out.

![Two octet strips with invented values. Above, a Simple_Desc_req: a sequence number, the address of the device asked about, low octet first, and the endpoint. Below, its Simple_Desc_rsp: the same sequence number, a status and the address, bracketed as what every response opens with; then a length, and the descriptor it measures: endpoint, profile, device, version, the count of input clusters and the clusters, the count of output clusters and the clusters. A bracket under the descriptor says this is what zll.db keeps, as deCONZ v2 keeps it.](../images/zdp-frames.png)

The device layer finds a response by its cluster and the sequence number it repeats. A status other than success carries no descriptor.

### A table, page by page

A router's neighbour table doesn't fit in one frame, so the device layer reads it a page at a time.

![A sequence between the device layer and a router, beside the table it gathers. The device layer asks for the neighbour table from index 0; the answer says the table has 7 entries and carries the first 3. It asks from 3 and gets 3 more, then from 6 and gets the last one; at index 7 the round ends. On the right the 7 records stand in three brackets, one per answer.](../images/zdp-lqi.png)

A neighbour table's round also stops at an empty page, at 64 records or at 24 pages, so a router that lies about its table's size can't keep it going. The binding table is read the same way, with Mgmt_Bind_req, until its end or an empty page.

## Rules

Every response is untrusted. A response cut short, or one that holds more endpoints or clusters than the codec has room for, is refused. A refused response leaves the caller's output as it was.

![Three responses as octet strips, each with the field that refuses it outlined in red. An Active_EP_rsp says four endpoints but carries two: invalid. An Active_EP_rsp says nine endpoints, one more than the codec holds: no space. A Simple_Desc_rsp says its descriptor is 22 octets, but the fields end at 20: invalid. Every response is untrusted, and a refused one leaves the caller's output as it was.](../images/zdp-refused.png)

- A simple descriptor is kept as deCONZ v2 keeps it, so zll.db stays readable by both.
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
- [Interview parity](../internal/interview-parity.md), [binding parity](../internal/binding-parity.md), [network map plan](../internal/network-map-plan.md), [keep parity](../internal/keep-parity.md): how the frames are meant to match deCONZ v2.
- The headers: `zdp_codec.h` and `zdp_spec.h` in `src/zdp`.
