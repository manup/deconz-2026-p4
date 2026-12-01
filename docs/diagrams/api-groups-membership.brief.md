# api-groups-membership

Question:  How does a group's list of lights get onto the lights, and stay there?
Point:     The success comes at once; each light is then sent Add Group, one command at a time,
           250 ms apart, each waited for 10 s and tried three times. Every 30 minutes a light
           heard in the last 5 is asked what groups it holds, and a group it lost is added again.
Boxes:     two lights' lanes; their commands at moments not to scale
Arrows:    none; the lanes run in time
Highlight: given up, the one end that changes nothing
Left out:  Remove Group, a light not reachable, a group learnt from a light, the refused answers,
           the All group
