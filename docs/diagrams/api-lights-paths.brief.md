# paths

Question:  Which paths does /lights have, and what can I do on each?
Point:     Four paths, all deCONZ v2's: read every light, read or rename one by its id,
           set its state, and set its config.
Boxes:     one box per path, as a tree under /api/<apikey>/lights: <id>, its state, its config
Arrows:    none; tree lines from a path to the paths under it; each path's methods beside it
Highlight: none: every path is deCONZ v2's
Left out:  deCONZ v2's paths not served yet, the state keys, HEAD, status codes
