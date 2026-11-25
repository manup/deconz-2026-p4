# tables

Question:  How are a device's resources and items laid out, and what happens when they go?
Point:     Each device owns one contiguous run of resources and one of items, in pools shared by
           every device; the device layer keeps its own state in arrays beside them, at the same
           index. When a device's resources are released, every later run moves down, in both.
Boxes:     the device slots (by IEEE, not packed); the resource pool; the item pool; the device
           layer's arrays beside the two pools
Arrows:    a device slot to the start of its runs; the later runs moving down over the released one
Highlight: the released runs, and the move of what follows them
Left out:  table sizes, item fields, the item definitions table, the groups, function names
