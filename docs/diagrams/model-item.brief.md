# model-item

Question:  What happens to a value set on an item, whoever sets it?
Point:     A DDF script, a REST request and a kept row all pass the same rules of the item's type:
           refused, set to the same value, or changed; set and changed are told to the core actor,
           a kept row's not.
Boxes:     the three setters; model_item; the three answers and what each becomes
Arrows:    each setter into model_item; model_item to its answer
Highlight: model_item, the one gate
Motion:    one loop of 12 s, not to scale: a script's state/on that changes it, a request's that sets
           it again, a kept bri that is refused, 3.8 s each
Left out:  the time items' formats, the stamps, keep.except, the text form's rules
