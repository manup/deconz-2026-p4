# sending

Question:  Where does a request wait on its way out, and where can it end?
Point:     Every sender hands its request to the one send on the core thread; on the network
           thread it waits in the request table, queued until the stack takes it and sent until
           the stack reports how it went, and it leaves the table exactly once, as one confirm.
Boxes:     the device layer's send; the core actor; the zigbee actor; the request table's two states,
           queued and sent; phoscon_zbstack; the RCP; on the way back, the device layer again
Arrows:    out along the top row to the RCP; down from each place a request can end into one
           confirm line, back to the device layer
Highlight: the request table
Left out:  the table's size and deadline, retry and busy rules, tags' layout, message names,
           what each sender checks before it sends
