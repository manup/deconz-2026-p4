# senders

Question:  What starts a send, and where does each sender join the path?
Point:     All eight senders run on the core thread and join the path at apsde's one send,
           Apsde_DataRequest; only one of them is started by a user, through the REST API; the
           others start on their own, from what the network tells and from their deadlines.
Boxes:     the REST client (outside) and rest; the eight senders: the device layer's request,
           interview, binding round, item reads and OTA answer, group, zcl_server and the
           Mgmt_Lqi round; apsde; the network thread as where it goes on
Arrows:    from each start into its sender, from each sender into apsde, from apsde on
Highlight: apsde's one send
Left out:  the steps of each sender, their limits on how many run at once, timeouts, the path past
           the send (drawn in Sending)
