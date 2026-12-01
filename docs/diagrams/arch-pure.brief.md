# arch-pure

Question:  What does "the logic stays pure" mean in practice?
Point:     The device layer and the model are driven the same way in the process and in a unit suite:
           calls with a time handed in, and a sink for what they ask; they cannot tell an actor from
           a test.
Boxes:     the core actor, its clock, its messages out; the test, its own time, its own sink; the same
           layers on both sides
Arrows:    the calls and the time in; the sink out
Highlight: the same layers
Left out:  net's own pure core, group, rule and schedule, the fakes the suites use
