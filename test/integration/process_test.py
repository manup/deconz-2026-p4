#!/usr/bin/env python3
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

"""The process as a whole (src/app/main.c, src/app/args.c, src/platform/pl_posix.c):
it runs until a stop signal, then stops in order and exits 0, its database made in
the data directory it was given; it answers --help and --version; it refuses an
option it does not know, or a channel out of range, with exit 2; it accepts
legacy deCONZ's options; and it serves the web app's page, octet for octet as webapp/
holds it, and its stats.

Every run that starts the process names a data directory of the suite's own and
--dev=none: the process never touches the bench's zll.db or an RCP from a suite. Its
web app is off, but in the one scenario that serves it, on loopback at a free port.

Usage: process_test.py <deconz executable> <scratch directory> <scenario>
"""

import os
import pathlib
import shutil
import signal
import socket
import json
import subprocess
import sys
import urllib.request

RUN_TIMEOUT_S = 5


WEBAPP = pathlib.Path(__file__).resolve().parents[2] / "webapp"


def safe_args(scratch, webapp_port=0):
    return [f"--appdata={scratch}", "--dev=none", f"--webapp-port={webapp_port}", "--webapp-listen=127.0.0.1"]


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def check_webapp(port):
    """The page and a module as webapp/ holds them, each with its type and tag."""
    for path, file, kind in (("/", "index.html", "text/html"), ("/js/main.js", "js/main.js", "text/javascript")):
        with urllib.request.urlopen(f"http://127.0.0.1:{port}{path}", timeout=RUN_TIMEOUT_S) as answer:
            body = answer.read()

            if answer.status != 200 or not answer.headers["Content-Type"].startswith(kind) or not answer.headers["ETag"]:
                print(f"{path}: {answer.status} {answer.headers['Content-Type']}")
                return 1

            if body != (WEBAPP / file).read_bytes():
                print(f"{path}: not the octets of webapp/{file}")
                return 1

    # the stats: every source asked has answered, the network is none with --dev=none
    with urllib.request.urlopen(f"http://127.0.0.1:{port}/stats", timeout=RUN_TIMEOUT_S) as answer:
        stats = json.loads(answer.read())
        sources = {source["source"]: source["answered"] for source in stats["sources"]}

        if (stats["kind"] != "snapshot" or stats["status"]["network"]["state"] != "none" or
                sources.get("store") is not True or sources.get("http") is not True or "net" in sources or
                stats["status"]["process"]["resident"] <= 0):
            print(f"/stats: {stats['status']} {sources}")
            return 1

    return 0


def check_stop(executable, scratch, sig, extra, webapp_port=0):
    shutil.rmtree(scratch, ignore_errors=True)
    proc = subprocess.Popen([executable] + extra + safe_args(scratch, webapp_port), stderr=subprocess.PIPE, text=True)
    lines = []

    failed = 0

    for line in proc.stderr:
        lines.append(line)

        if " running" in line:
            if webapp_port:
                failed = check_webapp(webapp_port)

            proc.send_signal(sig)
            break

    try:
        _, rest = proc.communicate(timeout=RUN_TIMEOUT_S)
    except subprocess.TimeoutExpired:
        proc.kill()
        print("the process did not stop after the signal")
        return 1

    lines.append(rest)
    output = "".join(lines)
    sys.stderr.write(output)

    if proc.returncode != 0:
        print(f"exit code {proc.returncode}, expected 0")
        return 1

    if " stopped\n" not in output:
        print("no 'stopped' line: the supervisor did not finish its stop")
        return 1

    if not (pathlib.Path(scratch) / "zll.db").is_file():
        print("no zll.db in the data directory given")
        return 1

    return failed


def check_exit(executable, args, code, starts_with):
    proc = subprocess.run([executable] + args, capture_output=True, text=True, timeout=RUN_TIMEOUT_S)

    if proc.returncode != code or not proc.stderr.startswith(starts_with):
        print(f"exit code {proc.returncode} and {proc.stderr[:40]!r}, expected {code} and {starts_with!r}")
        return 1

    return 0


def main():
    executable, scratch, scenario = sys.argv[1], sys.argv[2], sys.argv[3]

    if scenario == "sigterm":
        return check_stop(executable, scratch, signal.SIGTERM, [])

    if scenario == "sigint":
        return check_stop(executable, scratch, signal.SIGINT, [])

    if scenario == "legacy":
        return check_stop(executable, scratch, signal.SIGTERM,
                          ["-platform", "minimal", "--http-port=80", "--ws-port=443", "--dbg-info=1"])

    if scenario == "webapp":
        return check_stop(executable, scratch, signal.SIGTERM, [], free_port())

    if scenario == "unknown":
        return check_exit(executable, ["unknown-argument"] + safe_args(scratch), 2, "deconz: option not known")

    if scenario == "channel":
        return check_exit(executable, ["--channel=27"] + safe_args(scratch), 2, "deconz: option not known")

    if scenario == "help":
        return check_exit(executable, ["--help"], 0, "usage:")

    if scenario == "version":
        return check_exit(executable, ["--version"], 0, "deCONZ prototype 4")

    print(f"unknown scenario {scenario}")
    return 2


if __name__ == "__main__":
    sys.exit(main())
