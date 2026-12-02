# aps-confirm

Question:  What does a confirm, or its absence, do?
Point:     The confirm has two readers: the sender that waits for it decides what to try next,
           and the device keeps a count of failures in a row that marks it unreachable. Only a
           confirm that says failed or timed out counts against the device.
Boxes:     the confirm's five kinds in the middle (delivered, no room or held for a save, failed
           or timed out, not sent, and no confirm by the sender's deadline); the sender's three
           answers on the right (after no room, a REST request tries again at once, the others after a
           short wait); the device's count on the left, and unreachable under it
Arrows:    from each kind to what it does on either side; no line where it does nothing
Highlight: unreachable
Left out:  each sender's attempts and back-off (module doc), the statuses' names, the item read
           counting no room as an attempt (prose)
