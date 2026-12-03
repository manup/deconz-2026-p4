# floor-plan-steps

Question:  What does making a floor plan take, in which order, and where does each step run?
Point:     The plan is written and checked on the agent's machine, round a loop with the user,
           until the picture is right; only the finished file, and then the links that tie it to
           the user's devices, go to the gateway.
Boxes:     on the agent's machine: read the user's plan, write the plan, compile and check, render and look;
           on the gateway: get an API key, upload the file, make it a plan, link each device, see it
           in the web app
Arrows:    left to right along each row; from render and look back to write the plan while it is not
           right; from render and look down to the gateway's first step once it is
Highlight: render and look, where the user says yes or no
Left out:  vgor's options, the HTTP calls and their answers, the library's files, the key's rules
