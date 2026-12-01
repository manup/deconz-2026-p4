# rest-changes

Question:  When does a light's change become an event on deCONZ v2's stream, and how many?
Point:     Each item a core message changes marks its light's or sensor's part. Once the message is
           done, the REST actor's own message tells each part marked as one event, a light's
           groups' state with it; an event whose text hashes as the last one told of that part is
           left out.
Boxes:     three items in one core message; the mark; the light's and its group's events; the
           question as last told; queued, left out
Arrows:    the items into one mark; REST_M_CHANGES to the events; both through the question to
           queued or left out
Highlight: the one mark many items make
Motion:    one loop of 14 s, the order alone: light 3 reports on, bri and ct, one mark, two events
           queued; then light 4 turns on, its group's event the same as last told, left out
Left out:  config and attr parts, sensors' lastupdated on every set, added and deleted events (at
           once), the alarm system's events, the queue's limit
