# coverage

Question:  Which of deCONZ v2's resources can a client use on this server today?
Point:     Ten are partly there, keys, /config, /devices, /lights, /sensors, /groups, /schedules,
           /rules, /resourcelinks and /alarmsystems, and the event stream with lights', sensors',
           groups' and the alarm system's changes. Every other resource is not served yet.
Boxes:     one block per deCONZ v2 resource under /api/<apikey>, and the event stream; the ten
           partly served ones with what of them works, in plain words, three to a row
Arrows:    none
Highlight: the ten partly served resources
Left out:  single calls, error numbers, the new calls under /devices, deCONZ v2-only build options
