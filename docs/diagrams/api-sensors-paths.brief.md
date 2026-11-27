# paths

Question:  Which paths does /sensors have, and what can I do on each?
Point:     The paths are legacy deCONZ's: read every sensor, read or rename one by its id or its
           uniqueid, change its settings and a switch's state, and search for new sensors.
Boxes:     one box per path, as a tree under /api/<apikey>/sensors: <id>, its config and state, new
Arrows:    none; tree lines from a path to the path under it; each path's method beside it
Highlight: none: every path is legacy deCONZ's
Left out:  legacy's paths not served yet, the config and state keys, HEAD, status codes
