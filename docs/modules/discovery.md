# Discovery module

## Overview

The discovery module is how a client on the LAN finds the gateway without being told its address, as deCONZ v2 does: SSDP on 239.255.255.250:1900 and `/description.xml`. Clients such as homebridge-deconz and the Phoscon app search for it this way.

![Five columns. On the left, the clients on the LAN; next, SSDP's multicast group 239.255.255.250 port 1900 and, below it on the io thread, the http actor; in the middle, on a thread of its own, discovery_actor with discovery_ssdp under it; on the right, on the core thread, the REST actor. A client's M-SEARCH reaches the actor through the group, and the actor's NOTIFYs reach the clients through it. The actor answers a search straight to the searcher, highlighted: the answer's LOCATION is the address of /description.xml. The client then GETs that file through the http actor, which passes the request to the actor and the description back. The actor asks the REST actor for the gateway's identity: bridge id, uuid, name and port. On the site the figure plays these steps in order, with a caption for each.](../images/discovery-overview.png)

A search is answered to the searcher alone. What the gateway tells, its bridge id, uuid, name and port, is the REST actor's; the discovery actor only asks.

## Parts

**discovery_actor** owns the SSDP socket and is the handler of `/description.xml`'s site.

**discovery_ssdp** writes SSDP's messages and the description as deCONZ v2 writes them, and picks which of the host's addresses a client can reach. It keeps nothing and sends nothing.

**discovery_msg** is how the actor asks the REST actor for the gateway's identity.

## How it works

### When it tells

![Four lanes over time, real for the first five seconds, then a gap and the marks at 23, 33 and 43 seconds. The socket lane: joining the group fails at 0 and 1 s and takes at 2 s. The identity lane: asked each second; the answers at 0, 1 and 2 s carry bridge id 0, the answer at 3 s, highlighted, carries the bridge id; then it is asked at 23 and 43 s. The NOTIFY lane: three NOTIFYs right after the answer at 3 s, and again after the asks at 23 and 43 s. The M-SEARCH lane: a search at about 2.5 s gets no answer, one for ssdp:all at about 4 s gets three, one for upnp:rootdevice at 33 s gets one. On the site a playhead runs across in real time for the first five seconds, lighting each mark as it passes.](../images/discovery-timeline.png)

Nothing is told before the bridge id is known. Asking again every 20 s picks up a new address, or a coordinator that came up late.

### The address told

![Five questions asked top to bottom, each answered yes to the right with the address told, or no down to the next, with an example from a host whose interfaces are 192.0.2.10/24 and 198.51.100.7/24. First: does --http-listen name one IPv4 address? Then that address, to every asker. Second: is it /description.xml? Then the address the client connected to. Third, highlighted, the usual answer to a search: is the asker on a subnet of the host's? Then the host's address on that subnet: an M-SEARCH from 198.51.100.40 is answered with 198.51.100.7. Fourth: does the system route to the group? Then the address it sends from, for a NOTIFY or an asker on no subnet of the host's. Else, the first IPv4 address that is neither loopback nor link-local.](../images/discovery-address.png)

`--upnp=0` turns SSDP off, as in deCONZ v2. SSDP is off too when `--http-listen` is a loopback address or an IPv6 one, since no client on the LAN could reach the API at the IPv4 address SSDP tells. `/description.xml` is served either way.

## Rules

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
