# paths

Question:  Which paths does /alarmsystems have, and what can I do on each?
Point:     The paths are deCONZ v2's: read the system, rename it, set its code and delays, arm or
           disarm it by its code, and add or remove its devices.
Boxes:     one box per path, as a tree under /api/<apikey>/alarmsystems: <id>, then its config,
           its four ops in two rows, and a device by its uniqueid
Arrows:    none; tree lines from a path to the path under it; each path's method beside it
Highlight: none: every path is deCONZ v2's
Left out:  the keys of each call, HEAD, status codes, the events
