#!/usr/bin/env python3
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

"""The web app's page with sample values, before p4 serves it (docs/internals/webapp-plan.md).

  python3 -I test/tools/webapp_preview.py [--port 3701] [--bind 127.0.0.1]

Serves webapp/ and GET /stats, a snapshot that changes each second. It takes no
WebSocket, so the page falls back to polling, as it does behind a proxy that does not
pass the upgrade. The devices and figures are made up: nothing of the bench is in it.
"""

import argparse
import http.server
import json
import math
import pathlib
import time

ROOT = pathlib.Path(__file__).resolve().parents[2] / "webapp"
TYPES = {".html": "text/html; charset=utf-8", ".css": "text/css; charset=utf-8", ".js": "text/javascript; charset=utf-8"}
START = time.monotonic()

DEVICES = [
    ("0x00124b0000a1b2c3", "0x1a2b", "LUMI", "lumi.weather", "done", 7),
    ("0x000b57fffe000001", "0x3c4d", "IKEA of Sweden", "TRADFRI control outlet", "done", 9),
    ("0x000b57fffe000002", "0x5e6f", "IKEA of Sweden", "TRADFRI bulb GU10 WS 400lm", "done", 14),
    ("0x000b57fffe000003", "0x7081", "IKEA of Sweden", "TRADFRI bulb E14 W op/ch 400lm", "done", 12),
    ("0x10bda3fffe000004", "0x92a3", "LEDVANCE", "PLUG EU EM T", "done", 11),
    ("0x10bda3fffe000005", "0xb4c5", "", "", "simple descriptor", 0),
]


def values(k, t, wave):
    """Each sub-device's values, as p4 sends those it heard: a sensor below zero, a
    plug's energy, lights, and a device not heard from yet."""
    return [
        [[["state/temperature", -350 + int(40 * wave)], ["config/battery", 87]],
         [["state/humidity", 8120], ["config/battery", 87]], [["state/pressure", 1009]]],
        [[["state/on", True]]],
        [[["state/on", True], ["state/bri", 203], ["state/ct", 370]]],
        [[["state/on", False], ["state/bri", 1]]],
        [[["state/on", True]], [["state/current", 412], ["state/power", int(92 + 8 * wave)], ["state/voltage", 231]],
         [["state/consumption", 18_342 + t // 60000]]],
        [],
    ][k]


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
               for k, (i, a, m, mo, s, n) in enumerate(DEVICES)]
    status = {"network": {"channel": 12, "pan": "0x4237", "state": "up"},
              "process": {"resident": int(41_000_000 + 600_000 * wave), "residentPeak": 43_118_592},
              "version": "0.1.0 (sample)"}
    return {"devices": devices, "kind": "snapshot", "sources": sources, "status": status, "t": t}


class Handler(http.server.BaseHTTPRequestHandler):
    def answer(self, status, body, kind):
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-cache")
        self.send_header("Content-Security-Policy", "default-src 'self'; connect-src 'self'")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path = self.path.split("?", 1)[0]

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

        self.answer(200, file.read_bytes(), TYPES[file.suffix])

    def log_message(self, *args):
        pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=3701)
    parser.add_argument("--bind", default="127.0.0.1")
    args = parser.parse_args()
    server = http.server.ThreadingHTTPServer((args.bind, args.port), Handler)
    print(f"http://{args.bind}:{args.port}/", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
