# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Run independent checks from the repository root and collect every failure."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


def commands(report):
    python = sys.executable
    yield "C API compatibility", [python, "tools/ci/check_capi.py", "--output", report]
    yield "C API names", [python, "tools/ci/check_capi_names.py"]
    yield "Header boundaries and C11/C++17", [python, "test/platform_header_boundary_test.py", "-v"]
    yield "Checker tests", [python, "-m", "unittest", "discover", "-s", "test/ci"]
    yield "Bot tests", ["node", "--test", "test/ci/test_capi_comment.cjs"]
    for check in ("includes", "gn-relative-path-check", "copyright", "c-lint"):
        yield check, [python, "tools/ci/check_sources.py", check]
    for check in ("file-type", "cpplint", "java-lint", "commit-message",
                  "coding-style", "android-check-style"):
        yield check, [python, "tools_shared/git_lynx.py", "check", "--checkers", check]


def run(checks):
    rows = ["## Static checks", "", "| Check | Result |", "|---|---|"]
    failures = []
    for name, command in checks:
        print(f"::group::{name}", flush=True)
        try:
            subprocess.run(command, check=True)
            status = "Passed"
        except (OSError, subprocess.CalledProcessError) as error:
            print(f"::error::{name} failed ({error})", flush=True)
            failures.append(name)
            status = "Failed"
        print("::endgroup::", flush=True)
        rows.append(f"| {name} | {status} |")
    summary = "\n".join(rows) + "\n"
    print(summary)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as output:
            output.write(summary)
    return bool(failures)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(os.environ.get("RUNNER_TEMP", tmp))
        raise SystemExit(run(commands(directory / "capi.json")))
