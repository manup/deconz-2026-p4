# rule-run

Question:  What happens between a switch's press and a rule's actions?
Point:     A press tells the rules two events, its item's and state/lastupdated; a rule with a dx is
           triggered by the dx's item alone, its other conditions only read; when every condition
           holds it is pending, and its actions run in order at the core's next turn, through
           api_write.
Boxes:     the two events; the rule's two conditions; pending; its two actions
Arrows:    the buttonevent's, not a trigger; the lastupdated's, the trigger; every condition holds,
           pending; Rules_Turn to the actions
Highlight: pending, between the event and the actions
Motion:    one loop of 13 s, not to scale: the two events, the conditions read, pending, each action
Left out:  ddx and the time conditions, periodic, a disabled rule, a webhook, the rule's save
