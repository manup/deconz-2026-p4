# zcl-decode

Question:  How is a ZCL frame read, octet by octet?
Point:     The frame control's bits say whether a manufacturer code follows, which way the frame
           goes and whether a Default Response is wanted; after the sequence number and the
           command, each attribute's type says how many octets its value takes.
Boxes:     a Temperature Measurement report as an octet strip with invented values; its frame
           control opened into its bits
Arrows:    none
Highlight: on the site, the octet being read, and the frame control's bits while it is
Motion:    each field lit in turn, the frame control 2.6 s with its bits after it, the rest 1.5 s,
           in a loop of 13 s, a line saying what each field means; the order is the codec's
Left out:  a manufacturer-specific frame, a read's answer with its status, the DDF's parse
