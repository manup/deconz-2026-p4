# model-group

Question:  What does "auto" in config/group become?
Point:     Each "auto" becomes the group whose uniqueid is the device's mac (or the mac and "-i" from
           the second entry), made at the first id free from 20000 when there is none; found again by
           that uniqueid in every later run, so the device keeps its group ids in p4 and deCONZ v2.
Boxes:     config/group before and after; the groups by id and uniqueid
Arrows:    each entry through its group to the entry kept
Highlight: the two groups made for the device
Motion:    one loop of 11 s, not to scale: entry 0 then entry 1 allocated, 2.8 s each
Left out:  an id named in the list, an id named twice, deleted groups, the DDF's default list
