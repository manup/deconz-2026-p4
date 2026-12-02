# ZCL

## Overview

The zcl module turns Zigbee Cluster Library frames into fields, and fields back into frames. It keeps nothing and sends nothing: the device module and zcl_server build and read their frames through it, and do the sending themselves. It also decides the Default Response a frame received is due. The device profile's frames are [zdp](zdp.md)'s.

![The zcl module in the middle: zcl_codec, highlighted, and zcl_spec beside it. Above them, the device module and zcl_server pass in what they want to send and the frames received. They get back the octets to send and what each frame holds. Only they exchange frames with net, to their right; the codec never reaches the network. Under the codec is base, the only module it builds on.](../images/zcl-overview.png)

## Parts

**zcl_codec** handles Cluster Library frames, the ones that read, write and report a device's attributes and carry its commands. It also converts values between their octets and what a DDF script sees. A script's number or text becomes the octets of the attribute's type, and a string attribute becomes text.

**zcl_spec** names the Cluster Library's identifiers as the specification names them: clusters, their attributes and commands, data types, status codes and the frame's fields. Every module takes them from here.

## Interface

The Overview shows everything that crosses the boundary. The codec takes and returns only octets and plain structs.

## How it works

### Where a value ends

Every attribute in a frame carries its type, and only the type says where its value ends.

![Three strips of boxes, top to bottom. First a whole frame: frame control, then a manufacturer code that is only there when frame control says so, then the sequence number, the command and the payload. The payload opens into one attribute: its id, then a status (only in a read's answer), then the type, highlighted, then the value, which ends where its type says, then the next attribute. The last part shows where a value ends for each kind of type. A number is as wide as its type says. A string has a one-octet length, and a long string a two-octet one, followed by that many octets. For anything else, such as an array, a structure or an unknown type, the length is not known and reading stops there.](../images/zcl-frame.png)

After a value of unknown length the next attribute can't be found, so the rest of the frame is lost.

### A report, octet by octet

A temperature report shows the same fields with example octets, and what the bits of the frame control mean.

![An octet strip of a temperature report with invented values: frame control 08, sequence 2a, command 0a, attribute 00 00, type 29, value c4 09, then a dashed field marked next, where another attribute would begin. Brackets above mark the header and the payload's one attribute. Below, the frame control is opened into its bits: reserved, disable default response 0 so one is wanted, direction 1 so server to client, manufacturer specific 0 so no code follows, frame type 00 so a general command.](../images/zcl-decode.png)

A frame whose manufacturer-specific bit is set carries a two-octet manufacturer code after the frame control.

### Strings as text

A string attribute reaches a DDF script as text. Which text depends on whether its octets pass deCONZ v2's tests.

![Two flows, left to right. A character string: its octets, with the NULs at the end dropped, go to deCONZ v2's UTF-8 test, which is highlighted. If the test passes, the text is UTF-8 up to the first NUL, with ill-formed parts as U+FFFD. If not, a Latin-1 test asks whether every octet is printable. If yes, the octets are read as Latin-1 and made UTF-8, a no-break space becoming a space and a soft hyphen a minus. If no, the text is "0x" and the octets in hex. An octet string keeps its NULs and goes to deCONZ v2's own octet test, also highlighted. If the test passes, the text is UTF-8 up to the first NUL. If not, it is "0x" and every octet in hex, NULs included.](../images/zcl-text.png)

The DDFs were written against deCONZ v2, so a script gets the same text deCONZ v2 gave it. deCONZ v2's UTF-8 tests are looser than the standard. Text the standard rejects can pass them, and its ill-formed parts then become U+FFFD.

### A value written

A value a script writes becomes the octets of the attribute's type. A value the type can't hold is refused.

![Rows from a script's value through the attribute's type to the octets sent. 2500 as int16 becomes c4 09, low octet first; -1 as int16 becomes ff ff. 300 as uint8, -1 as uint16 and 2 as boolean are refused, outlined in red, and nothing is sent. 1 as boolean becomes 01. The text "Lamp" as a character string becomes its length, 04, then its four octets.](../images/zcl-encode.png)

### The Default Response

A frame p4 receives may be due a Default Response. The codec decides which one, and zcl_server sends it once the device layer has had the frame.

![Questions left to right with errors at the end. A frame that is a Default Response, or was answered otherwise, gets none. A frame taken, or a report or a response, goes down to "asks for one?": SUCCESS if its Default Response is not disabled, none if it is. Any other frame gets none when sent to the broadcast endpoint, and otherwise, highlighted, the first error that holds: MALFORMED_COMMAND when its fields are wrong, UNSUPPORTED_CLUSTER for a server side the coordinator's endpoint has not, UNSUP_COMMAND for any other; an error is sent even when the frame disabled the Default Response. Every "none" leads into one bar.](../images/zcl-default.png)

The figure starts from a unicast frame. A broadcast or group frame gets none.

### An IAS zone enrolled

zcl_server makes the coordinator the CIE of every device that serves IAS Zone, as deCONZ v2 does, so the zone sends its alarms to the coordinator. Enrolling a zone takes a few requests and answers.

![A state machine of nine states. From INIT, when the zone is heard, READ asks for its zone state and CIE address and moves to WAIT_READ. An answer with the CIE address unset leads to WRITE_CIE, which writes the coordinator's address and waits in WAIT_WRITE; its response leads back to READ. An answer that is not enrolled leads to DELAY_ENROLL, which waits 5 seconds, then ENROLL sends an Enroll Response, WAIT_ENROLL waits 2 seconds, and READ asks again. An answer that is enrolled with the CIE address set leads to ENROLLED, highlighted. A band says there is no timer: a wait ends when the zone is next heard of; a read or write unanswered for 10 seconds goes back to INIT; and an Enroll Request is answered at once, so the Enroll Response is no longer due.](../images/zcl-zone.png)

## Rules

- String text reads as deCONZ v2 does, even where the specification differs. The test fixtures hold deCONZ v2's answers, so a "fix" toward the specification changes what DDF scripts see.
- Writing differs from deCONZ v2 on purpose. A number its type can't hold is refused, where deCONZ v2 cuts it to fit.
- An attribute read one at a time points into the caller's frame, so the frame must outlive it.
- A new parser reads through a bounded stream and gets a fuzz target, because every octet a device sends is untrusted.

## Testing

```sh
cd build
ctest -R zcl_codec
```

This runs the codec's unit test, and its fuzz target on fixed inputs. The cluster library tests take the files in `test/fixtures/zcl` as arguments, so run them through ctest. Those files are deCONZ v2's answers to the same octets; `test/fixtures/zcl/README.md` says how they were made.

## Related docs

- [Architecture](../architecture.md): where zcl sits among the modules.
- [device](device.md): the module that sends and reads every frame.
- [zdp](zdp.md): the device profile's frames.
- [Zigbee frames, in and out](../flows/zigbee.md): a frame's way through p4 in both directions.
- [Interview parity](../internal/interview-parity.md), [binding parity](../internal/binding-parity.md), [read parity](../internal/read-parity.md), [state change parity](../internal/state-change-parity.md), [keep parity](../internal/keep-parity.md): how the frames are meant to match deCONZ v2.
- The headers: `zcl_codec.h` and `zcl_spec.h` in `src/zcl`.
