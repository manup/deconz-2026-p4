# api-groups-action

Question:  What happens between a group's switch and its state saying the lights did it?
Point:     The switch is one message to the group's address, which every light in it hears; the
           answer comes at once. Once the transition has passed, each light is read back, one at
           a time, and the group's changed event tells any_on and all_on as they change.
Boxes:     client, gateway, light 5, light 6 as lifelines
Arrows:    PUT and its success; one groupcast through both lights; the wait; each read and its
           answer; the two changed events
Highlight: the groupcast: one message for the whole group
Left out:  the lights' own reports, which may come before the read; errors; scenes; the All group
