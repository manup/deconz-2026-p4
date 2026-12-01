# config

Question:  When has a sensor taken a setting I changed?
Point:     The answer comes at once either way. A setting the device keeps is written when the
           sleeping sensor is next heard, read back, and its config event says the device has
           it; one the gateway keeps changes at once and its event follows the answer.
Boxes:     the client, the gateway, a sleeping motion sensor
Arrows:    PUT delay, its success; the wait; a report, Write Attributes, its response, Read
           Attributes, its answer, the config event; PUT offset, its success, its event
Highlight: the two config events: where the client learns it is done
Motion:    each message in turn, 1.1 s apart; not to scale: the sleep lasts as long as the
           sensor sleeps, the write goes within DEVICE_AWAKE_MS, 8 s, of it being heard, the
           read after STATE_CHANGE_STATE_MS, 5 s, without a report
Left out:  a refused write, a value the sensor reports by itself, the request's id (a config
           write has none a client sees)
