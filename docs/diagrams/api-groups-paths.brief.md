# paths

Question:  Which paths does /groups have, and what can I do on each?
Point:     The paths are legacy deCONZ's: read and make groups, read, change or delete one,
           switch its lights at once, and read, make, store, recall and delete its scenes.
Boxes:     one box per path, as a tree under /api/<apikey>/groups: <id>, its action, its scenes,
           a scene by its id, its store and recall
Arrows:    none; tree lines from a path to the path under it; each path's method beside it
Highlight: none: every path is legacy deCONZ's
Left out:  legacy's paths not served yet (a light's state in a scene), the body's keys, HEAD,
           status codes
