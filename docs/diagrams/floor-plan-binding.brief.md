# floor-plan-binding

Question:  How does a picture on the plan come to follow one of the user's devices?
Point:     The plan file names no device. A resource link names an instance of the plan by its id,
           then the device by its /devices address; one device may be followed by several instances.
Boxes:     four of the plan's instances (an inner door, a light, the front door, the door's contact
           mark, each with its id); one resource link per bound instance, its first entry the
           instance's address and then the device; the user's light and contact sensor by their
           /devices addresses
Arrows:    from each link to its instance and to its device
Highlight: the resource links
Left out:  the web app that reads the links, the link's other keys (name, classid), the items each
           input follows, the device's lights and sensors
