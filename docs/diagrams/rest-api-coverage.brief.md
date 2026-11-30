# coverage

Question:  Which of deCONZ v2's resources can a client use on this server today?
Point:     Nine are partly there, keys, /config, /devices, /lights, /sensors, /groups, /schedules,
           /rules and /resourcelinks, and the event stream with lights', sensors' and groups' changes.
           Every other resource is not served yet.
Boxes:     one block per deCONZ v2 resource under /api/<apikey>, and the event stream; the nine
           partly served ones with what of them works, in plain words, three to a row
Arrows:    none
Highlight: the nine partly served resources
Left out:  single calls, error numbers, the new calls under /devices, deCONZ v2-only build options
