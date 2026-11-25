# deCONZ p4

This project is a research prototype for an upcoming deCONZ version.

**Important:** deCONZ p4 is not production ready or feature complete.

## Should I try this

No. This is a prototype, it works surprisingly well and can be debugged including the Zigbee stack, but a lot of features like parts of the REST-API and dozens of device quirks from legacy deCONZ are missing. More of these will be part of the p5 prototype. So don't run this with your production network yet. And only for experiments, ideally using a coding agent for debugging.

My testing network for p4 is rather small with just lights, plugs and sensors.

## Features

- No GUI, no Qt as the goal is to have a slim app that runs as a daemon/server
- Written in plain C99
- Small enough that it should in theory run on a ESP32-P4 (not tested yet)
- Only 3rd party dependencies are OpenSSL and SQLite
- Actor Model and multi threading
- Backward compatibility with `zll.db` database, which is only extended
- Multi threading is used in such a way that database writes can't block the main application or Zigbee processing anymore
- Connecting to RaspBee or ConBee via RCP firmware
  <https://github.com/dresden-elektronik/phoscon-rcp>
- Using an open-source Zigbee R23.1 stack
  <https://github.com/dresden-elektronik/phoscon-zbstack>
- Written from scratch using static memory, with no dynamic allocations
- Extension to the /devices REST-API endpoint like commands (RFC)
- DDF loading
- Improved DDF match expression handling
- A minimal Javascript "engine" to process DDF scripts and expressions
- Very limited basic webapp to see devices and control them and see process stats
