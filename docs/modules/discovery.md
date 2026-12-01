# Discovery module

## Overview

The discovery module is how a client on the LAN finds the gateway without being told its address, as deCONZ v2 does: SSDP on 239.255.255.250:1900 and `/description.xml`. Clients such as homebridge-deconz and the Phoscon app search for it this way.

A client finds the gateway in two steps. It searches by SSDP, and then reads `/description.xml` at the address the answer names.

![Five columns. On the left, the clients on the LAN; next, SSDP's multicast group 239.255.255.250 port 1900 and, below it on the io thread, the http actor; in the middle, on a thread of its own, discovery_actor with discovery_ssdp under it; on the right, on the core thread, the REST actor. A client's M-SEARCH reaches the actor through the group, and the actor's NOTIFYs reach the clients through it. The actor answers a search straight to the searcher, highlighted: the answer's LOCATION is the address of /description.xml. The client then GETs that file through the http actor, which passes the request to the actor and the description back. The actor asks the REST actor for the gateway's identity: bridge id, uuid, name and port. A note below gives the order: once the identity is known, NOTIFYs; then a search answered; then the description read.](../images/discovery-overview.png)

## Parts

**discovery_actor** runs on a thread of its own. It owns the SSDP socket, answers each M-SEARCH for the gateway, and sends three NOTIFYs, one per target, every 20 seconds. It is also the handler of `/description.xml`'s site.

**discovery_ssdp** writes SSDP's messages and the description as deCONZ v2 writes them, and picks which of the host's addresses a client can reach. It keeps nothing and sends nothing.

**discovery_msg** is how the actor asks the REST actor for the gateway's identity: its bridge id, its uuid, its name and its HTTP port.

## How it works

### When it tells

The actor tells nothing until the bridge id is known. It asks the REST actor every second until then, and every 20 seconds after, so a new address or a coordinator that came up late is picked up. If the socket can't be bound or joined to the group, as before a host has its route, it tries again every second.

![Four lanes over time, real for the first five seconds, then a gap and the marks at 23, 33 and 43 seconds. The socket lane: joining the group fails at 0 and 1 s and takes at 2 s. The identity lane: asked each second; the answers at 0, 1 and 2 s carry bridge id 0, the answer at 3 s, highlighted, carries the bridge id; then it is asked at 23 and 43 s. The NOTIFY lane: three NOTIFYs right after the answer at 3 s, and again after the asks at 23 and 43 s. The M-SEARCH lane: a search at about 2.5 s gets no answer, one for ssdp:all at about 4 s gets three, one for upnp:rootdevice at 33 s gets one.](../images/discovery-timeline.png)

### The address told

A client must be told an address it can reach, and a host may have several. The actor asks a few questions in turn, and the first that holds picks the address.

![Five questions asked top to bottom, each answered yes to the right with the address told, or no down to the next, with an example from a host of two interfaces: does --http-listen name one IPv4 address; is it /description.xml, which gets the address the client connected to; is the asker on a subnet of the host's, highlighted, the usual answer to a search; does the system route to the group; else the first IPv4 address neither loopback nor link-local. A request's Host field is never one of the questions.](../images/discovery-address.png)

`--upnp=0` turns SSDP off, as in deCONZ v2. SSDP is off too when `--http-listen` is a loopback address or an IPv6 one, since no client on the LAN could reach the API at the IPv4 address SSDP tells. `/description.xml` is served either way.

## Rules

- The address is never taken from a request's `Host` field.
- A gateway whose zll.db keeps no uuid is told one made from its bridge id, the same every run.
- The SSDP socket shares port 1900 with the host's other SSDP listeners. A socket that can't be bound or joined, and a datagram that can't be sent, is logged once, and the rest of the process runs on.

## Testing

```sh
cd build
ctest -R discovery
```

The unit test checks the answers and NOTIFYs against deCONZ v2's text to the octet, and the description's fields. integration.discovery runs the actor behind the http actor, on loopback ports the system picks, with its NOTIFYs sent to the test's own port, never to the multicast group.

## Related docs

- [Architecture](../architecture.md): the whole process, its threads and how its actors talk.
- [http](http.md): the server that passes `/description.xml` to this module.
- The headers in `src/discovery`: `discovery_actor.h` for the actor, `discovery_ssdp.h` for the messages.
