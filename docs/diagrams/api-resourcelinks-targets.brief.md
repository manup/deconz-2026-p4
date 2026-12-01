# targets

Question:  What happens to a link when a resource it names is deleted?
Point:     Nothing: its addresses are text, which the gateway never follows, checks or
           changes. The link keeps naming the deleted resource until its client changes it.
Boxes:     the link of the page's example, /lights/1 and /sensors/2, before and after a
           DELETE of /lights/1
Arrows:    each address to what it names
Highlight: the link
Left out:  owner, classid, description, recycle
