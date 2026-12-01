# js-hosts

Question:  Which host objects does a run have, and what is its result taken as?
Point:     The device layer gives each run the host objects of what it runs for, R always; a name
           a run lacks is a ReferenceError; the result means something different for each.
Boxes:     a table: six kinds of run, five globals, the result
Arrows:    none
Highlight: none
Left out:  SrcEp and ClusterId, the built-ins one by one, the callbacks' error codes
