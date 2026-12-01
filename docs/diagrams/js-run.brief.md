# js-run

Question:  What happens during one run of a parse script?
Point:     Built-ins are answered inside the module, but every Item or Attr access is a call into
           the device layer at that moment; the result and the error live in scratch, which the
           caller rewinds once it has read them.
Boxes:     three lifelines: the device layer (the caller and the host), js_run, js_native
Arrows:    for `Item.val = Math.round(Attr.val / 10)`: Js_Run in; Attr.val out to attrGet and its
           value back; Math.round answered by js_native; Item.val = out to itemSet, which may
           refuse; the result back to the caller, which reads it and rewinds scratch
Highlight: the two host callbacks
Motion:    each message lit in turn by Replay, 1.1 s apart, in a loop of 16 s
Left out:  hoisting, the division, steps and depth counting, the other kinds of run
