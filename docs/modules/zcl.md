# ZCL

## Overview

The zcl module turns Zigbee Cluster Library frames into fields, and fields back into frames. It keeps nothing and sends nothing: the device module and zcl_server build and read their frames through it, and do the sending themselves. It also decides the Default Response a frame received is due. The device profile's frames are [zdp](zdp.md)'s.

![The zcl module in the middle: zcl_codec, highlighted, and zcl_spec beside it. Above them, the device module and zcl_server pass in what they want to send and the frames received. They get back the octets to send and what each frame holds. Only they exchange frames with net, to their right; the codec never reaches the network. Under the codec is base, the only module it builds on.](../images/zcl-overview.png)

## Parts

**zcl_codec** handles Cluster Library frames, the ones that read, write and report a device's attributes and carry its commands. It also converts values between their octets and what a DDF script sees: a script's number or text becomes the octets of the attribute's type, and a string attribute becomes text. Xiaomi devices pack many tagged values into one attribute, their special report, and zcl_codec finds the one a DDF item asks for.

**zcl_spec** names the Cluster Library's identifiers as the specification names them: clusters, their attributes and commands, data types, status codes and the frame's fields. Every module takes them from here.

## Interface

The Overview shows everything that crosses the boundary. The codec takes and returns only octets and plain structs.

## How it works

### Where a value ends

![Three strips of boxes, top to bottom. First a whole frame: frame control, then a manufacturer code that is only there when frame control says so, then the sequence number, the command and the payload. The payload opens into one attribute: its id, then a status (only in a read's answer), then the type, highlighted, then the value, which ends where its type says, then the next attribute. The last part shows where a value ends for each kind of type. A number is as wide as its type says. A string has a one-octet length, and a long string a two-octet one, followed by that many octets. For anything else, such as an array, a structure or an unknown type, the length is not known and reading stops there.](../images/zcl-frame.png)

Only the type says where a value ends. After a value of unknown length the next attribute can't be found, so the rest of the frame is lost.

### Strings as text

![Two flows, left to right. A character string: its octets, with the NULs at the end dropped, go to legacy's UTF-8 test, which is highlighted. If the test passes, the text is UTF-8 up to the first NUL, with ill-formed parts as U+FFFD. If not, a Latin-1 test asks whether every octet is printable. If yes, the octets are read as Latin-1 and made UTF-8, a no-break space becoming a space and a soft hyphen a minus. If no, the text is "0x" and the octets in hex. An octet string keeps its NULs and goes to legacy's own octet test, also highlighted. If the test passes, the text is UTF-8 up to the first NUL. If not, it is "0x" and every octet in hex, NULs included.](../images/zcl-text.png)

The DDFs were written against legacy deCONZ, so a script gets the same text legacy deCONZ gave it. Legacy's UTF-8 tests are looser than the standard: text the standard rejects can pass them, and its ill-formed parts then become U+FFFD.

## Rules

- String text and the Xiaomi walk read as legacy deCONZ does, even where the specification differs. The Xiaomi walk keeps legacy's type lengths, not the frame reader's. The test fixtures hold legacy's answers, so a "fix" toward the specification changes what DDF scripts see.
- Writing is where the codec differs from legacy on purpose: a number its type can't hold is refused, never cut to fit.
- An attribute read one at a time points into the caller's frame, so the frame must outlive it.
- A new parser reads through a bounded stream and gets a fuzz target, because every octet a device sends is untrusted.

## Testing

```sh
cd build
ctest -R zcl_codec
```

This runs the codec's unit test, and its fuzz target on fixed inputs. The cluster library tests take the files in `test/fixtures/zcl` as arguments, so run them through ctest. Those files are legacy deCONZ's answers to the same octets; `test/fixtures/zcl/README.md` says how they were made.

## Related docs

- [Architecture](../architecture.md): where zcl sits among the modules.
- [device](device.md): the module that sends and reads every frame.
- [zdp](zdp.md): the device profile's frames.
- [Zigbee frames, in and out](../flows/zigbee.md): a frame's way through p4 in both directions.
- [Interview parity](../internal/interview-parity.md), [binding parity](../internal/binding-parity.md), [read parity](../internal/read-parity.md), [state change parity](../internal/state-change-parity.md), [keep parity](../internal/keep-parity.md): how the frames are meant to match legacy deCONZ.
- The headers: `zcl_codec.h` and `zcl_spec.h` in `src/zcl`.
