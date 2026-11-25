# coverage

Question:  Which of legacy deCONZ's resources can a client use on this server today?
Point:     Four are partly there, keys, /config, /devices and /lights, and the event stream with
           lights' changes. Every other resource is not served yet.
Boxes:     one block per legacy resource under /api/<apikey>, and the event stream; the four
           partly served ones with what of them works, in plain words
Arrows:    none
Highlight: the four partly served resources
Left out:  single calls, error numbers, the new calls under /devices, legacy-only build options
