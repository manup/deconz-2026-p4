#!/usr/bin/env python3
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

"""The web app's audit (docs/internal/webapp-plan.md §7): the rules of webapp/ that a
machine can check. Fails with one line per finding.

  markup    a script makes elements from text: innerHTML, outerHTML,
            insertAdjacentHTML, document.write; text from p4 is set only as text
  eval      eval, new Function, or a string given to setTimeout or setInterval
  host      a URL of another host: the page loads nothing from elsewhere (not
            webapp/test/, which is never served); SVG's namespace, a name, is no URL
  inline    an inline script or style attribute, which the page's
            Content-Security-Policy refuses
  license   a script or stylesheet does not start with the license block
"""

import pathlib
import re
import sys

LICENSE_C = "/*\n * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh."

CHECKS = {
    ".js": [
        ("markup", re.compile(r"\.(innerHTML|outerHTML)\b|insertAdjacentHTML|document\.write")),
        ("eval", re.compile(r"\beval\s*\(|\bnew\s+Function\b|\bset(Timeout|Interval)\s*\(\s*['\"`]")),
        # SVG's namespace is a name, never fetched
        ("host", re.compile(r"\b(https?|wss?):\/\/(?!www\.w3\.org\/2000\/svg['\"])[A-Za-z0-9]")),
    ],
    ".css": [
        ("host", re.compile(r"url\(\s*['\"]?(https?:)?\/\/|@import")),
    ],
    ".html": [
        ("host", re.compile(r"(src|href)\s*=\s*['\"]?(https?:)?\/\/")),
        ("inline", re.compile(r"<script(?![^>]*\bsrc=)[^>]*>|\son[a-z]+\s*=|\sstyle\s*=")),
    ],
}


def main():
    root = pathlib.Path(sys.argv[1]) / "webapp"
    findings = []

    for path in sorted(root.rglob("*")):
        if path.suffix not in CHECKS or not path.is_file():
            continue

        text = path.read_text(encoding="utf-8")
        name = path.relative_to(root.parent)

        if path.suffix in (".js", ".css") and not text.startswith(LICENSE_C):
            findings.append(f"{name}:1: license: no license block at the start")

        for number, line in enumerate(text.splitlines(), 1):
            for rule, pattern in CHECKS[path.suffix]:
                if rule == "host" and name.parts[1] == "test":
                    continue

                if pattern.search(line):
                    findings.append(f"{name}:{number}: {rule}: {line.strip()}")

    for finding in findings:
        print(finding)

    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
