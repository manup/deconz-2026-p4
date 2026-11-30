# paths

Question:  Which paths does /devices have, what can I do on each, and which are new?
Point:     Four paths are deCONZ v2's (the list, a device and its two introspects); the commands
           of a sub-device, a device's neighbours and place, the open requests and their WebSocket
           are new.
Boxes:     one box per path, as a tree under /api/<apikey>/devices: <uniqueid>, its introspect,
           <item>/introspect, subdevices/<subdevice>/commands, neighbors, position, requests,
           requests/<id>
Arrows:    none; tree lines from a path to the paths under it; each path's methods beside it
Highlight: the five new paths
Left out:  /api itself and POST /api, other resources, HEAD and OPTIONS, status codes
