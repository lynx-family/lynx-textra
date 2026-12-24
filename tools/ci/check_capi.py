# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Compare the public C facade with the parent of a single-commit PR."""

import argparse
import json
import re
import subprocess
import tempfile
from pathlib import Path


def snapshot(root):
    headers = sorted((root / "public/textra").glob("*.h"))
    if not headers:
        raise ValueError("Missing public C headers")
    # Preserve the surface visible to users of the umbrella header.
    source = "#include <textra/textra.h>\n"

    def clang(*args):
        return subprocess.check_output(
            ["clang", "-std=c11", "-I", str(root / "public"), "-x", "c", *args, "-"],
            input=source, text=True,
        )

    api = {h.name: "public header" for h in headers}
    macros = clang("-E", "-dM")
    for name, value in re.findall(r"^#define (TEXTRA_\w+)(.*)$", macros, re.M):
        api[name] = value.strip()

    # Offsets, size and alignment are in bits. Use the same compiler for both trees.
    dump = clang("-fsyntax-only", "-Xclang", "-fdump-record-layouts-complete",
                 "-Xclang", "-fdump-record-layouts-simple")
    layouts = {}
    for block in dump.split("*** Dumping AST Record Layout"):
        match = re.search(r"Type: (?:struct|union) (textra_\w+)\s", block)
        if match:
            size = int(re.search(r"\bSize:\s*(\d+)", block)[1])
            align = int(re.search(r"Alignment:\s*(\d+)", block)[1])
            offsets = json.loads(re.search(r"FieldOffsets:\s*(\[.*?\])", block)[1])
            layouts[match[1]] = (size, align, offsets)

    records = {}
    ast = json.loads(clang("-fsyntax-only", "-Xclang", "-ast-dump=json"))
    for decl in ast["inner"]:
        name = decl.get("name", "")
        if not name.startswith("textra_"):
            continue
        kind = decl["kind"]
        children = decl.get("inner", [])
        if kind == "FunctionDecl":
            exported = any(c["kind"] == "VisibilityAttr" for c in children)
            prefix = "TEXTRA_API " if exported else ""
            api[name] = prefix + decl["type"]["qualType"]
        elif kind == "TypedefDecl":
            api[name] = decl["type"]["qualType"]
        elif kind == "RecordDecl" and decl.get("completeDefinition"):
            size, align, offsets = layouts[name]
            fields = [c for c in children if c["kind"] == "FieldDecl"]
            if len(fields) != len(offsets):
                raise ValueError(f"Incomplete layout for {name}")
            members = []
            for field, offset in zip(fields, offsets):
                member = field["name"]
                members.append((member, offset))
                api[f"{name}.{member}"] = f'{field["type"]["qualType"]} @ bit {offset}'
            records[name] = (size, align, members)
    return api, records


def compare(base, head):
    before, records = snapshot(base)
    after, current = snapshot(head)
    changes = []
    for name, old in sorted(before.items()):
        new = after.get(name)
        if old != new:
            changes.append([name, old, new])
    for name, (size, align, fields) in records.items():
        if name not in current:
            continue  # Removed fields are already listed above.
        new_size, new_align, members = current[name]
        old_fields = dict(fields)
        added = [p for p in members if p[0] not in old_fields]
        # Only extensible records may grow, without reusing old tail padding.
        extensible = name != "textra_canvas" and fields and fields[0][0] == "struct_size"
        if (new_align != align or new_size < size or
                (not extensible and (added or size != new_size)) or
                any(offset < size for _, offset in added)):
            changes.append([name, f"{size} bits, alignment {align}",
                            f"{new_size} bits, alignment {new_align}, added {added}"])
    # A minor bump never waives another break. Only accept canonical decimal
    # literals that fit the low 16 bits of the packed callback ABI.
    if len(changes) == 1 and changes[0][0] == "TEXTRA_ABI_VERSION_MINOR":
        major = before.get("TEXTRA_ABI_VERSION_MAJOR")
        _, old, new = changes[0]
        if ("TEXTRA_ABI_VERSION" in before and
                all(re.fullmatch(r"(?:0|[1-9][0-9]{0,4})[uU]?", v or "")
                    for v in (major, old, new))):
            versions = [int(v.rstrip("uU")) for v in (major, old, new)]
            if 0 < versions[0] <= 65535 and versions[1] < versions[2] <= 65535:
                return [], versions
    return changes, None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    head, base = subprocess.check_output(
        ["git", "rev-parse", "HEAD", "HEAD^"], text=True
    ).splitlines()
    with tempfile.TemporaryDirectory() as directory:
        archive = subprocess.check_output(["git", "archive", base, "public/textra"])
        subprocess.run(["tar", "-xf", "-", "-C", directory], input=archive, check=True)
        report = {"base": base, "head": head, "changes": [], "incomplete": True}
        try:
            changes, minor_update = compare(Path(directory), Path.cwd())
            report.update(changes=changes, minor_update=minor_update, incomplete=False)
        finally:
            args.output.write_text(json.dumps(report, indent=2), encoding="utf-8")
    if minor_update:
        major, old, new = minor_update
        print(f"Callback ABI minor update: {major}.{old} -> {major}.{new}")
    for name, old, new in changes:
        print(f"C API break: {name}: {old} -> {new if new is not None else 'removed'}")
    print(f"Found {len(changes)} breaking C API changes.")
    return bool(changes)


if __name__ == "__main__":
    raise SystemExit(main())
