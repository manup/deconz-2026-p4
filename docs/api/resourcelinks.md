# /resourcelinks

## Overview

A resource link is a named list of addresses that a client keeps on the gateway, to find its own setup again. The Phoscon App keeps one for each switch it set up, and homebridge-deconz keeps one listing what it shows. The gateway stores a link and never acts on it. When a light that a link lists is deleted, the link still lists it.

The calls answer as deCONZ v2 does ([coverage](../rest-api.md)). These are the paths, each with its methods:

![A tree of the paths rooted at /api/<apikey>/resourcelinks, each with its method beside it. GET on /resourcelinks returns every link by its id, POST on it makes a link. GET on /resourcelinks/<id> returns one link, PUT changes its keys, DELETE deletes it. All paths are deCONZ v2's.](../images/api-resourcelinks-paths.png)

## Calls

### Make a link

`POST /api/<apikey>/resourcelinks`

Makes a link at the lowest id from 1 not given since the gateway started. A deleted link's id is not given again until the gateway restarts, as these five calls show:

![Five calls down the left, each with the ids 1 to 5 after it, and the ids each call touched highlighted. POST of three links gives ids 1, 2 and 3. DELETE of link 2 keeps its id from being given again in this run. The next POST gets id 4, not 2. After the gateway restarts, zll.db holds 1, 3 and 4, and 2 is free again. The next POST gets id 2.](../images/api-resourcelinks-ids.png)

**Parameters**

| Name | Type | Meaning |
| --- | --- | --- |
| `name` | string | Required. |
| `classid` | number | Required. The client's own kind of link. |
| `links` | list | Required. The addresses, such as `"/lights/1"`, as the client writes them. The gateway checks none of them. |
| `description` | string | `""` when not given. |
| `recycle` | bool | `false` when not given. |
| `type` | string | Taken but not kept: a link's type is always `"Link"`. |

A link's JSON, as the gateway writes it with its owner and type, may be up to 4096 octets: room for about 300 addresses.

**Example**

```http
POST /api/<apikey>/resourcelinks HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 109

{"name": "homebridge-deconz", "description": "migration", "classid": 1, "links": ["/lights/1", "/sensors/2"]}
```

```json
[{"success": {"id": "1"}}]
```

**Errors**

Every missing key is listed, in the order `name`, `classid`, `links`, and nothing else is checked. Otherwise every key that is wrong is listed, in the order of the keys' names.

| Status | Error | When |
| --- | --- | --- |
| 400 | 2, `body contains invalid JSON` | The body isn't JSON, has more than 24 keys, or a key name longer than 31 octets. A body that is JSON but no object counts as one without keys. |
| 400 | 5, `invalid/missing parameters in body` | `name`, `classid` or `links` is missing; the address is `/resourcelinks/<key>`. |
| 400 | 6, `parameter, <key>, not available` | A key not in the table above. |
| 400 | 7, `invalid value, <value>, for parameter, <key>` | A key of the wrong type, such as a `name` of `5`. `<value>` is empty for a list, an object or `null`, and at most 47 octets of what was sent. |
| 400 | 7, `resource link too long` | The link would be longer than 4096 octets. |
| 400 | 11, `too many items in list` | The gateway holds as many links as it keeps, 100 unless it was built for another count, or has no room left for their text, which links near the longest fill after about 30. |

### Get every link

`GET /api/<apikey>/resourcelinks`

Every link by its id. `{}` when there are none.

**Example**

```http
GET /api/<apikey>/resourcelinks HTTP/1.1
Host: localhost:8080
```

```json
{"1": {"classid": 1, "description": "migration", "links": ["/lights/1", "/sensors/2"], "name": "homebridge-deconz",
       "owner": "<apikey>", "recycle": false, "type": "Link"},
 "3": {"classid": 2020, "description": "", "links": ["/groups/1"], "name": "pir", "owner": "<apikey>",
       "recycle": false, "type": "Link"}}
```

**Fields**

| Field | Type | Meaning |
| --- | --- | --- |
| `owner` | string | The API key that made the link. Every API key reads it, as in deCONZ v2. |
| `type` | string | Always `"Link"`. |

The other fields are the ones the link was made or last changed with. A `classid` is written as a number without a needless fraction: `3001.0` comes back as `3001`.

### Get a link

`GET /api/<apikey>/resourcelinks/<id>`

One link, as in the list.

**Example**

```http
GET /api/<apikey>/resourcelinks/1 HTTP/1.1
Host: localhost:8080
```

```json
{"classid": 1, "description": "migration", "links": ["/lights/1", "/sensors/2"], "name": "homebridge-deconz",
 "owner": "<apikey>", "recycle": false, "type": "Link"}
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /resourcelinks/<id>, not available` | No link has the id. |

### Change a link

`PUT /api/<apikey>/resourcelinks/<id>`

Sets the keys given and leaves the others as they are. The answer has a success for each key, in the order of their names, with the value as the link now holds it. A body without keys answers `[]`.

**Parameters**

`name`, `classid`, `links`, `description` and `recycle`, as for making a link. `type` gives error 6.

**Example**

```http
PUT /api/<apikey>/resourcelinks/1 HTTP/1.1
Host: localhost:8080
Content-Type: application/json
Content-Length: 24

{"links": ["/lights/1"]}
```

```json
[{"success": {"/resourcelinks/1/links": ["/lights/1"]}}]
```

**Errors**

As for making a link, but the address of error 7 `resource link too long` and of error 11 is `/resourcelinks/<id>`: a change that makes the link too long, or that needs more room than is left, is refused and the link stays as it was. And:

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /resourcelinks/<id>, not available` | No link has the id. The body isn't read. |

### Delete a link

`DELETE /api/<apikey>/resourcelinks/<id>`

**Example**

```http
DELETE /api/<apikey>/resourcelinks/1 HTTP/1.1
Host: localhost:8080
```

```json
[{"success": "/resourcelinks/1 deleted."}]
```

**Errors**

| Status | Error | When |
| --- | --- | --- |
| 404 | 3, `resource, /resourcelinks/<id>, not available` | No link has the id. |

## Errors

Errors come as a list, one entry for each:

```json
[{"error": {"address": "/resourcelinks/classid", "description": "invalid/missing parameters in body", "type": 5}}]
```

`address` is the path or the key the error is about. `type` is deCONZ v2's error number.

Besides a call's own errors:

| Status | Error | When |
| --- | --- | --- |
| 403 | 1, `unauthorized user` | The API key isn't known. |
| 404 | 4, `method, <method>, not available for resource, <path>` | A method a path doesn't take, such as `DELETE /resourcelinks`. |
| 503 | no body, `Retry-After: 1` | The gateway has no room for the answer right now. Ask again after a second. |

## Related docs

- [REST API coverage](../rest-api.md): every resource and what p4 serves of it.
- [rest](../modules/rest.md): how the server answers these calls.
