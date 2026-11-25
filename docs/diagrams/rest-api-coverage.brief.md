# coverage

Question:  Which of legacy deCONZ's resources can a client use on this server today?
Point:     Three are partly there: keys, /config and /devices. Every other resource, and the
           event stream, is not served yet.
Boxes:     one block per legacy resource under /api/<apikey>, and the event stream; the three
           partly served ones with what of them works, in plain words
Arrows:    none
Highlight: the three partly served resources
Left out:  single calls, error numbers, the new calls under /devices, legacy-only build options
