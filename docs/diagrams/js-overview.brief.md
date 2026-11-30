# js-overview

Question:  What are the interpreter's parts, and who calls it?
Point:     A DDF's JavaScript is compiled once, with its DDF, into a tree that every later run only
           reads; a run walks that tree in the caller's scratch memory and asks the device layer
           for every item, attribute and frame it touches.
Boxes:     outside: the DDF loader (compiles), the device layer (runs, answers the host calls),
           the scratch arena (the caller's); inside: js_lex, js_parse, the compiled program,
           js_run, js_native, js_value; base and platform below
Arrows:    loader -> Js_Compile -> lex -> parse -> the program; device layer -> Js_Run -> js_run;
           the program read by js_run; js_run -> js_native for names, members and calls;
           js_native -> device layer through the JsHost callbacks; a run's values into scratch
Highlight: the compiled program, the one thing that crosses from compiling to running
Left out:  the built-ins one by one, node kinds, limits, error kinds, which run sees which object
