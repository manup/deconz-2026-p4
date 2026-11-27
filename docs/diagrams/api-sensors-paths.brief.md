# paths

Question:  Which paths does /sensors have, and what can I do on each?
Point:     Three paths, all legacy deCONZ's: read every sensor, read or rename one by its id or
           its uniqueid, and change its settings.
Boxes:     one box per path, as a tree under /api/<apikey>/sensors: <id>, its config
Arrows:    none; tree lines from a path to the path under it; each path's method beside it
Highlight: none: every path is legacy deCONZ's
Left out:  legacy's paths not served yet, the config and state keys, HEAD, status codes
