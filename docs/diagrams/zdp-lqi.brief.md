# zdp-lqi

Question:  How is a router's whole neighbour table read when one answer holds only a few records?
Point:     Each Mgmt_Lqi_rsp carries the table's size, its start index and at most three records;
           the next request starts where the last answer ended, until the table's end.
Boxes:     the device layer, a router; the records gathered, by page
Arrows:    three requests and their answers, the round's end
Highlight: on the site, the request under way and the page of records it brought
Left out:  the record's fields, a failed or late answer, the round across routers
