# arch-pure

Question:  What does "the logic stays pure" mean in practice?
Point:     The Core (the model, the device layer and the behaviours) is driven the same way in the
           process and in unit.core: calls with a time set on it, and a sink for what it sends and
           reports; it cannot tell an actor from a test.
Boxes:     the core actor, its clock, its messages out; the test, its own time, its own sink; the same
           Core on both sides
Arrows:    the calls and the time in; the sink out
Highlight: the same Core
Left out:  zigbee's own pure core, group, rule and schedule, the fakes the suites use
