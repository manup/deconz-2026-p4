# Discovery module

## Overview

The discovery module is how a client on the LAN finds the gateway without being told its address, as deCONZ v2 does: SSDP on 239.255.255.250:1900 and `/description.xml`. Clients such as homebridge-deconz and the Phoscon app search for it this way.

## Parts

**discovery_actor** runs on a thread of its own. It owns the SSDP socket, answers each M-SEARCH for the gateway, and sends a NOTIFY every 20 seconds. It is also the handler of `/description.xml`'s site.

**discovery_ssdp** writes SSDP's messages and the description as deCONZ v2 writes them, and picks which of the host's addresses a client can reach. It keeps nothing and sends nothing.

**discovery_msg** is how the actor asks the REST actor for the gateway's identity: its bridge id, its uuid, its name and its HTTP port.

## Interface

The actor tells nothing until the bridge id is known. It asks again every second until then, and every 20 seconds after, so a new address or a coordinator that came up late is picked up.

Each answer names the address of the host's on the asking client's subnet. `/description.xml` names the address the client connected to.

`--upnp=0` turns SSDP off, as in deCONZ v2. SSDP is off too when `--http-listen` is a loopback address, since no client on the LAN could reach the API. `/description.xml` is served either way.

## Rules

- The address is never taken from a request's `Host` field.
- A gateway whose zll.db keeps no uuid is told one made from its bridge id, the same every run.
- The SSDP socket shares port 1900 with the host's other SSDP listeners. If it can't be bound, that is logged and the rest of the process runs on.

## Testing

```sh
cd build
ctest -R discovery
```

The unit test checks every message against deCONZ v2's text. integration.discovery runs the actor behind the http actor, on loopback ports the system picks, and never sends to the multicast group.

## Related docs

- [Architecture](../architecture.md): the whole process, its threads and how its actors talk.
- [http](http.md): the server that passes `/description.xml` to this module.
- The headers in `src/discovery`: `discovery_actor.h` for the actor, `discovery_ssdp.h` for the messages.
