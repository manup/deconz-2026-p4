# discovery-timeline

Question:  When does the discovery actor tell anything, and how often?
Point:     Nothing is told before the bridge id is known: the identity is asked each second, a search
           goes unanswered. The answer that brings the bridge id sends three NOTIFYs at once; then
           the identity is asked every 20 s, each answer three NOTIFYs more. A search is answered
           once per target it names. The socket is bound and joined to the group each second until
           both take.
Boxes:     four lanes over time: the socket, the identity, NOTIFY, M-SEARCH; a time axis, real for
           five seconds, then a gap and 23, 33, 43 s
Arrows:    none: marks on the lanes, tried and failed, took, no bridge id, an event
Highlight: the identity's answer that brings the bridge id
Motion:    a playhead at the real pace for the first five seconds (the asks and joins a second
           apart, DISCOVERY_ACTOR_ASK_MS and DISCOVERY_ACTOR_RETRY_MS), then through the gap to the
           20 s asks (DISCOVERY_ACTOR_NOTIFY_MS), not to scale; each mark lit as it passes. 12 s
Left out:  the address told, the log lines, a NOTIFY's text, the uuid, --upnp=0
