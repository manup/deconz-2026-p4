# js-tree

Question:  How does a run work out a script's value?
Point:     A run walks the tree depth first, each node's value from its children's, the target of
           an assignment before its value; host objects are asked at the moment the run reaches
           them, and the last statement's value is the result.
Boxes:     the twelve JsNode of Item.val = Math.round(Attr.val / 10), each with its kind, text and
           value, numbered in the order reached
Arrows:    none; the tree's edges
Highlight: the two calls into the device layer; on the site the nodes lit in order
Motion:    one loop of 15.2 s, not to scale: a node every 1.1 s
Left out:  the step count, hoisting, how a reference is put
