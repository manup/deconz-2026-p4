# coverage

Question:  Which of legacy deCONZ's resources can a client use on this server today?
Point:     Six are partly there, keys, /config, /devices, /lights, /sensors and /groups, and the event
           stream with lights' and sensors' changes. Every other resource is not served yet.
Boxes:     one block per legacy resource under /api/<apikey>, and the event stream; the six
           partly served ones with what of them works, in plain words, three to a row
Arrows:    none
Highlight: the six partly served resources
Left out:  single calls, error numbers, the new calls under /devices, legacy-only build options
