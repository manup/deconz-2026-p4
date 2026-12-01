# graphics-overview

Question:  What is the graphics module, and what does it talk to?
Point:     A library of checked graphic files, called by the REST actor on the core thread: an
           index of the shipped files and the uploads, and a check of a file's structure that
           refuses what the web app's reader refuses. The http actor writes an upload's part file;
           the web app draws a file.
Boxes:     the web app (browser), the http actor (io thread), the REST actor, graphics_files and
           graphics_check (core thread), the shipped root, the uploads and the part files on disk
Arrows:    HTTP and messages to the REST actor; plain calls down to the library and its check; the
           library scanning, putting and removing on disk; the http actor writing the part file
Highlight: graphics_check, the check the web app's reader shares
Left out:  the calls' paths and answers, the limits, the events, the file format
