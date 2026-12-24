# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Check the single PR commit without letting shared fixers edit its files."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

VENDORED = ("third_party/", "src/ports/shaper/minikin/",
            "src/textlayout/icu_substitute/linebreak/libunibreak/")
SOURCE = {".c", ".cc", ".cpp", ".h", ".hpp", ".m", ".mm", ".inc"}


def changed_files():
    names = subprocess.check_output([
        "git", "diff", "--name-only", "-z", "--diff-filter=ACMRT", "HEAD^", "HEAD",
    ])
    for name in os.fsdecode(names).split("\0"):
        if name and not name.startswith(VENDORED):
            path = Path(name)
            if path.is_file() and not path.is_symlink():
                yield path


def added_lines(path):
    diff = subprocess.check_output([
        "git", "diff", "--no-color", "--no-ext-diff", "-U0", "HEAD^", "HEAD",
        "--", str(path),
    ], text=True)
    number = None
    for line in diff.splitlines():
        if line.startswith("@@ "):
            number = int(line.split()[2][1:].split(",")[0])
        elif number is not None and line.startswith("+"):
            yield number, line[1:]
            number += 1


def include_error(path, line):
    match = re.match(r'\s*#\s*(?:include|import)\s*([<"])([^>"]+)', line)
    if not match or path.parts[0] == "test":
        return None
    opening, header = match.groups()
    target = os.path.normpath(header)
    if header.startswith("."):
        target = os.path.normpath(path.parent / header)
    if target.startswith("public/textra/") or target.startswith("textra/"):
        if opening != "<" or header != target or target.startswith("public/"):
            return "use <textra/...> relative to public/"
    if target.startswith(("textlayout/", "ports/", "capi/")) and (Path("src") / target).is_file():
        return "use full src/ paths internally and <textra/...> externally"
    if target.startswith("src/"):
        if path.parts[0] != "src":
            return "private src/ headers are only available to src/ and test/"
        if header != target:
            return "use the full src/ path"
    if target.startswith("test/") and path.parts[0] in ("public", "src", "demos", "examples"):
        return "do not depend on test/ headers"
    if target.startswith(("demos/", "examples/")) and path.parts[0] in ("public", "src"):
        return "engine code cannot depend on demos or examples"
    if path.parts[0] in ("demos", "examples") and (Path("public/textra") / header).is_file():
        return "use <textra/...> relative to public/"
    if path.parts[0] == "src" and not header.startswith("src/"):
        if (path.parent / header).is_file() or (Path("src") / header).is_file():
            return "use the full src/ path for internal headers"
    return None


def includes(paths):
    failed = False
    for path in paths:
        if path.suffix in SOURCE:
            for number, line in added_lines(path):
                error = include_error(path, line)
                if error:
                    print(f"{path}:{number}: {error}: {line.strip()}")
                    failed = True
    return failed


def gn_paths(paths):
    from gn_tools.gn_relative_path_converter import process_file

    failed = False
    with tempfile.TemporaryDirectory() as tmp:
        for path in paths:
            if path.suffix not in (".gn", ".gni"):
                continue
            lines = list(added_lines(path))
            copy = Path(tmp) / path
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy.write_text("".join(line + "\n" for _, line in lines))
            if process_file(str(copy), tmp)[0]:
                for (num, line), fixed in zip(lines, copy.read_text().splitlines()):
                    if line != fixed:
                        print(f"{path}:{num}: use {fixed.strip()}")
                failed = True
    return failed


def copyright_notice(paths):
    from checkers.copyright.copyright_processor import (
        ConstVars, PoundCommentCodeProcessor, SlashCommentCodeProcessor,
        load_third_party_list,
    )

    if not load_third_party_list():
        raise RuntimeError("Cannot load third-party copyright list")
    failed = False
    with tempfile.TemporaryDirectory() as tmp:
        for path in paths:
            if path.suffix in [*ConstVars.suffixes_slash_as_comment, ".c", ".hpp", ".cjs"]:
                processor = SlashCommentCodeProcessor()
            elif path.suffix in [*ConstVars.suffixes_pound_as_comment, ".gni"]:
                processor = PoundCommentCodeProcessor()
            else:
                continue
            copy = Path(tmp) / path.name
            copy.write_bytes(path.read_bytes())
            _, third_party, valid = processor.process_file(str(copy))
            if not third_party and not valid:
                print(f"{path}: missing or invalid Lynx copyright notice")
                failed = True
    return failed


def c_lint(paths):
    files = [str(p) for p in paths if p.suffix == ".c" and p.parts[0] == "src"]
    if files:
        # git_lynx's default extension list silently skips .c files.
        return subprocess.call([
            sys.executable, "tools_shared/checkers/cpplint.py", "--extensions=c",
            "--filter=-readability/casting,-build/include_what_you_use", *files,
        ])
    return 0


if __name__ == "__main__":
    checks = {"includes": includes, "gn-relative-path-check": gn_paths,
              "copyright": copyright_notice, "c-lint": c_lint}
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("check", choices=checks)
    sys.path.insert(0, str(Path("tools_shared").resolve()))
    raise SystemExit(checks[parser.parse_args().check](changed_files()))
