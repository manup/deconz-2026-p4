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
deCONZ v2's options; and it serves the web app's page from --http-root, octet for
octet as webapp/ holds it, and its stats, by GET and pushed each second over a WebSocket,
on the REST API's port, which answers in deCONZ v2's shape beside them. From a root the
suite writes it serves a file by its type, a directory's index and an edit at once with
a new tag, and never a file outside the root, through a link or a path's .., a hidden
one, a listing, a pipe or a file past its size; /stats, /description.xml and /api stay
its own though the root holds files of their names, asked for in any case or escaped.
Without a root, or with one that holds the data directory, it warns, answers a page 404
and the REST API all the same. A kept device's place on the map, put by PUT …/position,
is in zll.db's device_gui after the stop and read back by the next run; and a kept device
deleted by DELETE /devices/<uniqueid> leaves no row behind.

Every run that starts the process names a data directory of the suite's own, --dev=none,
and its web app and graphic files: the process never touches the bench's zll.db, an RCP
or an installed tree from a suite. Its port is off, but in the one scenario that serves it,
on loopback at a free port; a later option wins, so the deconz_v2_options scenario's --http-port is
overridden.

Usage: process_test.py <deconz executable> <scratch directory> <scenario>
"""

import base64
import hashlib
import os
import pathlib
import shutil
import signal
import socket
import sqlite3
import json
import subprocess
import sys
import time
import urllib.error
import urllib.request

RUN_TIMEOUT_S = 5


TREE = pathlib.Path(__file__).resolve().parents[2]
WEBAPP = TREE / "webapp"
FILE_BYTES_MAX = 64 * 1024 * 1024


def safe_args(scratch, http_port=0, http_root=WEBAPP):
    return [f"--appdata={scratch}", "--dev=none", f"--http-port={http_port}", "--http-listen=127.0.0.1",
            f"--http-root={http_root}", f"--graphics-root={TREE / 'graphics'}"]


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def check_webapp(port):
    """The page and a module as webapp/ holds them, each with its type and tag."""
    for path, file, kind in (("/", "index.html", "text/html"), ("/js/main.js", "js/main.js", "text/javascript")):
        with urllib.request.urlopen(f"http://127.0.0.1:{port}{path}", timeout=RUN_TIMEOUT_S) as answer:
            body = answer.read()

            if (answer.status != 200 or not answer.headers["Content-Type"].startswith(kind) or
                    not answer.headers["ETag"] or not answer.headers["Content-Security-Policy"] or
                    answer.headers["Access-Control-Allow-Origin"]):
                print(f"{path}: {answer.status} {answer.headers}")
                return 1

            if body != (WEBAPP / file).read_bytes():
                print(f"{path}: not the octets of webapp/{file}")
                return 1

    # the stats: every source asked has answered, the network is none with --dev=none
    with urllib.request.urlopen(f"http://127.0.0.1:{port}/stats", timeout=RUN_TIMEOUT_S) as answer:
        stats = json.loads(answer.read())
        sources = {source["source"]: source["answered"] for source in stats["sources"]}

        if (stats["kind"] != "snapshot" or stats["status"]["network"]["state"] != "none" or
                sources.get("store") is not True or sources.get("http") is not True or "zigbee" in sources or
                stats["status"]["process"]["resident"] <= 0):
            print(f"/stats: {stats['status']} {sources}")
            return 1

    return 0


def check_api(port):
    """The REST API beside the page: a key not known, refused in deCONZ v2's shape with its
    CORS origin and no page's policy."""
    try:
        urllib.request.urlopen(f"http://127.0.0.1:{port}/api/0000000000/devices", timeout=RUN_TIMEOUT_S)
        print("/api: a key not known answered")
        return 1
    except urllib.error.HTTPError as answer:
        body = json.loads(answer.read())

        if (answer.code != 403 or body[0]["error"]["type"] != 1 or answer.headers["Access-Control-Allow-Origin"] != "*"
                or answer.headers["Content-Security-Policy"]):
            print(f"/api: {answer.code} {body} {answer.headers}")
            return 1

    return 0


def ws_frame(sock):
    """One whole frame from p4: its opcode and payload. p4's frames are not masked."""
    def take(count):
        octets = b""

        while len(octets) < count:
            part = sock.recv(count - len(octets))

            if not part:
                raise ConnectionError("closed")

            octets += part

        return octets

    first, second = take(2)
    length = second & 0x7F

    if length == 126:
        length = int.from_bytes(take(2), "big")
    elif length == 127:
        length = int.from_bytes(take(8), "big")

    return first & 0x0F, take(length)


def check_description(port):
    """/description.xml at its own site: 404 while no bridge id is known, as with no network
    and none kept."""
    try:
        urllib.request.urlopen(f"http://127.0.0.1:{port}/description.xml", timeout=RUN_TIMEOUT_S)
        print("/description.xml: answered without a bridge id")
        return 1
    except urllib.error.HTTPError as answer:
        if answer.code != 404:
            print(f"/description.xml: {answer.code}")
            return 1

    return 0


def check_socket(port):
    """/stats as a WebSocket: the handshake's answer as RFC 6455 asks, a snapshot within
    1.5 s and the next a second later, a close given back."""
    key = base64.b64encode(os.urandom(16)).decode()
    accept = base64.b64encode(hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()

    with socket.create_connection(("127.0.0.1", port), timeout=RUN_TIMEOUT_S) as sock:
        sock.sendall((f"GET /stats HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nUpgrade: websocket\r\n"
                      f"Connection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        head = b""

        while b"\r\n\r\n" not in head:
            head += sock.recv(1)

        if not head.startswith(b"HTTP/1.1 101 ") or f"Sec-WebSocket-Accept: {accept}\r\n".encode() not in head:
            print(f"/stats upgrade: {head!r}")
            return 1

        sock.settimeout(1.5)
        began = time.monotonic()
        snapshots = []

        while len(snapshots) < 2:
            opcode, payload = ws_frame(sock)

            if opcode == 0x1:
                snapshots.append((time.monotonic() - began, json.loads(payload)))

        (first_at, first), (second_at, second) = snapshots

        if first["kind"] != "snapshot" or second["t"] - first["t"] < 900 or second_at - first_at < 0.8:
            print(f"/stats frames: at {first_at:.2f} s t {first['t']}, at {second_at:.2f} s t {second['t']}")
            return 1

        # a close, masked as a client's frames are, given back with its code
        mask = os.urandom(4)
        sock.sendall(bytes([0x88, 0x82]) + mask + bytes(a ^ b for a, b in zip(b"\x03\xe8", mask)))

        while True:
            opcode, payload = ws_frame(sock)

            if opcode == 0x8:
                break

        if payload != b"\x03\xe8":
            print(f"/stats close: {payload!r}")
            return 1

    return 0


def check_stop(executable, scratch, sig, extra, http_port=0):
    shutil.rmtree(scratch, ignore_errors=True)
    proc = subprocess.Popen([executable] + extra + safe_args(scratch, http_port), stderr=subprocess.PIPE, text=True)
    lines = []

    failed = 0

    for line in proc.stderr:
        lines.append(line)

        if " running" in line:
            if http_port:
                failed = (check_webapp(http_port) or check_socket(http_port) or check_api(http_port)
                          or check_description(http_port))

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

    # the suites listen on the loopback, where no client of the LAN reaches SSDP's answer
    if http_port and "no SSDP: the REST API listens on the loopback" not in output:
        print("SSDP not left off on the loopback")
        return 1

    if not (pathlib.Path(scratch) / "zll.db").is_file():
        print("no zll.db in the data directory given")
        return 1

    return failed


# deCONZ v2's rows of the bench's LEDVANCE plug, kept with its descriptors and names
PLUG_ROWS = """
CREATE TABLE devices (id INTEGER PRIMARY KEY, mac TEXT UNIQUE, timestamp INTEGER NOT NULL, nwk INTEGER);
CREATE TABLE device_descriptors ( id INTEGER PRIMARY KEY, device_id INTEGER REFERENCES devices(id) ON DELETE CASCADE,
    flags INTEGER NOT NULL DEFAULT 0, endpoint INTEGER NOT NULL, type INTEGER NOT NULL, data BLOB NOT NULL,
    timestamp INTEGER NOT NULL);
CREATE TABLE sub_devices ( id INTEGER PRIMARY KEY, uniqueid TEXT NOT NULL, device_id INTEGER REFERENCES devices(id)
    ON DELETE CASCADE, timestamp INTEGER NOT NULL, UNIQUE(uniqueid) ON CONFLICT IGNORE);
CREATE TABLE resource_items ( sub_device_id TEXT REFERENCES sub_devices(id) ON DELETE CASCADE, item STRING NOT NULL,
    value NOT NULL, source STRING NOT NULL, timestamp INTEGER NOT NULL, PRIMARY KEY (sub_device_id, item) ON CONFLICT
    REPLACE);
INSERT INTO devices (id, mac, timestamp, nwk) VALUES (5, 'f0:d1:b8:be:24:0a:d5:6a', 1794676427, 46861);
INSERT INTO device_descriptors (device_id, endpoint, type, data, timestamp) VALUES
    (5, 0, 2, X'01408E89114A9401002A940100', 1794676427),
    (5, 1, 4, X'0104010A01010A00000300040005000600050B040B020710FC07FC041900000401040604', 1794676427);
INSERT INTO sub_devices (id, uniqueid, device_id, timestamp) VALUES (2, 'f0:d1:b8:be:24:0a:d5:6a-01', 5, 1794676427);
INSERT INTO resource_items (sub_device_id, item, value, source, timestamp) VALUES
    (2, 'attr/manufacturername', 'LEDVANCE', 'dev', 1794676427), (2, 'attr/modelid', 'PLUG EU EM T', 'dev', 1794676427);
"""


def ask(port, method, path, body=None):
    """The answer's status and JSON, an error's too."""
    data = None if body is None else json.dumps(body).encode()
    request = urllib.request.Request(f"http://127.0.0.1:{port}{path}", method=method, data=data)

    try:
        with urllib.request.urlopen(request, timeout=RUN_TIMEOUT_S) as answer:
            return answer.status, json.loads(answer.read())
    except urllib.error.HTTPError as answer:
        return answer.code, json.loads(answer.read() or b"null")


def run_until_stopped(executable, scratch, port, during, http_root=WEBAPP, lines=None):
    """One run on scratch: during(port) once it is running, then SIGTERM; its result, or None
    when the run did not stop with exit 0. The log up to the start in lines, when given."""
    proc = subprocess.Popen([executable] + safe_args(scratch, port, http_root), stderr=subprocess.PIPE, text=True)
    result = None

    for line in proc.stderr:
        if lines is not None:
            lines.append(line)

        if " running" in line:
            result = during(port)
            break

    proc.send_signal(signal.SIGTERM)

    try:
        _, rest = proc.communicate(timeout=RUN_TIMEOUT_S)
    except subprocess.TimeoutExpired:
        proc.kill()
        return None

    if proc.returncode != 0:
        sys.stderr.write(rest)
        return None

    return result


def check_pins(executable, scratch):
    """The plug pinned by PUT …/position in one run, its device_gui row after the stop, and
    its place read back by the next."""
    shutil.rmtree(scratch, ignore_errors=True)
    pathlib.Path(scratch).mkdir(parents=True)
    db = sqlite3.connect(pathlib.Path(scratch) / "zll.db")
    db.executescript(PLUG_ROWS)
    db.commit()
    db.close()
    port = free_port()
    position = "/devices/f0:d1:b8:be:24:0a:d5:6a/position"
    key = {}

    def pin(port):
        _, made = ask(port, "POST", "/api", {"devicetype": "process-test"})
        key["key"] = made[0]["success"]["username"]
        return ask(port, "GET", f"/api/{key['key']}{position}"), ask(port, "PUT", f"/api/{key['key']}{position}",
                                                                     {"x": -240, "y": 75})

    first = run_until_stopped(executable, scratch, port, pin)

    if first != ((200, {"pinned": False}), (200, [{"success": {position: {"pinned": True, "x": -240, "y": 75}}}])):
        print(f"the first run: {first}")
        return 1

    db = sqlite3.connect(pathlib.Path(scratch) / "zll.db")
    rows = db.execute("SELECT flags, scene_x, scene_y FROM device_gui JOIN devices ON devices.id = device_id "
                      "WHERE mac = 'f0:d1:b8:be:24:0a:d5:6a'").fetchall()
    db.close()

    if rows != [(1, -240.0, 75.0)]:
        print(f"device_gui after the stop: {rows}")
        return 1

    second = run_until_stopped(executable, scratch, port, lambda port: ask(port, "GET", f"/api/{key['key']}{position}"))

    if second != (200, {"pinned": True, "x": -240, "y": 75}):
        print(f"the second run: {second}")
        return 1

    return 0


def check_delete(executable, scratch):
    """The plug deleted by DELETE /devices/<uniqueid>: gone from /devices at once, its rows
    gone from zll.db after the stop, and not back in the next run; a device no one knows
    resource not available."""
    shutil.rmtree(scratch, ignore_errors=True)
    pathlib.Path(scratch).mkdir(parents=True)
    db = sqlite3.connect(pathlib.Path(scratch) / "zll.db")
    db.executescript(PLUG_ROWS)
    db.commit()
    db.close()
    port = free_port()
    device = "/devices/f0:d1:b8:be:24:0a:d5:6a"
    key = {}

    def delete(port):
        _, made = ask(port, "POST", "/api", {"devicetype": "process-test"})
        key["key"] = made[0]["success"]["username"]
        k = key["key"]
        return (ask(port, "GET", f"/api/{k}/devices"), ask(port, "DELETE", f"/api/{k}{device}"),
                ask(port, "GET", f"/api/{k}/devices"), ask(port, "DELETE", f"/api/{k}/devices/00:21:2e:ff:ff:00:00:99")[0])

    first = run_until_stopped(executable, scratch, port, delete)

    if first != ((200, ["f0:d1:b8:be:24:0a:d5:6a"]), (200, [{"success": {"id": "f0:d1:b8:be:24:0a:d5:6a"}}]),
                 (200, []), 404):
        print(f"the first run: {first}")
        return 1

    db = sqlite3.connect(pathlib.Path(scratch) / "zll.db")
    rows = [db.execute(f"SELECT count(*) FROM {table}").fetchone()[0]
            for table in ("devices", "device_descriptors", "sub_devices", "resource_items")]
    db.close()

    if rows != [0, 0, 0, 0]:
        print(f"rows after the stop: {rows}")
        return 1

    second = run_until_stopped(executable, scratch, port, lambda port: ask(port, "GET", f"/api/{key['key']}/devices"))

    if second != (200, []):
        print(f"the second run: {second}")
        return 1

    return 0


def raw_get(port, target, method="GET", fields=""):
    """A request written as it is, so no client tidies its path: the status, the fields by
    their lower-case names, and the body."""
    with socket.create_connection(("127.0.0.1", port), timeout=RUN_TIMEOUT_S) as sock:
        sock.sendall(f"{method} {target} HTTP/1.1\r\nHost: p4\r\nConnection: close\r\n{fields}\r\n".encode("latin-1"))
        data = b""

        while True:
            part = sock.recv(65536)

            if not part:
                break

            data += part

    head, _, body = data.partition(b"\r\n\r\n")
    lines = head.decode("latin-1").split("\r\n")
    found = dict(line.split(": ", 1) for line in lines[1:])
    return int(lines[0].split()[1]), {name.lower(): value for name, value in found.items()}, body


def write_root(scratch):
    """A web root beside a secret: files of the types served, a directory with an index and
    one without, links in and out, hidden files, a pipe, files at and past the size served,
    and files named as p4's own paths."""
    root = pathlib.Path(scratch) / "root"
    (root / "js").mkdir(parents=True)
    (root / "docs").mkdir()
    (root / "empty").mkdir()
    (root / "api").mkdir()
    (root / ".git").mkdir()
    (pathlib.Path(scratch) / "outside").mkdir()
    (pathlib.Path(scratch) / "secret.txt").write_bytes(b"secret")
    (pathlib.Path(scratch) / "outside" / "index.html").write_bytes(b"secret")
    (root / "index.html").write_bytes(b"<!doctype html><title>mine</title>")
    (root / "js" / "app.js").write_bytes(b"export const a = 1;")
    (root / "docs" / "index.html").write_bytes(b"docs")
    (root / "logo.png").write_bytes(b"\x89PNG")
    (root / "font.woff2").write_bytes(b"wOF2")
    (root / "app.wasm").write_bytes(b"\0asm")
    (root / "data.bin").write_bytes(b"octets")
    (root / ".env").write_bytes(b"secret")
    (root / ".git" / "config").write_bytes(b"secret")
    (root / "stats").write_bytes(b"shadowed")
    (root / "description.xml").write_bytes(b"shadowed")
    (root / "api" / "config").write_bytes(b"shadowed")
    (root / "inside.js").symlink_to("js/app.js")
    (root / "outside.txt").symlink_to("../secret.txt")
    (root / "absolute.txt").symlink_to(pathlib.Path(scratch).resolve() / "secret.txt")
    (root / "away").symlink_to(pathlib.Path(scratch).resolve() / "outside")
    (root / "hidden.txt").symlink_to(".env")
    os.mkfifo(root / "pipe")

    with open(root / "edge.bin", "wb") as edge:
        edge.truncate(FILE_BYTES_MAX)

    with open(root / "past.bin", "wb") as past:
        past.truncate(FILE_BYTES_MAX + 1)

    return root


def check_root_files(port, root):
    """What the root serves, and what it never does."""
    failed = []

    def expect(target, status, body=None, kind=None, method="GET"):
        got, fields, octets = raw_get(port, target, method)

        if got != status or (body is not None and octets != body) or (kind and fields.get("content-type") != kind):
            failed.append(f"{method} {target}: {got} {fields.get('content-type')} {octets[:40]!r}")

        return fields

    fields = expect("/", 200, b"<!doctype html><title>mine</title>", "text/html; charset=utf-8")

    if fields.get("cache-control") != "no-cache" or not fields.get("etag") or not fields.get("content-security-policy"):
        failed.append(f"/: {fields}")

    expect("/js/app.js", 200, b"export const a = 1;", "text/javascript; charset=utf-8")
    expect("/logo.png", 200, b"\x89PNG", "image/png")
    expect("/font.woff2", 200, b"wOF2", "font/woff2")
    expect("/app.wasm", 200, b"\0asm", "application/wasm")
    expect("/data.bin", 200, b"octets", "application/octet-stream")
    expect("/docs/", 200, b"docs", "text/html; charset=utf-8")
    expect("/docs", 200, b"docs")
    expect("/inside.js", 200, b"export const a = 1;", "text/javascript; charset=utf-8")
    expect("/edge.bin", 200, b"", method="HEAD")

    for target in ("/empty/", "/empty", "/outside.txt", "/absolute.txt", "/away/", "/away/index.html", "/hidden.txt",
                   "/.env", "/.git/config", "/%2egit/config", "/pipe", "/past.bin", "/nothing.js",
                   "/../secret.txt", "/js/../../secret.txt", "/%2e%2e/secret.txt", "/js/..%2f..%2fsecret.txt",
                   "//etc/passwd", "/js/%5c..%5c..%5csecret.txt", "/index.html%00.js", "/js\\..\\..\\secret.txt"):
        expect(target, 404)

    if raw_get(port, "/edge.bin", "HEAD")[1].get("content-length") != str(FILE_BYTES_MAX):
        failed.append("/edge.bin: not its length")

    for target in ("/stats", "/description.xml", "/api/config", "/Stats", "/stat%73", "/Description.xml",
                   "/description%2Exml", "/API/config", "/%61pi/config", "/api%2Fconfig"):
        if b"shadowed" in raw_get(port, target)[2]:
            failed.append(f"{target}: the root's file, not p4's own")

    # an edit at once, in place and of the same size, its tag new
    _, before, _ = raw_get(port, "/js/app.js")
    (root / "js" / "app.js").write_bytes(b"export const a = 2;")
    stat = os.stat(root / "js" / "app.js")
    os.utime(root / "js" / "app.js", ns=(stat.st_atime_ns, stat.st_mtime_ns + 1_000_000_000))
    got, after, octets = raw_get(port, "/js/app.js", fields=f"If-None-Match: {before['etag']}\r\n")

    if got != 200 or octets != b"export const a = 2;" or after["etag"] == before["etag"]:
        failed.append(f"an edit: {got} {octets!r} {before['etag']} {after.get('etag')}")

    if raw_get(port, "/js/app.js", fields=f"If-None-Match: {after['etag']}\r\n")[0] != 304:
        failed.append("no 304 for the tag the client has")

    for line in failed:
        print(line)

    return len(failed)


def check_root(executable, scratch):
    """A root of the suite's own, served while it runs."""
    shutil.rmtree(scratch, ignore_errors=True)
    root = write_root(scratch)
    result = run_until_stopped(executable, scratch, free_port(), lambda port: check_root_files(port, root), root)

    if result is None:
        print("the run did not stop with exit 0")
        return 1

    return result


def check_no_root(executable, scratch):
    """A root not there, and one holding the data directory: warned of by its option, a page
    404, the REST API all the same."""
    shutil.rmtree(scratch, ignore_errors=True)
    lines = []
    result = run_until_stopped(executable, scratch, free_port(),
                               lambda port: (raw_get(port, "/")[0], raw_get(port, "/index.html")[0],
                                             raw_get(port, "/api/config")[0]),
                               pathlib.Path(scratch) / "nothing", lines)

    if result != (404, 404, 200):
        print(f"answers: {result}")
        return 1

    if not any("no web app in " in line and "name one with --http-root" in line for line in lines):
        print("no warning naming --http-root")
        return 1

    # a root that holds the data directory would serve zll.db: not served at all
    lines = []
    result = run_until_stopped(executable, scratch, free_port(),
                               lambda port: (raw_get(port, "/zll.db")[0], raw_get(port, "/api/config")[0]),
                               pathlib.Path(scratch).parent, lines)

    if result != (404, 200) or not any("which holds the data directory" in line for line in lines):
        print(f"a root holding the data directory: {result}")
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

    if scenario == "deconz_v2_options":
        return check_stop(executable, scratch, signal.SIGTERM,
                          ["-platform", "minimal", "--http-port=80", "--ws-port=443", "--dbg-info=1"])

    if scenario == "webapp":
        return check_stop(executable, scratch, signal.SIGTERM, [], free_port())

    if scenario == "root":
        return check_root(executable, scratch)

    if scenario == "noroot":
        return check_no_root(executable, scratch)

    if scenario == "pins":
        return check_pins(executable, scratch)

    if scenario == "delete":
        return check_delete(executable, scratch)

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
