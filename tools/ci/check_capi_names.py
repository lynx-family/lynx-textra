# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Validate the declarations owned by each public C header."""

import json
from pathlib import Path
import re
import subprocess


def violations(header):
    source = header.read_bytes()
    ast = json.loads(subprocess.check_output([
        "clang", "-std=c11", "-Ipublic", "-x", "c", "-fsyntax-only",
        "-Xclang", "-ast-dump=json", str(header),
    ]))
    for decl in ast["inner"]:
        loc = decl["loc"]
        loc = loc.get("expansionLoc", loc)
        if "offset" not in loc or "includedFrom" in loc or decl.get("isImplicit"):
            continue
        name = decl.get("name", "")
        kind = decl["kind"]
        if kind in ("TypedefDecl", "FunctionDecl", "RecordDecl") and name:
            suffix = "_t" if kind == "TypedefDecl" else ""
            if not re.fullmatch(r"textra_[a-z][a-z0-9]*(_[a-z0-9]+)*" + suffix, name):
                yield f"{name}: expected textra_ snake_case name{suffix}"
        if kind == "FunctionDecl" and decl.get("storageClass") != "static":
            begin = decl["range"]["begin"]
            start = begin.get("expansionLoc", begin)["offset"]
            prefix = source[start:loc["offset"]]
            if not re.search(rb"\bTEXTRA_API\b", prefix) or not re.search(rb"\bTEXTRA_CALL\b", prefix):
                yield f"{name}: missing TEXTRA_API or TEXTRA_CALL"
        if kind == "EnumDecl":
            for child in decl.get("inner", []):
                if child["kind"] == "EnumConstantDecl" and not re.fullmatch(
                        r"TEXTRA_[A-Z0-9_]+", child["name"]):
                    yield f"{child['name']}: expected TEXTRA_ constant"
    for name in re.findall(rb"^\s*#\s*define\s+(\w+)", source, re.M):
        if not re.fullmatch(rb"(PUBLIC_TEXTRA_|TEXTRA_)[A-Z0-9_]+", name):
            yield f"{name.decode()}: expected TEXTRA_ macro"


def main():
    failed = False
    for header in sorted(Path("public/textra").glob("*.h")):
        for error in violations(header):
            print(f"{header}: {error}")
            failed = True
    return failed


if __name__ == "__main__":
    raise SystemExit(main())
