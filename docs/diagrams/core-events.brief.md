# core-events

Question:  When an item changes, who hears of it?
Point:     The model only reports, through its one sink; the core actor tells the REST actor's
           watch, the rules, the alarm, the saving and the log, in that order, on the core thread.
Boxes:     the device layer, the model, the core actor; the five parts told
Arrows:    the device layer sets the item; the model's event to the core actor; the core actor's
           calls, numbered in order
Highlight: the core actor, the one place an event fans out
Motion:    one loop of 10 s, not to scale: the event from the device layer through the sink to each
           part in turn
Left out:  device events (interviewed, announced), a light's groups told the rules, the DDF
           compile lines, virtual sensors
