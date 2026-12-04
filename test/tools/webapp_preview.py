#!/usr/bin/env python3
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

"""The web app's page with sample values, before p4 serves it.

  python3 -I test/tools/webapp_preview.py [--port 3701] [--bind 127.0.0.1]

Serves webapp/ and GET /stats, a snapshot that changes each second. It takes no
WebSocket on /stats, so the page falls back to polling, as it does behind a proxy that
does not pass the upgrade. The devices and figures are made up: nothing of the bench is
in it.

A WebSocket on / is deCONZ v2's event stream as far as the Network page needs it: once the
client sends {"aps": true}, made-up APS events, an indication and the request that asked
for it in the wrong order as p4 sends them, now and then a request not delivered, a
group's, and the coordinator's own loopback, which the page skips.

A REST API of the controls' and the map's few calls, with the key PREVIEWKEY01 alone: a
device with its name and its sub-devices' commands, GET /config's bridgeid, each router's
neighbours (none read for the first 20 s, a router's for 40, as after p4's start), each
device's place on the map and the coordinator's, kept while the preview runs, a device deleted, PUT /config's permitjoin, a command POSTed, which the sample's
values then show as a light's reports would: on and off a second later, a brightness or
a colour temperature in steps over three seconds.

The Plan page's calls: GET /api/<key>/graphics/<kind>/<name>, the tree's graphics/ files and
the format page's examples, with ?style=<style> a drawing style's own file of graphics/styles/
before them, each with its SHA-1 as its ETag and 304 to a client that has it, as p4 answers,
and the page's own files so too; three plans, the ground floor, the furnished flat of the
colour themes' trial and the home, its garage and its utility corner seen from the front, by
links; GET /lights, /sensors and /resourcelinks of made-up devices like the bench's, each
bound to its instance of plan/ground, of the flat or of the home, whose devices are the
network's own, by a link of class 15001; the ground floor's windows and door to none, the
home's front door and two windows to their contacts, its garage door to its relay and tilt
sensor and its washing machine to its metering plug and vibration sensor. Four
devices more have no instance, a motion sensor, a blind, a plug and a remote: none is on the
plan until placed there, as one place, a pin, serves every plan and no spot is clear of
things on all three; one placed is drawn with the mark of its type. PUT
/lights/<id>/state's on and bri, and, the preview's own, its reachable, so a page can be shown
a device that answers again. The corner light does not answer, on as last heard; the
daylight sensor says nothing of it, as on a real gateway. Their
changes go on the WebSocket on / as deCONZ v2's changed events: temperatures drifting,
presence coming and going, the plug's power, a light switched, and in the home the washing
machine through its cycle, the garage door opening and closing at its relay's press and the
front door opened now and then.
"""

import argparse
import base64
import copy
import hashlib
import http.server
import json
import math
import pathlib
import queue
import random
import re
import socket
import struct
import threading
import time
import urllib.parse

ROOT = pathlib.Path(__file__).resolve().parents[2] / "webapp"
GRAPHICS = ROOT.parent / "graphics"
EXAMPLES = ROOT.parent / "docs" / "formats" / "graphics"
GRAPHIC_NAME = re.compile(r"^[a-z0-9-]+/[a-z0-9-]+$")
STYLE_NAME = re.compile(r"^[a-z0-9-]{1,32}$")
TYPES = {".html": "text/html; charset=utf-8", ".css": "text/css; charset=utf-8", ".js": "text/javascript; charset=utf-8",
         ".json": "application/json"}
START = time.monotonic()

DEVICES = [
    ("0x00124b0000a1b2c3", "0x1a2b", "LUMI", "lumi.weather", "done", 7),
    ("0x000b57fffe000001", "0x3c4d", "IKEA of Sweden", "TRADFRI control outlet", "done", 9),
    ("0x000b57fffe000002", "0x5e6f", "IKEA of Sweden", "TRADFRI bulb GU10 WS 400lm", "done", 14),
    ("0x000b57fffe000003", "0x7081", "IKEA of Sweden", "TRADFRI bulb E14 W op/ch 400lm", "done", 12),
    ("0x10bda3fffe000004", "0x92a3", "LEDVANCE", "PLUG EU EM T", "done", 11),
    ("0x10bda3fffe000005", "0xb4c5", "", "", "simple descriptor", 0),
    ("0x0017880100000006", "0xc6d7", "Philips", "SML001", "done", 18),
    ("0x5c0272fffe000007", "0xd8e9", "IKEA of Sweden", "FYRTUR block-out roller blind", "done", 9),
    ("0x000b57fffe000008", "0xeafb", "IKEA of Sweden", "TRADFRI remote control", "done", 6),
]
NAMES = ["Hall climate", "Kitchen plug", "Desk spot", "Shelf light", "Garden plug", "", "Hall motion", "Bedroom blind",
         "Remote"]

COORDINATOR = "0x00212effff0a0b0c"

# each router's neighbour table, by its index in DEVICES (the coordinator: None): who it
# names, as what, and how well it hears it
TABLES = {
    None: [(1, "sibling", 214), (2, "sibling", 176)],
    1: [(None, "sibling", 208), (2, "sibling", 151), (4, "sibling", 96), (7, "child", 131)],
    2: [(None, "sibling", 181), (1, "sibling", 139), (3, "sibling", 122), (6, "child", 152)],
    3: [(2, "sibling", 117), (4, "sibling", 58), (8, "child", 94)],
    4: [(1, "sibling", 88), (3, "sibling", 63), (0, "child", 143)],
}
KINDS = {None: "coordinator", 0: "end device", 1: "router", 2: "router", 3: "router", 4: "router", 6: "end device",
         7: "end device", 8: "end device"}

# the furnished flat's devices, each with its place in the network as the others: its lights
# and its plug routers, its sensors end devices; by their index in DEVICES, from 9
FLAT_DEVICES = [
    ("0x0017880100000011", "0x2a11", "Philips", "LTA001", "Bedroom light", "router", ["Color temperature light"]),
    ("0x0017880100000012", "0x2a12", "Philips", "LCA001", "Living room light", "router", ["Color light"]),
    ("0x0017880100000013", "0x2a13", "Philips", "LTA001", "Dining table light", "router", ["Color temperature light"]),
    ("0x000b57fffe000014", "0x2a14", "IKEA of Sweden", "TRADFRI bulb E27 W opal 1000lm", "Bath light", "router",
     ["Dimmable light"]),
    ("0x000b57fffe000015", "0x2a15", "IKEA of Sweden", "TRADFRI bulb E27 W opal 1000lm", "Hall light", "router",
     ["Dimmable light"]),
    ("0x000b57fffe000016", "0x2a16", "IKEA of Sweden", "TRADFRI bulb E27 W opal 1000lm", "Stairs light", "router",
     ["Dimmable light"]),
    ("0x10bda3fffe000017", "0x2a17", "LEDVANCE", "PLUG EU EM T", "TV plug", "router", ["Smart plug", "ZHAPower"]),
    ("0x0017880100000018", "0x2a18", "Philips", "SML002", "Flat hall motion", "end device", ["ZHAPresence"]),
    ("0x00158d0000000019", "0x2a19", "LUMI", "lumi.weather", "Living room climate", "end device",
     ["ZHATemperature", "ZHAHumidity"]),
    ("0x00158d0000000020", "0x2a1a", "LUMI", "lumi.weather", "Bedroom climate", "end device",
     ["ZHATemperature", "ZHAHumidity"]),
]
# the home's, from 19: its lights, the garage door's relay and the washing machine's plug
# routers, its sensors end devices
HOME_DEVICES = [
    ("0x0017880100000021", "0x3b21", "Philips", "LTA001", "Home living room light", "router", ["Color temperature light"]),
    ("0x0017880100000022", "0x3b22", "Philips", "LTA001", "Home dining light", "router", ["Color temperature light"]),
    ("0x000b57fffe000023", "0x3b23", "IKEA of Sweden", "TRADFRI bulb E27 W opal 1000lm", "Home bedroom light", "router",
     ["Dimmable light"]),
    ("0x000b57fffe000024", "0x3b24", "IKEA of Sweden", "TRADFRI bulb E27 W opal 1000lm", "Home bath light", "router",
     ["Dimmable light"]),
    ("0x000b57fffe000025", "0x3b25", "IKEA of Sweden", "TRADFRI bulb E27 W opal 1000lm", "Home hall light", "router",
     ["Dimmable light"]),
    ("0x0017880100000026", "0x3b26", "Philips", "SML002", "Home hall motion", "end device", ["ZHAPresence"]),
    ("0x00158d0000000027", "0x3b27", "LUMI", "lumi.weather", "Home living climate", "end device",
     ["ZHATemperature", "ZHAHumidity"]),
    ("0x00158d0000000028", "0x3b28", "LUMI", "lumi.weather", "Home bedroom climate", "end device",
     ["ZHATemperature", "ZHAHumidity"]),
    ("0x00158d0000000029", "0x3b29", "LUMI", "lumi.sensor_magnet.aq2", "Front door", "end device", ["ZHAOpenClose"]),
    ("0x00158d0000000030", "0x3b2a", "LUMI", "lumi.sensor_magnet.aq2", "Living room window", "end device",
     ["ZHAOpenClose"]),
    ("0x00158d0000000031", "0x3b2b", "LUMI", "lumi.sensor_magnet.aq2", "Bedroom window", "end device", ["ZHAOpenClose"]),
    ("0x00158d0000000032", "0x3b2c", "LUMI", "lumi.relay.c2acn01", "Garage door relay", "router", ["On/Off output"]),
    ("0x00158d0000000033", "0x3b2d", "LUMI", "lumi.vibration.aq1", "Garage door tilt", "end device", ["ZHAVibration"]),
    ("0x10bda3fffe000034", "0x3b2e", "LEDVANCE", "PLUG EU EM T", "Washing machine plug", "router",
     ["Smart plug", "ZHAPower"]),
    ("0x00158d0000000035", "0x3b2f", "LUMI", "lumi.vibration.aq1", "Washing machine vibration", "end device",
     ["ZHAVibration"]),
]
FLAT_FIRST = len(DEVICES)
HOME_FIRST = FLAT_FIRST + len(FLAT_DEVICES)
for ieee, nwk, maker, model, name, kind, _ in FLAT_DEVICES + HOME_DEVICES:
    KINDS[len(DEVICES)] = kind
    DEVICES.append((ieee, nwk, maker, model, "done", 8))
    NAMES.append(name)
TABLES[None].append((10, "sibling", 190))
TABLES.update({
    9: [(10, "sibling", 165), (13, "sibling", 118), (18, "child", 150)],
    10: [(None, "sibling", 185), (9, "sibling", 170), (11, "sibling", 205), (15, "sibling", 160), (17, "child", 170)],
    11: [(10, "sibling", 198), (15, "sibling", 140)],
    12: [(13, "sibling", 150), (9, "sibling", 90)],
    13: [(12, "sibling", 148), (14, "sibling", 132), (9, "sibling", 112), (16, "child", 160)],
    14: [(13, "sibling", 128)],
    15: [(10, "sibling", 158), (11, "sibling", 137)],
    19: [(None, "sibling", 176), (20, "sibling", 201), (32, "sibling", 150), (25, "child", 168)],
    20: [(19, "sibling", 196), (32, "sibling", 133), (26, "child", 120)],
    21: [(23, "sibling", 142), (22, "sibling", 125), (26, "child", 151), (29, "child", 139)],
    22: [(21, "sibling", 121), (23, "sibling", 160)],
    23: [(19, "sibling", 118), (21, "sibling", 140), (22, "sibling", 158), (24, "child", 170), (27, "child", 162)],
    30: [(32, "sibling", 145), (31, "child", 188)],
    32: [(19, "sibling", 148), (20, "sibling", 130), (30, "sibling", 141), (33, "child", 177), (28, "child", 99)],
})
TABLES[None].append((19, "sibling", 172))


KEY = "PREVIEWKEY01"
LOCK = threading.Lock()
LIGHTS = {1: {"state/on": True}, 2: {"state/on": True, "state/bri": 203, "state/ct": 370},
          3: {"state/on": False, "state/bri": 1}, 4: {"state/on": True}}
PERMIT = {"until": 0.0}
# a device's place on the map, by its index: GET and PUT …/position; none pinned at the start,
# as a pin is one place on every plan and no spot is clear of things on all three
PINS = {}
DELETED = set()                         # devices deleted by DELETE /devices/<uniqueid>, by their index, while the preview runs
COMMAND = {"params": {}, "targets": ["state/on"], "from": "generic"}
LEVEL = {"bri": {"params": {"bri": {"datatype": "UInt8", "range": [1, 254]},
                            "transitiontime": {"datatype": "UInt16", "default": 4}},
                 "targets": ["state/bri"], "from": "generic"},
         "bri/on": {"params": {"bri": {"datatype": "UInt8", "range": [1, 254]},
                               "transitiontime": {"datatype": "UInt16", "default": 4}},
                    "targets": ["state/bri", "state/on"], "from": "generic"}}
COLOUR = {"ct": {"params": {"ct": {"datatype": "UInt16", "range": [153, 500]},
                            "transitiontime": {"datatype": "UInt16", "default": 4}},
                 "targets": ["state/ct"], "from": "generic"}}
SWITCH = {"off": COMMAND, "on": COMMAND, "toggle": COMMAND}
SUBDEVICES = {0: ["ZHATemperature", "ZHAHumidity", "ZHAPressure"], 1: ["On/Off plug-in unit"],
              2: ["Color temperature light"], 3: ["Dimmable light"],
              4: ["Smart plug", "ZHAPower", "ZHAConsumption"], 5: [], 6: ["ZHAPresence", "ZHALightLevel", "ZHATemperature"],
              7: ["Window covering device"], 8: ["ZHASwitch"]}
LISTINGS = {(1, 0): SWITCH, (2, 0): {**SWITCH, **LEVEL, **COLOUR}, (3, 0): {**SWITCH, **LEVEL}, (4, 0): SWITCH}
for k, (*_, subs) in enumerate(FLAT_DEVICES + HOME_DEVICES, FLAT_FIRST):
    SUBDEVICES[k] = subs
    listing = {"Smart plug": SWITCH, "On/Off output": SWITCH, "Dimmable light": {**SWITCH, **LEVEL},
               "Color temperature light": {**SWITCH, **LEVEL, **COLOUR},
               "Color light": {**SWITCH, **LEVEL, **COLOUR}}.get(subs[0])
    if listing:
        LISTINGS[(k, 0)] = listing


# the Plan page's made-up devices, like the bench's; the windows and the door bound to none,
# drawn shut, at the owner's word
PLAN = {
    "lights": {
        "1": {"name": "Repeater", "type": "Range extender", "state": {"reachable": True}},
        "4": {"name": "Plug", "type": "Smart plug", "state": {"on": True, "reachable": True}},
        "5": {"name": "Reading light", "type": "Color temperature light",
              "state": {"on": True, "bri": 203, "ct": 370, "colormode": "ct", "reachable": True}},
        "6": {"name": "Corner light", "type": "Color temperature light",
              "state": {"on": True, "bri": 120, "ct": 454, "colormode": "ct", "reachable": False}},
        "8": {"name": "Ceiling light", "type": "Color light",
              "state": {"on": True, "bri": 200, "xy": [0.458, 0.41], "ct": 370, "colormode": "xy", "reachable": True}},
        "9": {"name": "Garden plug", "type": "Smart plug", "state": {"on": False, "reachable": True}},
        "10": {"name": "Bedroom blind", "type": "Window covering device",
               "state": {"lift": 40, "open": True, "reachable": True}},
    },
    "sensors": {
        "2": {"name": "Plug energy", "type": "ZHAConsumption", "state": {"consumption": 18412}},
        "3": {"name": "Plug power", "type": "ZHAPower", "state": {"power": 42}},
        "4": {"name": "Shelf temperature", "type": "ZHATemperature", "state": {"temperature": 2150}},
        "5": {"name": "Shelf humidity", "type": "ZHAHumidity", "state": {"humidity": 4800}},
        "6": {"name": "Motion", "type": "ZHAPresence", "state": {"presence": False}},
        "7": {"name": "Motion light level", "type": "ZHALightLevel", "state": {"lightlevel": 18000, "lux": 63}},
        "8": {"name": "Motion temperature", "type": "ZHATemperature", "state": {"temperature": 2080}},
        "9": {"name": "Wall temperature", "type": "ZHATemperature", "state": {"temperature": 2210}},
        "10": {"name": "Wall humidity", "type": "ZHAHumidity", "state": {"humidity": 5100}},
        "11": {"name": "Wall pressure", "type": "ZHAPressure", "state": {"pressure": 1009}},
        "12": {"name": "Window light level", "type": "ZHALightLevel", "state": {"lightlevel": 22000, "lux": 158}},
        "13": {"name": "Garden plug power", "type": "ZHAPower", "state": {"power": 0}},
        "14": {"name": "Garden plug energy", "type": "ZHAConsumption", "state": {"consumption": 5120}},
        "15": {"name": "Hall motion", "type": "ZHAPresence", "state": {"presence": True}},
        "16": {"name": "Hall motion light level", "type": "ZHALightLevel", "state": {"lightlevel": 14000, "lux": 25}},
        "17": {"name": "Hall motion temperature", "type": "ZHATemperature", "state": {"temperature": 2140}},
        "18": {"name": "Remote", "type": "ZHASwitch", "state": {"buttonevent": 1002}},
    },
}
def device_address(index):
    """A device of DEVICES as a resource link names it: /devices/<its uniqueid>."""
    return "/devices/" + ":".join(DEVICES[index][0][2:][i:i + 2] for i in range(0, 16, 2))


PLAN_LINKS = {
    str(n + 1): {"classid": 15001, "description": "", "name": f"plan/ground {inst}", "owner": KEY, "recycle": False,
                 "type": "Link", "links": [f"/graphics/plan/ground/{inst}", *resources]}
    for n, (inst, resources) in enumerate([
        (208, ["/lights/8"]), (205, [device_address(2)]), (206, ["/lights/6"]),
        (204, ["/lights/4", "/sensors/3", "/sensors/2"]),
        (201, ["/lights/1"]), (306, ["/sensors/6", "/sensors/7", "/sensors/8"]),
        (309, [device_address(0)]), (304, ["/sensors/4", "/sensors/5"]),
        (312, ["/sensors/12"])])
}
# the furnished flat's lights and sensors, each a sub-device of its device in DEVICES: its name,
# type, state, the flat's mark it is bound to, and its device and sub-device
FLAT = {
    "lights": {
        "11": ("Bedroom", "Color temperature light", {"on": False, "bri": 90, "ct": 400, "colormode": "ct"}, 40, 9, 1),
        "12": ("Living room", "Color light", {"on": True, "bri": 220, "ct": 370, "colormode": "ct"}, 41, 10, 1),
        "13": ("Dining table", "Color temperature light", {"on": True, "bri": 160, "ct": 420, "colormode": "ct"}, 42, 11,
               1),
        "14": ("Bath", "Dimmable light", {"on": False, "bri": 254}, 43, 12, 1),
        "15": ("Hall", "Dimmable light", {"on": True, "bri": 120}, 44, 13, 1),
        "16": ("Stairs", "Dimmable light", {"on": False, "bri": 254}, 45, 14, 1),
        "17": ("TV plug", "Smart plug", {"on": True}, 52, 15, 1),
    },
    "sensors": {
        "19": ("Flat hall motion", "ZHAPresence", {"presence": True}, 50, 16, 1),
        "20": ("Living room climate", "ZHATemperature", {"temperature": 2170}, 51, 17, 1),
        "21": ("Living room humidity", "ZHAHumidity", {"humidity": 4600}, 51, 17, 2),
        "22": ("Bedroom climate", "ZHATemperature", {"temperature": 1890}, 53, 18, 1),
        "23": ("Bedroom humidity", "ZHAHumidity", {"humidity": 5300}, 53, 18, 2),
        "24": ("TV plug power", "ZHAPower", {"power": 64}, 52, 15, 2),
    },
}
# the home's, the same way, an instance or several each: the garage door follows its relay and
# its tilt sensor, the washing machine its plug and its vibration sensor, the plug's picture
# the plug, a door and two windows their contacts
HOME = {
    "lights": {
        "30": ("Living room", "Color temperature light", {"on": True, "bri": 200, "ct": 380, "colormode": "ct"}, (40,), 19,
               1),
        "31": ("Dining", "Color temperature light", {"on": True, "bri": 150, "ct": 430, "colormode": "ct"}, (41,), 20, 1),
        "32": ("Bedroom", "Dimmable light", {"on": False, "bri": 120}, (42,), 21, 1),
        "33": ("Bath", "Dimmable light", {"on": False, "bri": 254}, (43,), 22, 1),
        "34": ("Hall", "Dimmable light", {"on": True, "bri": 140}, (44,), 23, 1),
        "35": ("Garage door", "On/Off output", {"on": False}, (60,), 30, 1),
        "36": ("Washing machine", "Smart plug", {"on": True}, (61, 62), 32, 1),
    },
    "sensors": {
        "40": ("Hall motion", "ZHAPresence", {"presence": False}, (50,), 24, 1),
        "41": ("Living room climate", "ZHATemperature", {"temperature": 2140}, (51,), 25, 1),
        "42": ("Living room humidity", "ZHAHumidity", {"humidity": 4700}, (51,), 25, 2),
        "43": ("Bedroom climate", "ZHATemperature", {"temperature": 1920}, (52,), 26, 1),
        "44": ("Bedroom humidity", "ZHAHumidity", {"humidity": 5200}, (52,), 26, 2),
        "45": ("Front door", "ZHAOpenClose", {"open": False}, (23,), 27, 1),
        "46": ("Living room window", "ZHAOpenClose", {"open": False}, (31,), 28, 1),
        "47": ("Bedroom window", "ZHAOpenClose", {"open": True}, (33,), 29, 1),
        "48": ("Garage door tilt", "ZHAVibration", {"tiltangle": 0, "vibration": False, "vibrationstrength": 0}, (60,), 31,
               1),
        "49": ("Washing machine power", "ZHAPower", {"power": 0}, (61, 62), 32, 2),
        "50": ("Washing machine vibration", "ZHAVibration", {"vibration": False, "vibrationstrength": 0}, (61,), 33, 1),
    },
}
OWN = {"furnished": FLAT, "home": HOME}
for plan, table in OWN.items():
    for kind, resources in table.items():
        for rid, (name, type_name, state, _, k, sub) in resources.items():
            uniqueid = ":".join(DEVICES[k][0][2:][i:i + 2] for i in range(0, 16, 2)) + f"-0{sub}"
            PLAN[kind][rid] = {"name": name, "type": type_name, "state": dict(state), "uniqueid": uniqueid}
            if kind == "lights":
                PLAN[kind][rid]["state"]["reachable"] = True
                LIGHTS[k] = {f"state/{n}": state[n] for n in ("on", "bri", "ct") if n in state}
    places = {}
    for resources in table.values():
        for v in resources.values():
            for inst in (v[3] if isinstance(v[3], tuple) else (v[3],)):
                places.setdefault(inst, set()).add(v[4])
    for inst, ks in sorted(places.items()):
        PLAN_LINKS[str(30 + len([k for k in PLAN_LINKS if int(k) >= 30]))] = {
            "classid": 15001, "description": "", "name": f"plan/{plan} {inst}", "owner": KEY, "recycle": False,
            "type": "Link", "links": [f"/graphics/plan/{plan}/{inst}", *[device_address(k) for k in sorted(ks)]]}
# the files shown as plans: a link naming a file alone, its name the plan's title
PLAN_LINKS["20"] = {"classid": 15001, "description": "", "name": "Ground floor", "owner": KEY, "recycle": False,
                    "type": "Link", "links": ["/graphics/plan/ground"]}
PLAN_LINKS["22"] = {"classid": 15001, "description": "", "name": "Furnished flat", "owner": KEY, "recycle": False,
                    "type": "Link", "links": ["/graphics/plan/furnished"]}
PLAN_LINKS["23"] = {"classid": 15001, "description": "", "name": "Home", "owner": KEY, "recycle": False,
                    "type": "Link", "links": ["/graphics/plan/home"]}
# each sensor says it answers, as deCONZ v2's do in their config; the daylight, the gateway's
# own, says nothing of it, as on a real gateway
for sensor in PLAN["sensors"].values():
    sensor["config"] = {"reachable": True}
PLAN["sensors"]["1"] = {"name": "Daylight", "type": "Daylight",
                        "uniqueid": ":".join(COORDINATOR[2:][i:i + 2] for i in range(0, 16, 2)) + "-01",
                        "state": {"daylight": True, "status": 170}, "config": {"on": True, "configured": True}}
# the plan's devices that are the map's too, by a uniqueid of DEVICES, so a place is one
for kind, rid, index in (("lights", "4", 1), ("lights", "5", 2), ("lights", "6", 3), ("sensors", "9", 0),
                         ("sensors", "10", 0), ("sensors", "11", 0)):
    PLAN[kind][rid]["uniqueid"] = ":".join(DEVICES[index][0][2:][i:i + 2] for i in range(0, 16, 2)) + "-01"
# and those no instance of the plan is bound to, by their sub-devices' uniqueids as GET /devices
# lists them, none on the plan until placed there
for kind, rid, index, sub in (("lights", "9", 4, 1), ("sensors", "13", 4, 2), ("sensors", "14", 4, 3),
                              ("sensors", "15", 6, 1), ("sensors", "16", 6, 2), ("sensors", "17", 6, 3),
                              ("lights", "10", 7, 1), ("sensors", "18", 8, 1)):
    PLAN[kind][rid]["uniqueid"] = ":".join(DEVICES[index][0][2:][i:i + 2] for i in range(0, 16, 2)) + f"-0{sub}"
LISTENERS = []                          # each WebSocket's queue of deCONZ v2's changed events


def changed(kind, rid, state):
    """A change to a made-up resource, kept and sent to every socket."""
    with LOCK:
        PLAN[kind][rid]["state"].update(state)
        event = {"e": "changed", "id": rid, "r": kind, "state": state, "t": "event"}
        for q in LISTENERS:
            q.put(event)


def plan_weather():
    """The made-up devices' changes, now and then, while the preview runs."""
    tick = 0
    while True:
        time.sleep(1.0)
        tick += 1
        for rid in ("4", "8", "9"):
            t = PLAN["sensors"][rid]["state"]["temperature"] + random.choice((-10, 0, 0, 10))
            changed("sensors", rid, {"temperature": t})
        if tick % 14 == 3:
            changed("sensors", "6", {"presence": True})
        if tick % 14 == 9:
            changed("sensors", "6", {"presence": False})
        if PLAN["lights"]["4"]["state"]["on"]:
            changed("sensors", "3", {"power": max(5, PLAN["sensors"]["3"]["state"]["power"] + random.randint(-12, 12))})
        if tick % 4 == 0:
            level = int(20000 + 4000 * math.sin(tick / 30))
            changed("sensors", "12", {"lightlevel": level, "lux": int(10 ** ((level - 1) / 10000))})
        home_weather(tick)


# the washing machine's cycle, a step a second: (seconds, power in W, vibration strength)
WASH = [(8, 0, 0), (10, 2000, 0), (12, 350, 40), (6, 560, 160), (4, 0, 0)]


def home_weather(tick):
    """The home's devices moving: presence coming and going, the washing machine through its
    cycle, the garage door opening at its relay's press and closing at the next, the front
    door opened now and then."""
    if tick % 16 == 2:
        changed("sensors", "40", {"presence": True})
    if tick % 16 == 10:
        changed("sensors", "40", {"presence": False})
    at = tick % sum(w[0] for w in WASH)
    for seconds, power, strength in WASH:
        if at < seconds:
            break
        at -= seconds
    if PLAN["sensors"]["49"]["state"]["power"] != power or PLAN["sensors"]["50"]["state"]["vibrationstrength"] != strength:
        changed("sensors", "49", {"power": power})
        changed("sensors", "50", {"vibration": strength > 0, "vibrationstrength": strength})
    door = tick % 30
    if door in (2, 17):
        changed("lights", "35", {"on": True})
    if door in (3, 18):
        changed("lights", "35", {"on": False})
    if 3 <= door <= 9:
        changed("sensors", "48", {"tiltangle": min(90, (door - 2) * 15), "vibration": door < 9})
    if 18 <= door <= 24:
        changed("sensors", "48", {"tiltangle": max(0, 90 - (door - 17) * 15), "vibration": door < 24})
    if tick % 25 == 5:
        changed("sensors", "45", {"open": True})
    if tick % 25 == 8:
        changed("sensors", "45", {"open": False})


def plan_rest(method, path, body):
    """The Plan page's calls of the REST API, or None for any other."""
    if method == "GET" and path in (["lights"], ["sensors"]):
        with LOCK:
            return 200, copy.deepcopy(PLAN[path[0]])
    if method == "GET" and path == ["resourcelinks"]:
        return 200, PLAN_LINKS
    if method == "PUT" and len(path) == 3 and path[0] == "lights" and path[2] == "state" and path[1] in PLAN["lights"]:
        if not isinstance(body, dict):
            return 400, [{"error": {"address": "/lights/" + path[1] + "/state", "description": "body contains invalid JSON",
                                    "type": 2}}]
        state = {k: body[k] for k in ("on", "bri", "reachable") if k in body}
        if path[1] == "4" and state.get("on") is False:
            changed("sensors", "3", {"power": 0})
        changed("lights", path[1], state)
        uniqueid = PLAN["lights"][path[1]].get("uniqueid", "")
        with LOCK:
            for k in (k for k, d in enumerate(DEVICES) if k in LIGHTS and uniqueid.startswith(mac_of(d[0]) + "-")):
                for name in ("on", "bri"):
                    if name in state:
                        move(k, "state/" + name, state[name])
        return 200, [{"success": {f"/lights/{path[1]}/state/{k}": v}} for k, v in state.items()]
    return None


MOVES = {}                              # (k, name): (from, to, start), a light on its way
MOVE_S = 3.0
STEP_S = 0.6                            # a report each


def moved(k, name, value):
    move = MOVES.get((k, name))
    if not move:
        return value
    start_value, end_value, start = move
    done = min(math.floor((time.monotonic() - start) / STEP_S) * STEP_S / MOVE_S, 1.0)
    if isinstance(end_value, bool):
        return end_value if time.monotonic() - start >= 1.0 else start_value
    return int(round(start_value + (end_value - start_value) * done))


def light(k):
    with LOCK:
        return [[name, moved(k, name, value)] for name, value in sorted(LIGHTS[k].items())]


def move(k, name, value):
    """the light on its way to value, from where it reports now"""
    MOVES[(k, name)] = (moved(k, name, LIGHTS[k].get(name, value)), value, time.monotonic())
    LIGHTS[k][name] = value


def mac_of(ieee):
    hex = ieee[2:].rjust(16, "0")
    return ":".join(hex[i:i + 2] for i in range(0, 16, 2))


def values(k, t, wave):
    """Each sub-device's values, as p4 sends those it heard: a sensor below zero, a
    plug's energy, lights, and a device not heard from yet."""
    return [
        [[["state/temperature", -350 + int(40 * wave)], ["config/battery", 87]],
         [["state/humidity", 8120], ["config/battery", 87]], [["state/pressure", 1009]]],
        [light(1)],
        [light(2)],
        [light(3)],
        [light(4), [["state/current", 412], ["state/power", int(92 + 8 * wave)], ["state/voltage", 231]],
         [["state/consumption", 18_342 + t // 60000]]],
        [],
        [[["state/presence", True]], [["state/lightlevel", 14000]], [["state/temperature", 2140]]],
        [[["state/lift", 40]]],
        [[["config/battery", 74]]],
    ][k] if k < FLAT_FIRST else own_values(k)


def own_values(k):
    """A device of the flat's or the home's, its sub-devices' values: a light's as it moves, a
    sensor's as last changed."""
    out = []
    for kind, resources in [(kind, r) for table in OWN.values() for kind, r in table.items()]:
        for rid, (_, _, _, _, device, sub) in sorted(resources.items(), key=lambda r: r[1][5]):
            if device != k:
                continue
            if kind == "lights":
                out.append(light(k))
            else:
                with LOCK:
                    state = PLAN["sensors"][rid]["state"]
                    out.append([[f"state/{n}", v] for n, v in sorted(state.items())] +
                               ([["config/battery", 91]] if KINDS[k] == "end device" else []))
    return out


def snapshot():
    t = int((time.monotonic() - START) * 1000) + 3_600_000
    wave = (math.sin(t / 7000) + 1) / 2

    def region(name, size, used, peak, refused=0, unit="bytes"):
        return {"name": name, "peak": peak, "refused": refused, "size": size, "unit": unit, "used": used}

    def heap(name, size, used, peak):
        return {"heap": True, **region(name, size, used, peak)}

    def fixed(name, size):
        return {"fixed": True, "name": name, "size": size, "unit": "bytes"}

    runtime_used = int(380_000 + 90_000 * wave)
    sources = [
        {"answered": True, "source": "runtime", "thread": "any", "regions": [
            region("messages", 2_097_152, runtime_used + 600_000, 1_150_000)],
         "counters": [{"name": "memoryRefused", "value": 0}, {"name": "messagesRefused", "value": 0},
                      {"name": "sendsFailed", "value": 0}]},
        {"answered": True, "source": "ddf", "thread": "start", "regions": [
            region("ddfs", 33_554_432, 11_324_416, 11_324_416)],
         "counters": [{"name": "added", "value": 484}, {"name": "refused", "value": 0}]},
        {"answered": True, "source": "model", "thread": "core", "regions": [
            region("script scratch", 65_536, int(4_096 * wave), 61_440),
            region("devices", 64, len(DEVICES), len(DEVICES), unit="entries"),
            region("sub-devices", 256, 17, 17, unit="entries"),
            region("items", 2_048, 211, 211, unit="entries"),
            region("learnt addresses", 128, 3, 4, unit="entries")],
         "counters": [{"name": "scriptRuns", "value": 1_204 + t // 5000}, {"name": "scriptErrors", "value": 0},
                      {"name": "bindingRounds", "value": 26}, {"name": "bindingsMade", "value": 3},
                      {"name": "reportsConfigured", "value": 14}, {"name": "answersUnmatched", "value": 2},
                      {"name": "indicationsUnknown", "value": 0}]},
        {"answered": True, "source": "store", "thread": "store", "regions": [
            heap("sqlite heap", 8_388_608, 312_000, 401_344)],
         "counters": [{"name": "jobsRun", "value": 418 + t // 60000}, {"name": "jobsFailed", "value": 0},
                      {"name": "batches", "value": 97}, {"name": "commitsFailed", "value": 0}]},
        {"answered": int(t / 1000) % 20 != 0, "source": "net", "thread": "net0", "regions": [
            fixed("stack layers", 74_480),
            region("requests", 32, int(3 * wave), 9, refused=1, unit="entries")],
         "counters": [{"name": "apsReceived", "value": 9_480 + t // 900 + int(3 * wave)},
                      {"name": "apsSent", "value": 2_317 + t // 3000}, {"name": "apsDelivered", "value": 2_309 + t // 3000},
                      {"name": "apsFailed", "value": 8},
                      {"name": "requestsTaken", "value": 2_317 + t // 3000}, {"name": "requestsRefused", "value": 1},
                      {"name": "requestsExpired", "value": 4}, {"name": "stackRefusals", "value": 0},
                      {"name": "pollsEndedByAck", "value": 26}]},
    ]
    devices = [{"ieee": i, "items": n, "lastheard": t - 1000 * (k * 37 % 300), "manufacturer": m, "model": mo,
                "nwk": a, "rx": 40 * (k + 1) + t // (4000 * (k + 1)), "state": s, "tx": 12 * (k + 1),
                "txFailed": int(k == 4) * 3, "values": values(k, t, wave)}
               for k, (i, a, m, mo, s, n) in enumerate(DEVICES) if k not in DELETED]
    left = max(int(math.ceil(PERMIT["until"] - time.monotonic())), 0)
    status = {"network": {"channel": 12, "extpan": "0x00212effff0a0b0c", "pan": "0x4237", "permitjoin": left, "state": "up"},
              "process": {"resident": int(41_000_000 + 600_000 * wave), "residentPeak": 43_118_592},
              "version": "0.1.0 (sample)"}
    return {"devices": devices, "kind": "snapshot", "sources": sources, "status": status, "t": t}


def rest(method, parts, body):
    """The REST API's answer to /api/<key>/<parts...>: its status and JSON."""
    def error(status, address, kind, description):
        return status, [{"error": {"address": address, "description": description, "type": kind}}]

    def position(k, method, path, body):
        """GET or PUT …/position of a device, or of the coordinator by its uniqueid, as p4 keeps them."""
        if method == "GET":
            return 200, PINS.get(k, {"pinned": False})
        address = "/" + "/".join(path)
        if body.get("pinned") is False:
            PINS.pop(k, None)
        elif all(isinstance(body.get(c), int) and abs(body[c]) <= 100000 for c in ("x", "y")):
            PINS[k] = {"pinned": True, "x": body["x"], "y": body["y"]}
        else:
            return error(400, address, 7, "invalid value for parameter, x")
        return 200, [{"success": {address: PINS.get(k, {"pinned": False})}}]

    if len(parts) < 2 or parts[1] != KEY:
        return error(403, "/" + "/".join(parts[2:]), 1, "unauthorized user")

    path = parts[2:]
    macs = {mac_of(d[0]): k for k, d in enumerate(DEVICES)}
    plan = plan_rest(method, path, body)

    if plan is not None:
        return plan

    if method == "GET" and path == ["config"]:
        return 200, {"bridgeid": COORDINATOR[2:].upper(), "name": "deCONZ-p4 (sample)", "panid": 0x4237,
                     "zigbeechannel": 12}

    if method == "GET" and path[:1] == ["devices"] and path[1:] == [mac_of(COORDINATOR), "neighbors"]:
        return neighbors(None)

    if path[:1] == ["devices"] and path[1:] == [mac_of(COORDINATOR), "position"] and \
            (method == "GET" or (method == "PUT" and isinstance(body, dict))):
        return position("coordinator", method, path, body)

    if method == "PUT" and path == ["config"] and isinstance(body, dict) and "unlock" in body and "permitjoin" not in body:
        seconds = body.get("unlock")
        if not isinstance(seconds, int) or not 0 <= seconds <= 600:
            return error(400, "/config/unlock", 7, f"invalid value, {seconds}, for parameter, unlock")
        return 200, [{"success": {"/config/unlock": seconds}}]

    if method == "PUT" and path == ["config"]:
        seconds = body.get("permitjoin") if isinstance(body, dict) else None
        if not isinstance(seconds, int) or not 0 <= seconds <= 254:
            return error(400, "/config/permitjoin", 7, f"invalid value, {seconds}, for parameter, permitjoin")
        PERMIT["until"] = time.monotonic() + seconds
        return 200, [{"success": {"/config/permitjoin": seconds}}]

    if len(path) >= 2 and path[0] == "devices" and path[1] in macs and macs[path[1]] not in DELETED:
        k = macs[path[1]]
        if method == "DELETE" and len(path) == 2:
            DELETED.add(k)
            return 200, [{"success": {"id": path[1]}}]
        subs = [{"type": t, "uniqueid": f"{path[1]}-0{i + 1}"} for i, t in enumerate(SUBDEVICES[k])]
        if method == "GET" and len(path) == 2:
            return 200, {"name": NAMES[k], "subdevices": subs, "uniqueid": path[1]}
        if method == "GET" and path[2:] == ["neighbors"]:
            return neighbors(k)
        if path[2:] == ["position"] and (method == "GET" or (method == "PUT" and isinstance(body, dict))):
            return position(k, method, path, body)
        if len(path) == 5 and path[2] == "subdevices" and path[4] == "commands":
            index = next((i for i, sub in enumerate(subs) if sub["uniqueid"] == path[3]), None)
            if index is None:
                return error(404, "/" + "/".join(path), 3, "resource, /" + "/".join(path) + ", not available")
            listing = LISTINGS.get((k, index), {})
            if method == "GET":
                return 200, listing
            if method == "POST" and isinstance(body, list) and body and body[0].get("command") in listing:
                name, params = body[0]["command"], body[0].get("params") or {}
                with LOCK:
                    state = LIGHTS[k]
                    if name in ("on", "off", "toggle"):
                        move(k, "state/on", {"on": True, "off": False}.get(name, not state["state/on"]))
                    elif name in ("bri", "bri/on"):
                        move(k, "state/bri", int(params["bri"]))
                        if name == "bri/on":
                            move(k, "state/on", True)
                    elif name == "ct":
                        move(k, "state/ct", int(params["ct"]))
                threading.Timer(1.0, reported, (k,)).start()
                return 200, [{"success": {"id": int(time.monotonic() * 1000) % 100000 + 1}}]
            return error(400, "/" + "/".join(path), 6, "a command it is not offered")

    return error(404, "/" + "/".join(path), 3, "resource, /" + "/".join(path) + ", not available")


def reported(k):
    """A device's light as its reports say once a command moved it: a changed event on each
    light of the plan that is its sub-device, a plug switched off drawing nothing."""
    mac = mac_of(DEVICES[k][0])
    with LOCK:
        state = {name.split("/")[1]: value for name, value in LIGHTS[k].items()}
        lights = [rid for rid, r in PLAN["lights"].items() if r.get("uniqueid", "").startswith(mac + "-")]
        powers = [rid for rid, r in PLAN["sensors"].items() if r.get("uniqueid", "").startswith(mac + "-") and
                  r["type"] == "ZHAPower"]
    for rid in lights:
        changed("lights", rid, state)
    for rid in powers:
        if state.get("on") is False:
            changed("sensors", rid, {"power": 0})


def neighbors(k):
    """A router's table, or 404 with an empty body for one that keeps none, as p4 does."""
    if k not in TABLES:
        return 404, None

    # as p4 after a start: a table not read yet, the coordinator's for its first 20 s
    if time.monotonic() - START < 20 * (1 if k is None else 2):
        return 200, {"lastread": None, "neighbors": []}

    def record(other, relationship, lqi):
        ieee, nwk = (COORDINATOR, "0x0000") if other is None else DEVICES[other][:2]
        return {"lqi": lqi, "nwk": nwk, "relationship": relationship, "rxonwhenidle": KINDS[other] != "end device",
                "type": KINDS[other], "uniqueid": mac_of(ieee)}

    return 200, {"lastread": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - 40 * (k or 0) - 12)),
                 "neighbors": [record(*r) for r in TABLES[k]]}


def aps_events():
    """One go of made-up traffic, as p4 would send it: (seconds to wait, event)."""
    at = int((time.monotonic() - START) * 1000)
    k = random.choice([0, 1, 2, 3, 4, 4, 2])
    nwk = DEVICES[k][1]
    roll = random.random()
    cluster = random.choice(["0x0006", "0x0008", "0x0402", "0x0b04", "0x0702"])

    def event(e, src, dst, **more):
        late = more.pop("late", 0)
        return dict(sorted({"at": at + late, "cluster": cluster, "dst": dst, "e": e, "profile": "0x0104", "src": src,
                            "t": "event", **more}.items()))

    if roll < 0.08:
        return [(0.0, event("aps_req", "0x0000", "0x0000", ok=True, cluster="0x0031", profile="0x0000"))]
    if roll < 0.14:
        return [(0.0, event("aps_req", "0x0000", "0x0001", group=True, ok=True))]
    if roll < 0.22:
        # a request to a device not heard: its confirm, failed, seconds later
        return [(2.5, event("aps_req", "0x0000", DEVICES[5][1], ok=False))]
    if roll < 0.6:
        # a read and its answer: the answer comes first, the request's event once confirmed
        return [(0.02, event("aps_ind", nwk, "0x0000", lqi=random.randint(60, 230), late=45)),
                (0.08, event("aps_req", "0x0000", nwk, ok=True))]
    return [(0.0, event("aps_ind", nwk, "0x0000", lqi=random.randint(60, 230)))]


def ws_frame(text):
    data = text.encode()
    head = bytes([0x81, len(data)]) if len(data) < 126 else bytes([0x81, 126]) + struct.pack(">H", len(data))
    return head + data


def ws_read(conn):
    """The client's next text frame, masked as a client's are; None when none came yet."""
    try:
        head = conn.recv(2)
    except (socket.timeout, BlockingIOError):
        return None
    if len(head) < 2:
        raise ConnectionError
    length = head[1] & 0x7F
    if length == 126:
        length = struct.unpack(">H", conn.recv(2))[0]
    mask = conn.recv(4)
    data = bytearray(conn.recv(length))
    for i in range(len(data)):
        data[i] ^= mask[i % 4]
    if head[0] & 0x0F == 8:
        raise ConnectionError
    return data.decode(errors="replace")


class Handler(http.server.BaseHTTPRequestHandler):
    # kept alive, every answer of its length: Chrome keeps no HTTP/1.0 answer to ask again by its ETag
    protocol_version = "HTTP/1.1"

    def websocket(self):
        accept = base64.b64encode(hashlib.sha1((self.headers["Sec-WebSocket-Key"] +
                                                 "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        self.send_response(101)
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", accept)
        self.end_headers()
        self.wfile.flush()
        conn = self.connection
        conn.settimeout(0.05)
        wanted = False
        playing = []
        changes = queue.Queue()
        with LOCK:
            LISTENERS.append(changes)
        try:
            while True:
                while not changes.empty():
                    conn.sendall(ws_frame(json.dumps(changes.get(), separators=(",", ":"))))
                text = ws_read(conn)
                if text is not None:
                    try:
                        wanted = json.loads(text).get("aps") is True
                    except ValueError:
                        pass
                    playing.clear()
                if wanted and not playing:
                    time.sleep(random.uniform(0.15, 0.6))
                    playing = [(time.monotonic() + wait, e) for wait, e in aps_events()]
                for due, e in [q for q in playing if q[0] <= time.monotonic()]:
                    conn.sendall(ws_frame(json.dumps(e, separators=(",", ":"))))
                    playing.remove((due, e))
        except (ConnectionError, OSError):
            pass
        with LOCK:
            LISTENERS.remove(changes)
        self.close_connection = True

    def api(self, method):
        length = int(self.headers.get("Content-Length") or 0)
        body = None
        if length:
            try:
                body = json.loads(self.rfile.read(length))
            except ValueError:
                body = None
        status, json_answer = rest(method, self.path.split("?", 1)[0].strip("/").split("/"), body)
        self.answer(status, b"" if json_answer is None else json.dumps(json_answer, separators=(",", ":")).encode(),
                    "application/json")

    def do_PUT(self):
        self.api("PUT")

    def do_POST(self):
        self.api("POST")

    def do_DELETE(self):
        self.api("DELETE")

    def answer(self, status, body, kind, etag=None):
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-cache")
        if etag:
            self.send_header("ETag", etag)
        self.send_header("Content-Security-Policy", "default-src 'self'; connect-src 'self'; img-src 'self' data:")
        self.end_headers()
        self.wfile.write(body)

    def answer_file(self, body, kind):
        """A file as p4 sends one: its SHA-1 the ETag, 304 to a client that names it."""
        etag = '"' + hashlib.sha1(body).hexdigest() + '"'
        if etag in [t.strip() for t in self.headers.get("If-None-Match", "").split(",")]:
            self.send_response(304)
            self.send_header("ETag", etag)
            self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            return
        self.answer(200, body, kind, etag)

    def do_GET(self):
        path, _, query = self.path.partition("?")

        parts = path.strip("/").split("/")
        if len(parts) == 5 and parts[0] == "api" and parts[1] == KEY and parts[2] == "graphics":
            name = parts[3] + "/" + parts[4]
            style = urllib.parse.parse_qs(query).get("style", [""])[0]
            roots = ([GRAPHICS / "styles" / style] if STYLE_NAME.fullmatch(style) else []) + [GRAPHICS, EXAMPLES]
            file = next((r / (name + ".grph") for r in roots if (r / (name + ".grph")).is_file()), GRAPHICS / "-")
            if GRAPHIC_NAME.fullmatch(name) and file.is_file():
                self.answer_file(file.read_bytes(), "application/octet-stream")
            else:
                self.answer(404, b"", "application/json")
            return

        if path.startswith("/api/"):
            self.api("GET")
            return

        if path == "/" and self.headers.get("Upgrade", "").lower() == "websocket":
            self.websocket()
            return

        if path == "/stats":
            if self.headers.get("Upgrade", "").lower() == "websocket":
                self.answer(400, b"", "text/plain")
            else:
                self.answer(200, json.dumps(snapshot(), separators=(",", ":")).encode(), "application/json")
            return

        file = (ROOT / ("index.html" if path == "/" else path.lstrip("/"))).resolve()

        if ROOT not in file.parents or not file.is_file() or file.suffix not in TYPES:
            self.answer(404, b"", "text/plain")
            return

        self.answer_file(file.read_bytes(), TYPES[file.suffix])

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=3701)
    parser.add_argument("--bind", default="127.0.0.1")
    args = parser.parse_args()
    server = http.server.ThreadingHTTPServer((args.bind, args.port), Handler)
    threading.Thread(target=plan_weather, daemon=True).start()
    print(f"http://{args.bind}:{args.port}/", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
