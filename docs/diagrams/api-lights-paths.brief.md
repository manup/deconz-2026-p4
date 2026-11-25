# paths

Question:  Which paths does /lights have, and what can I do on each?
Point:     Three paths, all legacy deCONZ's: read every light, read one by its id, and set
           its state.
Boxes:     one box per path, as a tree under /api/<apikey>/lights: <id>, its state
Arrows:    none; tree lines from a path to the path under it; each path's method beside it
Highlight: none: every path is legacy deCONZ's
Left out:  legacy's paths not served yet, the state keys, HEAD, status codes
