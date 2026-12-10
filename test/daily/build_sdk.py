#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Build GitHub-only Daily SDK archives; no registry publishing commands."""
import argparse
import os
from pathlib import Path
import sys

TOOLS = Path(__file__).resolve().parents[2] / "tools/ios_tools"
sys.path.insert(0, str(TOOLS))
from package_release_sdk import main as package_main

ROOT = Path(os.environ.get("TEXTRA_SOURCE_ROOT", Path(__file__).resolve().parents[2]))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument(
        "--platform", choices=["macos", "ios", "android", "harmony"], required=True
    )
    p.add_argument("--source-sha", required=True)
    p.add_argument("--tag", required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    package_main([
        "--source", str(ROOT),
        "--platform", args.platform,
        "--source-sha", args.source_sha,
        "--version", args.tag.removeprefix("v") + "-SNAPSHOT",
        "--output", str(args.output),
    ])


if __name__ == "__main__":
    main()
