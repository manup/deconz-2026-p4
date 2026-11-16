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
option it does not know, or a channel out of range, with exit 2; and it accepts
legacy deCONZ's options.

Every run that starts the process names a data directory of the suite's own and
--dev=none: the process never touches the bench's zll.db or a stick from a suite.

Usage: process_test.py <deconz executable> <scratch directory> <scenario>
"""

import os
import pathlib
import shutil
import signal
import subprocess
import sys

RUN_TIMEOUT_S = 5


def safe_args(scratch):
    return [f"--appdata={scratch}", "--dev=none"]


def check_stop(executable, scratch, sig, extra):
    shutil.rmtree(scratch, ignore_errors=True)
    proc = subprocess.Popen([executable] + extra + safe_args(scratch), stderr=subprocess.PIPE, text=True)
    lines = []

    for line in proc.stderr:
        lines.append(line)

        if " running" in line:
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

    return 0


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
