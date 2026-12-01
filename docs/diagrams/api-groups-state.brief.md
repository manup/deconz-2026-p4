# api-groups-state

Question:  When are a group's any_on and all_on true?
Point:     Both count only the group's reachable lights: any_on when one of them is on, all_on
           when every one is; a group with none reachable has both false.
Boxes:     four groups of three lights: one on, all on, one not reachable, none reachable
Arrows:    none
Highlight: none; the values under each group
Left out:  the event, the All group, a light without state/on, groups of one
