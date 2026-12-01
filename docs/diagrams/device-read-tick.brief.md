# device-read-tick

Question:  When are a device's items read?
Point:     The device tick goes to one device a second in turn, from 8 s after the network is up;
           a visit holds it until done; a sleeper, an unreachable device or one with nothing due
           spends its tick, and a sleeper is read when it is heard.
Boxes:     a time axis in seconds; the tick's dots and the boot wait; four lanes, two devices with
           their receiver on, a sleeper, an unreachable one; visits as blocks
Arrows:    none; each tick's mark dotted down to the lane it went to
Highlight: on the site, a playhead and the tick under way
Motion:    one loop of 17.6 s at the real pace: DEVICE_READ_BOOT_MS 8 s, DEVICE_READ_TICK_MS 1 s;
           visits of plausible length, well within DEVICE_READ_VISIT_MS
Left out:  the four requests out that hold every visit; which items are due; the visit's own
           states (device-item-read)
