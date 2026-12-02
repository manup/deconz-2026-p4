# REST API coverage

## Overview

This page lists deCONZ v2's REST API calls and says, for each one, whether deCONZ p4 serves it.

![Eighteen blocks in two groups. Eleven amber blocks on top are partly served: /api, where an API key can be made; /config, which opens joining and unlocks the gateway; /devices, which lists devices, reads one and deletes one; /lights, whose lights can be read, renamed, switched, dimmed and given a colour; /sensors, whose sensors can be read, set, made and deleted; /groups, whose groups can be read, made, changed, deleted and switched; /schedules, whose schedules can be read, made, changed and deleted, and run their commands; /rules, whose rules can be read, made, changed and deleted, and run their actions; /resourcelinks, whose links can be read, made, changed and deleted; /alarmsystems, whose one alarm system can be read, configured, armed and given devices; and the event stream, which tells lights', sensors', groups' and the alarm system's changes. Under them, seven dashed blocks are not served yet: every other deCONZ v2 resource.](images/rest-api-coverage.png)

A client can make an API key, open the network for joining, read devices, read, rename and switch lights, read, set, make and delete sensors, read, make, change, delete and switch groups, keep schedules, rules and resource links, run the alarm system, and follow lights', sensors', groups' and the alarm system's changes on the event stream. Nothing else from deCONZ v2 works yet. p4 also has a few new draft calls under `/devices`, listed at the end.

Paths below start with `/api/<apikey>` unless they are written out in full. PUT also means PATCH where deCONZ v2 takes both.

A call with an API key p4 doesn't know answers 403, error 1, except `GET /config`, which answers the short configuration. A call p4 doesn't serve answers 404, with error 3 for a GET and error 4 for any other method. Every request meets the same questions in order, and the first no answers it:

![A column of five questions a request meets in order, each with the answer to a no on its right. Is the path under /api? If not, the answer is 404 with error 3, unless the web app has a file of that path. Is there an API key in it? If not, only POST /api is answered, with an API key for a client on this host or while the gateway is unlocked. Is the API key known? If not, GET of /config answers with the short configuration, and anything else gets 403 with error 1. Is a resource named? If not, GET /api/<apikey> gives everything at once. Is it one p4 serves? If not, the answer is 404, error 3 for a GET and 4 for any other method. A request past all five reaches the call of its resource, which is highlighted. That call also answers 404 for a path or a method it doesn't have.](images/rest-api-route.png)

## API keys: /api

| Call | What it does | p4 |
| --- | --- | --- |
| `POST /api` | Make an API key | partly: from the gateway itself, addressed as `localhost` or `127.0.0.1`, or from any host while `PUT /config`'s `unlock` holds |
| `GET /api/challenge` | Get a challenge to make an API key with | not served: 403, error 1 |
| `GET /api/<apikey>` | Read everything at once | served: `alarmsystems`, `config`, `groups`, `lights`, `resourcelinks`, `rules`, `schedules` and `sensors` |

## /config

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /config` | Read the configuration | partly: the keys a client needs, `bridgeid`, `devicename`, `fwversion`, `websocketport`, the network's channel and PAN among them |
| `GET /api/config`, `GET /api/<anything>/config` | Read the short configuration, without an API key | served, but `mac` |
| `PUT /config` | Change the configuration | partly: only `permitjoin`, 0 to 254 seconds, and `unlock`, 0 to 600 |
| `DELETE /config/whitelist/<apikey>` | Delete an API key | not served |
| `PUT /config/password` | Change the password | not served |
| `DELETE /api/config/password` | Reset the password | not served: 403, error 1 |
| `GET /config/zigbee`, `PUT /config/zigbee/<id>` | Read the saved Zigbee networks, switch to one | not served |
| `POST /config/update`, `POST /config/updatefirmware` | Update the software or the radio's firmware | not served |
| `POST /config/restart`, `/restartapp`, `/shutdown` | Restart or shut down | not served |
| `POST /config/export`, `/import`, `/reset` | Back up, restore, reset | not served |
| `GET` and `PUT /config/wifi`, `PUT /config/wifi/restore`, `/updated`, `/scanresult`, `POST /config/wifiscan` | Wi-Fi on the gateway image | not served |
| `PUT /config/homebridge/reset`, `/updated` | Homebridge on the gateway image | not served |

## /lights

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /lights`, `GET /lights/<id>` | Read lights | served; its `etag` is p4's own |
| `POST /lights`, `GET /lights/new` | Search for new lights | not served |
| `PUT /lights/<id>/state` | Switch, dim, change colour, move a covering, sound a siren | partly: `gradient`, `music_sync`, a fan's or a covering's `speed` and a light's `ontime` answer error 6; Philips' and Müller's effects and a covering's `lift_inc` steps answer error 7. A covering is sent the lift as asked, so one that counts its lift the other way round moves to the wrong position, and one without the Window Covering cluster, such as Aqara's curtain motors, isn't moved at all |
| `PUT /lights/<id>` | Rename | served: `name`; deCONZ v2's `powerup` and a Tuya covering's `reverse` and `calibration` not |
| `PUT /lights/<id>/config` | Configure | served, each key an item of the light's DDF |
| `DELETE /lights/<id>`, `/groups`, `/scenes` | Delete a light, or take it out of all its groups or scenes | not served |
| `GET /lights/<id>/data` | Read stored values | not served |

## /groups

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /groups`, `GET /groups/<id>` | Read groups | served, `etag` p4's own |
| `POST /groups`, `PUT /groups/<id>`, `DELETE /groups/<id>` | Make, change, delete a group | served |
| `PUT /groups/<id>/action` | Switch a group | served; not `/groups/0` |
| `GET` and `POST /groups/<id>/scenes`, `GET`, `PUT` and `DELETE /groups/<id>/scenes/<sid>` | Read, make, change, delete scenes | served |
| `PUT /groups/<id>/scenes/<sid>/store`, `/recall` | Store or recall a scene | served, `next` and `prev` too |
| `PUT /groups/<id>/scenes/<sid>/lights/<lid>/state` | Change a light's state in a scene | not served |

## /scenes

| Call | What it does | p4 |
| --- | --- | --- |
| any call on `/scenes` | deCONZ v2 answers `{}`; scenes are under `/groups` | not served |

## /sensors

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /sensors`, `GET /sensors/<id>` | Read sensors | served; `etag` is p4's own |
| `POST /sensors` with an empty body, `GET /sensors/new` | Search for new sensors | served: joining opens for 60 s |
| `POST /sensors` with a body | Make a virtual sensor | served: the 18 CLIP types |
| `PUT /sensors/<id>`, `/config` | Rename, configure | served: `name` and `config`; a key its DDF writes, and a door lock's `lock`, go to the device; one the device reports is not modifiable |
| `PUT /sensors/<id>/state` | Set state | served: a switch's `buttonevent`, a virtual sensor's state |
| `DELETE /sensors/<id>` | Delete a sensor | served; with `reset` its whole device |
| `POST` and `DELETE /sensors/<id>/config/schedule/<Wbbb>` | Change a thermostat's schedule | not served |
| `GET /sensors/<id>/data` | Read stored values | not served |

## /schedules, /rules, /resourcelinks

| Call | What it does | p4 |
| --- | --- | --- |
| `GET` and `POST /schedules`, `GET`, `PUT` and `DELETE /schedules/<id>` | Read, make, change, delete schedules | served; a schedule's command to any resource p4 serves |
| `GET` and `POST /rules`, `GET`, `PUT` and `DELETE /rules/<id>` | Read, make, change, delete rules | served; every operator; no webhooks yet |
| `GET` and `POST /resourcelinks`, `GET`, `PUT` and `DELETE /resourcelinks/<id>` | Read, make, change, delete resource links | served; at most 100 links of 4096 octets each |

## /touchlink

| Call | What it does | p4 |
| --- | --- | --- |
| `POST /touchlink/scan`, `GET /touchlink/scan` | Start a scan, read what it found | not served |
| `POST /touchlink/<id>/identify`, `/reset` | Make a light blink, reset it | not served |

## /devices

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /devices` | List the devices' uniqueids | served |
| `GET /devices/<uniqueid>` | Read a device and its sub-devices | partly: no `productid` or `ddf_hash` |
| `GET /devices/<uniqueid>/ddf`, `/ddffull` | Read the device's DDF | not served |
| `PUT /devices/<uniqueid>/ddf/reload`, `/ddf/policy` | Reload the DDF, choose how it is picked | not served |
| `GET /devices/<uniqueid>/introspect`, `GET /devices/<uniqueid>/<item>/introspect` | Describe the device or one item | served: the device's `{"introspect": false}`, an item's type and range, a switch's buttons from its DDF |
| `PUT /devices/<uniqueid>/installcode` | Add an install code | not served |

## /alarmsystems

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /alarmsystems`, `GET /alarmsystems/<id>` | Read alarm systems | served: the one system, id 1 |
| `POST /alarmsystems` | Make an alarm system | 501, as in deCONZ v2 |
| `PUT /alarmsystems/<id>`, `/config` | Rename, configure | served; the code hashed by OpenSSL 3 or 4 |
| `PUT` and `DELETE /alarmsystems/<id>/device/<uniqueid>` | Add or remove a device | served; at most 64 devices |
| `PUT /alarmsystems/<id>/disarm`, `/arm_stay`, `/arm_night`, `/arm_away` | Arm or disarm | served |

## /ddf

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /ddf/descriptors` | List the DDFs | not served |
| `GET /ddf/bundles/<hash>`, `POST /ddf/bundles` | Download or upload a DDF bundle | not served |

## Other resources

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /capabilities` | Read how many more lights, sensors and groups fit | not served |
| `GET /info/timezones` | List the time zones | not served |
| `GET /userparameter`, `GET`, `POST`, `PUT` and `DELETE /userparameter/<name>` | Store a client's own values | not served |
| `GET /gateways`, `GET /gateways/<id>`, `PUT /gateways/<id>/state`, `POST` and `DELETE /gateways/<id>/cascadegroup` | Link other gateways; only in deCONZ v2 builds with `USE_GATEWAY_API` | not served |

## WebSocket

| Call | What it does | p4 |
| --- | --- | --- |
| event stream, on `websocketport`, the REST port | Tells the client when lights, sensors, groups or alarm systems change, and when a scene is recalled | partly: lights', sensors', groups' and the alarm system's `changed` events, on any path but `/api/<apikey>/devices/requests`, no API key needed |

## New calls

These calls are new: deCONZ v2 has none of them. They are a draft, open for comment, so their paths and answers may still change.

| Call | What it does | p4 |
| --- | --- | --- |
| `GET /devices/<uniqueid>/subdevices/<subdevice>/commands` | List a sub-device's commands | served |
| `POST /devices/<uniqueid>/subdevices/<subdevice>/commands` | Send commands as one request | served |
| `GET /devices/requests/<id>` | Read an open request | served |
| `DELETE /devices/requests/<id>` | Cancel a request | served |
| `GET /devices/<uniqueid>/neighbors` | Read a router's or the coordinator's neighbour table | served |
| `GET /graphics`, `GET`, `PUT` and `DELETE /graphics/<kind>/<name>` | List, read, upload and delete graphic files | served |
| `{"graphics": true}` on the event stream | Get an event each time a graphic file is uploaded or deleted | served |
| `DELETE /devices/<uniqueid>` | Delete a device: ask it to leave, forget its link key | served |
| `{"aps": true}` on the event stream | Get an event for each APS frame the gateway receives or sends | served |
| WebSocket on `/api/<apikey>/devices/requests` | Get each request's `handled` event | served |

## Related docs

- [/devices](api/devices.md): the device calls, the new ones and their event.
- [/config](api/config.md): opening and closing joining.
- [/sensors](api/sensors.md): reading sensors.
- [/groups](api/groups.md): groups, switching them, and their scenes.
- [/resourcelinks](api/resourcelinks.md): the links clients keep on the gateway.
- [/alarmsystems](api/alarmsystems.md): the alarm system, its code, its devices and keypads.
- [/graphics](api/graphics.md): floor plans and device pictures.
