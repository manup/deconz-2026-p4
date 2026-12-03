# vgor-commands

Question:  What does each vgor command read and write?
Point:     You write the text form; compile makes the graphic file, and everything else reads that
           file: check, render, decompile, and the gateway it is uploaded to.
Boxes:     text form (.json); the graphic file (.grph); the library root; compile, decompile,
           render, check (vgor's commands, on a band); curl (not vgor); picture (.png);
           its messages (good, or each problem); the gateway
Arrows:    text form -> compile -> graphic file; graphic file -> decompile -> text form;
           graphic file -> render -> picture, the library root into render;
           graphic file -> check -> its messages; graphic file -> curl -> gateway
Highlight: the graphic file
Left out:  options, exit statuses, the size limits, the gateway's HTTP path
