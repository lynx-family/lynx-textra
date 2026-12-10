#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Build SDK archives for distribution on GitHub."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tarfile

from build_release_sdk import build_sdk


def run(command, **kwargs):
    subprocess.run(list(map(str, command)), check=True, **kwargs)


def build_archive(source, target, source_sha, version, output):
    output.mkdir(parents=True, exist_ok=False)
    sdk = output / "sdk"
    sdk.mkdir()
    shutil.copytree(source / "public", sdk / "public")
    shutil.copyfile(source / "LICENSE", sdk / "LICENSE")
    if target == "macos":
        warning_flags = " -Wno-error=shorten-64-to-32"
        probe = subprocess.run(
            ["xcrun", "clang++", "-Werror=unknown-warning-option",
             "-Wno-error=nontrivial-memcall", "-fsyntax-only", "-x", "c++", "-"],
            input="", text=True, capture_output=True,
        )
        if probe.returncode == 0:
            warning_flags += " -Wno-error=nontrivial-memcall"
        for cpu in ("arm64", "x64"):
            build = output / cpu
            flags = " ".join(
                [
                    "is_debug=false",
                    "use_xcode=true",
                    "use_flutter_cxx=false",
                    "dynamic_load_harfbuzz=false",
                    'target_cpu="' + cpu + '"',
                    'mac_deployment_target="12.0"',
                ]
            )
            run(
                [
                    source / "buildtools/gn/gn",
                    "gen",
                    build,
                    "--root=" + str(source),
                    "--args=" + flags,
                ]
            )
            # Keep diagnostics from pinned third-party code without making SDK
            # packaging another compiler warning gate.
            for ninja in (build / "obj").rglob("*.ninja"):
                ninja.write_text(
                    "\n".join(
                        (
                            line + warning_flags
                            if line.startswith("cflags_cc = ")
                            else line
                        )
                        for line in ninja.read_text().split("\n")
                    )
                )
            run(
                [
                    source / "buildtools/ninja/ninja",
                    "-C",
                    build,
                    "-j",
                    "8",
                    "platform/mac:lynxtextra",
                ]
            )
            run(
                [
                    "xcrun",
                    "strip",
                    "-S",
                    "-x",
                    "-o",
                    build / "stripped-liblynxtextra.dylib",
                    build / "liblynxtextra.dylib",
                ]
            )
        (sdk / "lib").mkdir()
        run(
            [
                "xcrun",
                "lipo",
                "-create",
                output / "arm64/stripped-liblynxtextra.dylib",
                output / "x64/stripped-liblynxtextra.dylib",
                "-output",
                sdk / "lib/liblynxtextra.dylib",
            ]
        )
        run(["codesign", "--force", "--sign", "-", sdk / "lib/liblynxtextra.dylib"])
    else:
        package_name = {
            "android": "lynxtextra.aar",
            "ios": "LynxTextra.xcframework",
            "harmony": "lynxtextra.har",
        }[target]
        build_sdk(target, source, sdk / package_name, version)
    (sdk / "sdk.json").write_text(
        json.dumps(
            dict(
                schema=1,
                platform=target,
                source_sha=source_sha,
                version=version,
                publish_registries=False,
            ),
            indent=2,
        )
    )
    archive = output / ("sdk-" + target + ".tar.gz")
    with tarfile.open(archive, "w:gz", dereference=True) as package:
        for p in sorted(sdk.rglob("*")):
            if p.is_file():
                package.add(p, arcname=p.relative_to(sdk))
    return sdk


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path.cwd())
    parser.add_argument("--platform", choices=["macos", "ios", "android", "harmony"], required=True)
    parser.add_argument("--source-sha", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args(argv)
    source = args.source.resolve()
    actual = subprocess.check_output(
        ["git", "rev-parse", "HEAD"], text=True, cwd=source
    ).strip()
    if actual != args.source_sha:
        raise ValueError("SDK checkout does not match the requested source commit")
    build_archive(source, args.platform, args.source_sha, args.version, args.output.resolve())


if __name__ == "__main__":
    main()
