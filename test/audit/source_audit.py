#!/usr/bin/env python3
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

"""The source audit: the coding rules a machine can check, over every C file in src/
and tools/vgor/, and, for the rules marked *, in test/. Fails with one line per finding.

  include   outside src/platform/, a <...> include other than <stdint.h>
  call      a C library function or allocator called outside src/platform/
  ternary*  the conditional operator
  step*     a ++ or -- inside an expression, an index or an argument among them: one only
            as a statement of its own or a for loop's step
  license*  the file does not start with the license block
  layer     a layer includes a header of a layer above it, or a directory of src/ is
            in no rank
  peer      a layer includes a header of a peer, a layer of its own rank
  seam      a header of SEAMS is included anywhere but its seam
  inner     a module's inner header (<module>_inner.h), what the files of a module
            of several share, included outside its layer
  collision a header in src/ has the name of one in vendor/, or a function a src/
            header declares has the name of one a vendored header declares
  text      outside src/base/ and src/platform/, a loop that walks text to its
            terminator: text is a view or a DcText field (dc_str.h), written with
            U_SStream
  part      in tools/vgor/, a part includes a header of a part or a layer of src/ that
            VGOR_INCLUDES does not give it, or another part's inner header; its suites
            are held to the include and call rules too
"""

import pathlib
import re
import sys

ALLOWED_SYSTEM_HEADERS = {"stdint.h"}

FORBIDDEN_CALLS = {
    "malloc", "calloc", "realloc", "free", "alloca",
    "printf", "fprintf", "sprintf", "snprintf", "vsnprintf", "puts",
    "memcpy", "memset", "memcmp", "memmove", "strlen", "strcpy", "strncpy", "strcat", "strcmp",
    "exit", "abort", "atoi", "strtol",
}

# The layers in ranks, bottom up: a layer may include its own headers and those of the ranks
# below it, and none of a peer of its own rank. vendor/ headers are below every layer.
RANKS = [["base"], ["platform"], ["sun"], ["json"], ["log"], ["openssl"], ["tls", "crypto"], ["runtime"], ["http"], ["discovery"], ["graphics"], ["store"], ["zcl", "zdp"], ["model"], ["zigbee"], ["apsde"],
         ["js"], ["ddf"], ["api_path"], ["device", "zcl_server", "group", "zdp_mgmt_lqi", "schedule", "rule", "alarm"], ["api_state"], ["api_write"], ["core"],
         ["rest"], ["webapp"], ["app"]]
LAYERS = [layer for rank in RANKS for layer in rank]


def rank_of(layer):
    for index, rank in enumerate(RANKS):
        if layer in rank:
            return index

    return None

# A loop over text to its terminator, outside the layers that hold the text primitives.
TEXT_LAYERS = {"base", "platform"}
TEXT_WALKS = [
    re.compile(r"\b(for|while)\s*\(.*'\\0'"),
    re.compile(r"\bfor\s*\([^;]*;[^;]*\b\w+\[\w+(\s*[+-]\s*\w+)?\]\s*;"),
    re.compile(r"\bfor\s*\([^;]*;\s*\*\w+\s*;"),
    re.compile(r"\bwhile\s*\(\s*(\*\w+|\w+\[\w+(\s*[+-]\s*\w+)?\])\s*(&&|\))"),
]

# vgor's parts, each with what it may include besides its own headers: other parts of
# tools/vgor/src/ and, of src/, base and platform alone. vendor/ headers are below them all.
VGOR_INCLUDES = {
    "grph": {"base"},
    "jsjson": {"base", "platform"},
    "grph_text": {"grph", "jsjson", "base", "platform"},
    "library": {"grph", "base"},
    "font": {"base"},
    "raster": {"base", "platform"},
    "paint": {"pose", "raster", "font", "grph", "library", "base", "platform"},
    "pose": {"grph", "library", "jsjson", "base", "platform"},
    "png": {"base"},
    "place": {"pose", "paint", "grph", "library", "raster", "font", "base"},
    "vgor": {"grph", "grph_text", "library", "pose", "raster", "font", "paint", "place", "png", "base", "platform"},
}
VGOR_P4_LAYERS = {"base", "platform"}

# A vendored library reached through one seam only: its header, and the one file allowed it.
SEAMS = {"sqlite3.h": "src/store/sql.c"}

LICENSE_FIRST_LINES = [
    "/*",
    " * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.",
    " * All rights reserved.",
]


def strip_comments_and_strings(text):
    """Blanks comments, string and character literals, keeping line numbers."""
    out = []
    i = 0
    n = len(text)

    while i < n:
        c = text[i]

        if text.startswith("/*", i):
            end = text.find("*/", i + 2) + 2

            if end < 2:
                end = n

            out.append(re.sub(r"[^\n]", " ", text[i:end]))
            i = end
        elif text.startswith("//", i):
            end = text.find("\n", i)

            if end < 0:
                end = n

            out.append(" " * (end - i))
            i = end
        elif c == '"' or c == "'":
            j = i + 1

            while j < n and text[j] != c:
                if text[j] == "\\":
                    j += 1

                j += 1

            out.append(c + " " * (j - i - 1) + c)
            i = j + 1
        else:
            out.append(c)
            i += 1

    return "".join(out)


def vendor_names(root):
    """(header file names, function names) the vendored headers declare."""
    headers = set()
    functions = set()

    for path in (root / "vendor").rglob("*.h"):
        headers.add(path.name)
        code = strip_comments_and_strings(path.read_text(errors="replace"))
        functions.update(re.findall(r"\b([A-Za-z]\w*_\w+)\s*\(", code))

    return headers, functions


def audit_collisions(root, findings):
    headers, functions = vendor_names(root)

    for path in sorted((root / "src").rglob("*.h")):
        rel = path.relative_to(root)

        if path.name in headers:
            findings.append(f"{rel}:1: collision: vendor/ has a header of this name too")

        code = strip_comments_and_strings(path.read_text())

        for number, line in enumerate(code.splitlines(), start=1):
            declared = re.match(r"^[A-Za-z][\w\s\*]*?\b([A-Za-z]\w*_\w+)\s*\(", line)

            if declared and declared.group(1) in functions:
                findings.append(f"{rel}:{number}: collision: {declared.group(1)} is declared in vendor/ too")


# A layer that shares its protocol's directory with a lower one: its files are those of the
# directory whose name starts with the layer's.
SHARED_DIRS = {"zdp_mgmt_lqi": "zdp"}


def file_layer(rel):
    for layer, directory in SHARED_DIRS.items():
        if rel.parts[1] == directory and rel.name.startswith(layer):
            return layer

    return rel.parts[1]


def header_layer(root, header):
    for layer, directory in SHARED_DIRS.items():
        if header.startswith(layer) and (root / "src" / directory / header).exists():
            return layer

    for layer in LAYERS:
        if (root / "src" / layer / header).exists():
            return layer

    return None


STEP_STATEMENT = re.compile(r"^\s*[^=;]*[\w\])](\+\+|--);\s*$")
STEP_FOR = re.compile(r"(^|;)\s*[\w.>\[\]-]+(\+\+|--)(,[^;]*)?\)\s*$")


def is_step_alone(line):
    """True when the line's one ++ or -- is a statement of its own or a for loop's step."""
    if line.count("++") + line.count("--") != 1 or line.lstrip().startswith("return"):
        return False

    return bool(STEP_STATEMENT.match(line) or STEP_FOR.search(line))


def audit_common(rel, raw, code, findings):
    """The rules for src/ and test/ alike."""
    if raw.splitlines()[:3] != LICENSE_FIRST_LINES:
        findings.append(f"{rel}:1: license: the file does not start with the license block")

    for number, line in enumerate(code.splitlines(), start=1):
        if "?" in line:
            findings.append(f"{rel}:{number}: ternary: use if and else")

        if ("++" in line or "--" in line) and not line.lstrip().startswith("#") and not is_step_alone(line):
            findings.append(f"{rel}:{number}: step: a ++ or -- inside an expression; give it a statement of its own")


def audit_source(root, path, findings):
    rel = path.relative_to(root)
    layer = file_layer(rel)
    raw = path.read_text()
    code = strip_comments_and_strings(raw)

    audit_common(rel, raw, code, findings)

    if rank_of(layer) is None:
        findings.append(f"{rel}: layer: {layer} is in no rank of the audit")
        return

    for number, (raw_line, line) in enumerate(zip(raw.splitlines(), code.splitlines()), start=1):
        system = re.match(r"\s*#\s*include\s*<([^>]+)>", raw_line)
        local = re.match(r'\s*#\s*include\s*"([^"]+)"', raw_line)

        if system and layer != "platform" and system.group(1) not in ALLOWED_SYSTEM_HEADERS:
            findings.append(f"{rel}:{number}: include: <{system.group(1)}> outside src/platform/")

        if local and local.group(1) in SEAMS and rel.as_posix() != SEAMS[local.group(1)]:
            findings.append(f"{rel}:{number}: seam: {local.group(1)} belongs to {SEAMS[local.group(1)]} alone")

        if local:
            other = header_layer(root, local.group(1))

            if other and rank_of(other) > rank_of(layer):
                findings.append(f"{rel}:{number}: layer: {layer} includes {local.group(1)} of {other}, a layer above it")

            if other and other != layer and rank_of(other) == rank_of(layer):
                findings.append(f"{rel}:{number}: peer: {layer} includes {local.group(1)} of {other}, a peer")

            if other and other != layer and local.group(1).endswith("_inner.h"):
                findings.append(f"{rel}:{number}: inner: {local.group(1)} is {other}'s own")

        if raw_line.lstrip().startswith("#"):
            continue

        if layer not in TEXT_LAYERS and any(walk.search(raw_line) for walk in TEXT_WALKS):
            findings.append(f"{rel}:{number}: text: a loop walks text to its terminator; take a view (dc_str.h)")

        for name in re.findall(r"\b([A-Za-z_]\w*)\s*\(", line):
            if name in FORBIDDEN_CALLS and layer != "platform":
                findings.append(f"{rel}:{number}: call: {name}() is the C library's; use the platform layer or src/base")


def vgor_header_part(root, header):
    for part in VGOR_INCLUDES:
        if (root / "tools" / "vgor" / "src" / part / header).exists():
            return part

    return None


def audit_vgor_lines(root, rel, raw, code, part, findings):
    """Includes and calls in a file of vgor: part is its part, None for a suite's."""
    for number, (raw_line, line) in enumerate(zip(raw.splitlines(), code.splitlines()), start=1):
        system = re.match(r"\s*#\s*include\s*<([^>]+)>", raw_line)
        local = re.match(r'\s*#\s*include\s*"([^"]+)"', raw_line)

        if system and system.group(1) not in ALLOWED_SYSTEM_HEADERS:
            findings.append(f"{rel}:{number}: include: <{system.group(1)}> in vgor, which reaches the system through the platform")

        if local and part is not None:
            header = local.group(1)
            other = vgor_header_part(root, header)
            layer = header_layer(root, header)

            if other and other != part and other not in VGOR_INCLUDES[part]:
                findings.append(f"{rel}:{number}: part: {part} includes {header} of {other}, which it may not")

            if other and other != part and header.endswith("_inner.h"):
                findings.append(f"{rel}:{number}: inner: {header} is {other}'s own")

            if not other and layer and (layer not in VGOR_P4_LAYERS or layer not in VGOR_INCLUDES[part]):
                findings.append(f"{rel}:{number}: part: {part} includes {header} of src/{layer}, which it may not")

        if raw_line.lstrip().startswith("#"):
            continue

        if part is not None and any(walk.search(raw_line) for walk in TEXT_WALKS):
            findings.append(f"{rel}:{number}: text: a loop walks text to its terminator; take a view (dc_str.h)")

        for name in re.findall(r"\b([A-Za-z_]\w*)\s*\(", line):
            if name in FORBIDDEN_CALLS:
                findings.append(f"{rel}:{number}: call: {name}() is the C library's; use the platform layer or src/base")


def audit_vgor(root, findings):
    vgor = root / "tools" / "vgor"

    for path in sorted((vgor / "src").rglob("*.[ch]")):
        rel = path.relative_to(root)
        part = rel.parts[3]
        raw = path.read_text()
        code = strip_comments_and_strings(raw)
        audit_common(rel, raw, code, findings)

        if part not in VGOR_INCLUDES:
            findings.append(f"{rel}: part: tools/vgor/src/{part} is no part of VGOR_INCLUDES")
            continue

        audit_vgor_lines(root, rel, raw, code, part, findings)

    for path in sorted((vgor / "test").rglob("*.[ch]")):
        rel = path.relative_to(root)
        raw = path.read_text()
        code = strip_comments_and_strings(raw)
        audit_common(rel, raw, code, findings)
        audit_vgor_lines(root, rel, raw, code, None, findings)


def main():
    root = pathlib.Path(sys.argv[1]).resolve()
    findings = []

    for path in sorted((root / "src").rglob("*.[ch]")):
        audit_source(root, path, findings)

    audit_collisions(root, findings)
    audit_vgor(root, findings)

    for path in sorted((root / "test").rglob("*.[ch]")):
        raw = path.read_text()
        audit_common(path.relative_to(root), raw, strip_comments_and_strings(raw), findings)

    for finding in findings:
        print(finding)

    print(f"source audit: {len(findings)} findings")

    if findings:
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
