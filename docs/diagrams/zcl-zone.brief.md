# zcl-zone

Question:  How does zcl_server enrol an IAS zone with the coordinator?
Point:     It reads the zone's state and CIE address, writes the coordinator's address when it is
           unset, and sends an Enroll Response five seconds after a read that finds it not
           enrolled, reading again two seconds later, until the zone says it is enrolled. It has
           no timer of its own: a wait ends when the zone is next heard of.
Boxes:     the nine states of ZclServerZoneState; a band for what every state shares
Arrows:    each change, labelled with what moves it
Highlight: ENROLLED; on the site, the state the zone is in, played through a new motion sensor
Motion:    one loop of 24 s; the 5 s delay (ZCL_SERVER_ZONE_DELAY_MS) and the 2 s pause
           (ZCL_SERVER_ZONE_AGAIN_MS) run at their length, as if the sensor were heard just as
           each ran out; the frames between them are quicker than drawn
Left out:  the 10 s timeout's edges (in the band), an Enroll Request's answer (in the band), the
           Status Change Notification, the ACE keypad
