# device-life

Question:  What happens to a device, from the moment p4 first hears of it?
Point:     A device is interviewed, then matched to a DDF, and only a match gives it resources;
           bindings, reads and requests all need those resources, and then run side by side.
Boxes:     interview, match, resources; binding rounds, reads, requests (side by side); zll.db
           (a kept device); no DDF; released
Arrows:    announced or first heard -> interview -> match -> resources -> the three;
           zll.db -> match when kept whole, -> interview when kept in part;
           interview failed: asked again when heard; match without a DDF: nothing more;
           OTA version changed: back to match, resources made again; left: released
Highlight: the match; on the site, a new device's way along the main row, a token from the announcement to the three that run side by side
Motion:    one loop of 10 s, not to scale
Left out:  the interview's steps, how many run at once, timings, the network having to be up,
           a device announcing again, the coordinator having to be known
