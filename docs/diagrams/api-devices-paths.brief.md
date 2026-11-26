# paths

Question:  Which paths does /devices have, what can I do on each, and which are new?
Point:     Two paths are legacy deCONZ's (the list and a device); the commands of a sub-device,
           a device's neighbours, the open requests and their WebSocket are new.
Boxes:     one box per path, as a tree under /api/<apikey>/devices: <uniqueid>, its
           subdevices/<subdevice>/commands, its neighbors, requests, requests/<id>
Arrows:    none; tree lines from a path to the paths under it; each path's methods beside it
Highlight: the four new paths
Left out:  /api itself and POST /api, other resources, HEAD and OPTIONS, status codes
