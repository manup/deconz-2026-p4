#!/usr/bin/env python3
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
# All rights reserved.
#
# The software in this package is published under the terms of the BSD
# style license a copy of which has been included with this distribution in
# the LICENSE.txt file.

"""The vendor audit: every file under vendor/ is byte-identical to the revision
vendor/MANIFEST pins, and vendor/ holds no file the manifest does not list.

A library pins its files one by one under [files], or all of them at once with a
tree= line: the sha256 of its sorted "path NUL sha256 LF" lines (tree_digest), which
`vendor_audit.py --tree vendor/<name>` prints."""

import hashlib
import pathlib
import sys


def file_digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def tree_digest(directory):
    lines = []

    for path in sorted(p for p in directory.rglob("*") if p.is_file()):
        lines.append(f"{path.relative_to(directory).as_posix()}\0{file_digest(path)}\n")

    return hashlib.sha256("".join(lines).encode()).hexdigest()


def read_manifest(path):
    """({relative path under vendor/: sha256} from [files], {library: tree sha256} from tree= lines)."""
    pinned = {}
    trees = {}
    library = None
    in_files = False

    for line in path.read_text().splitlines():
        line = line.strip()

        if line == "[library]":
            in_files = False
        elif line == "[files]":
            in_files = True
        elif line.startswith("name="):
            library = line[len("name="):]
        elif line.startswith("tree="):
            trees[library] = line[len("tree="):]
        elif in_files and "=" in line:
            name, digest = line.split("=", 1)
            pinned[f"{library}/{name}"] = digest

    return pinned, trees


def main():
    if sys.argv[1] == "--tree":
        print(tree_digest(pathlib.Path(sys.argv[2])))
        return 0

    vendor = pathlib.Path(sys.argv[1]).resolve() / "vendor"
    pinned, trees = read_manifest(vendor / "MANIFEST")
    findings = []

    for library, digest in sorted(trees.items()):
        if tree_digest(vendor / library) != digest:
            findings.append(f"vendor/{library}/: differs from the pinned tree")

    present = set()

    for p in vendor.rglob("*"):
        rel = p.relative_to(vendor)

        if p.is_file() and p.name != "MANIFEST" and rel.parts[0] not in trees:
            present.add(rel.as_posix())

    for name in sorted(present - set(pinned)):
        findings.append(f"vendor/{name}: not in vendor/MANIFEST")

    for name, digest in sorted(pinned.items()):
        path = vendor / name

        if not path.exists():
            findings.append(f"vendor/{name}: listed in vendor/MANIFEST but missing")
        elif file_digest(path) != digest:
            findings.append(f"vendor/{name}: differs from the pinned revision")

    for finding in findings:
        print(finding)

    print(f"vendor audit: {len(pinned)} files and {len(trees)} trees pinned, {len(findings)} findings")

    if findings:
        return 1

    return 0


if __name__ == "__main__":
    sys.exit(main())
