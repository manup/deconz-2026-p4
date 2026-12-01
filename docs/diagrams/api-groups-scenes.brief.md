# api-groups-scenes

Question:  Where is a scene kept, and what is sent to make and to recall it?
Point:     Making a scene copies each reachable light's state for GET and has the lights store
           their own with two groupcasts, an empty Add Scene with the transition time and Store
           Scene; a recall is one groupcast, the lights read back once its transition has passed.
Boxes:     client, gateway, light 5, light 6 as lifelines; two framed calls
Arrows:    POST and its answer, the copy, the two groupcasts; PUT recall, its groupcast, its
           answer, the wait, a read and its answer
Highlight: the groupcasts: one message to the group's address each
Left out:  store, rename, delete and its Remove Scene, next and prev, a scene's light states
