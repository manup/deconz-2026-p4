Question:  How is the code cut into modules, and where does it split per platform?
Point:     Every module is a library that links only the ones below it; only the platform
           layer calls the system, so it is the one place the code splits per OS.
Boxes:     the src/ modules in rows, from the program down to base; the vendored libraries
           beside the module that links them; the platform row split into POSIX and Windows
Arrows:    one: links go down
Highlight: the line above the platform layer
Left out:  file names, the build's options, tls (built, but the program links it not),
           the generic commands' small library, the tests
