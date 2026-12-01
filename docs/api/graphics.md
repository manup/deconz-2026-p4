# /graphics

## Overview

A graphic is a picture that moves with the devices' state: a floor plan, a door that opens with its contact, a lamp that shows its light's colour when it is on. Each is a file of p4's own format ([its specification](../formats/graphics.md)), made by the graphic files' tool, `tools/grph`; the gateway keeps them, checks each as it comes, and serves them to the web app and any other client. It never draws one and never reads what one shows.

These calls are new, a draft open for comment ([coverage](../rest-api.md)). A file is named `<kind>/<name>`, such as `light/bulb-e27` or `plan/ground`: two parts of lower-case letters, digits and `-`, 64 octets at most.

![A tree of two paths rooted at /api/<apikey>/graphics, both new. GET on /graphics returns every file by its name. On /graphics/<kind>/<name>, GET returns the file, PUT uploads it and DELETE removes the upload.](../images/api-graphics-paths.png)

The files that come with the program are its library.

![Three names side by side, each with an uploads row over a library row and what a DELETE gives under them. light/bulb-e27 has no upload, so GET serves the shipped file, and DELETE answers 403: it stays. plan/upstairs has only an upload, which GET serves; DELETE removes it, with a deleted event, and the name then answers 404. plan/ground has both: GET serves the upload, the shipped file hidden behind it; DELETE removes the upload, with a changed event, and the shipped file is served again.](../images/api-graphics-lookup.png)

## Calls

### Get every file

`GET /api/<apikey>/graphics`

Every file by its name, in their names' order.

```json
{"light/bulb-e27": {"hash": "2c0f…", "shipped": true, "size": 2058, "uploaded": false},
 "plan/ground": {"hash": "91ab…", "shipped": true, "size": 3078, "uploaded": true}}
```

| Field | Meaning |
| --- | --- |
| `hash` | The served file's SHA-1, 40 hex digits. |
| `shipped` | It comes with the program. |
| `size` | The served file's octets. |
| `uploaded` | An upload of it is served, in place of the shipped one if there is one. |

### Get a file

`GET /api/<apikey>/graphics/<kind>/<name>`

The file, `application/octet-stream`, its `ETag` its SHA-1 in quotes. A request whose `If-None-Match` names that tag is answered 304, with no body.

| Status | Error | When |
| --- | --- | --- |
| 404 | 3 | No file of that name. |

### Upload a file

`PUT /api/<apikey>/graphics/<kind>/<name>`

The file is the body, with its `Content-Length`.

![A sequence across the client, http, graphics and the event stream. The client sends the head of PUT /graphics/plan/ground, 3078 octets with Expect: 100-continue. http hands the head alone to graphics, which checks its name, its length and the room left, and lets it be taken into a part file of its own; http answers 100 Continue as asked, the client sends the body, and http writes it to the part file. graphics reads the part file back and checks it, moves it into place over any upload of its name, sends changed, or added for a new name, to the sockets that asked, and answers success with its hash and size; the client gets 200, and the file is served from then on. Refused at the head, the client gets its status and the rest of the body is drained for 2 seconds at most; refused at the check, it gets its status.](../images/api-graphics-upload.png)

A client that sends `Expect: 100-continue` waits for the `100 Continue`; nothing of a refused body is kept.

```http
PUT /api/<apikey>/graphics/plan/ground HTTP/1.1
Host: gateway:8080
Content-Type: application/octet-stream
Content-Length: 3078
Expect: 100-continue
```

```json
[{"success": {"/graphics/plan/ground": {"hash": "91ab…", "size": 3078}}}]
```

| Status | Error | When |
| --- | --- | --- |
| 400 | 7 | The name isn't of the form, there is no body, or the file's check refuses it, the description saying why. |
| 403 | 1 | The API key isn't known: nothing is read. |
| 413 | 7 | The body is longer than 1 MiB. |
| 507 | 11 | The uploads would come past 32 MiB together, or 256 files. |
| 503 | | Two uploads are under way already. |

A refusal closes the connection, as its body is never kept: the gateway reads on for two seconds at most, so that the client sees the status rather than a reset.

The check is the file's structure, as the gateway reads it back: a RIFF of form `GRPH` of its own length, every chunk inside it, its version known, no chunk twice, every chunk of records its count of records long. What the records refer to is the tool's to check before it uploads.

### Delete a file

`DELETE /api/<apikey>/graphics/<kind>/<name>`

The upload removed; a shipped file of its name is served again.

```json
[{"success": "/graphics/plan/ground deleted."}]
```

| Status | Error | When |
| --- | --- | --- |
| 403 | 8 | Only the shipped file is there: it stays. |
| 404 | 3 | No file of that name. |

## Events

A socket on the event stream that sends `{"graphics": true}` gets an event each time a file is uploaded or deleted; `{"graphics": false}` stops them. A client that doesn't ask never gets one.

```json
{"e": "changed", "hash": "91ab…", "id": "plan/ground", "r": "graphics", "t": "event"}
```

`e` is `added` for a name not there before, `changed` for one served anew, a shipped file shown again among them, and `deleted`, with no `hash`, for one gone.

## Related docs

- [REST API coverage](../rest-api.md): every resource and how far it is served.
