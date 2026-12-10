#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Select the pinned Apple renderer slice for the archived performance host."""
import argparse
import os
from pathlib import Path


def select(root, target):
    apple = root / "third_party/skity_release/apple"
    frameworks = list(apple.rglob("skity.framework"))
    matches = [
        f
        for f in frameworks
        if (
            "macos" in str(f).lower()
            if target == "macos"
            else "ios" in str(f).lower() and "simulator" in str(f).lower()
        )
    ]
    if len(matches) != 1:
        raise ValueError("Expected exactly one Skity " + target + " framework slice")
    return matches[0].parent.resolve()


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--platform", choices=["macos", "ios"], required=True)
    p.add_argument("--root", type=Path, required=True)
    args = p.parse_args()
    directory = select(args.root, args.platform)
    with open(os.environ["GITHUB_ENV"], "a") as env:
        env.write("SKITY_PATH=" + str(directory) + "\nHOST_ABI=arm64\n")


if __name__ == "__main__":
    main()
