#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Build GitHub-only Daily SDK archives; no registry publishing commands."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(os.environ.get("TEXTRA_SOURCE_ROOT", Path(__file__).resolve().parents[2]))


def run(command, **kwargs):
    subprocess.run(list(map(str, command)), check=True, **kwargs)


def build(target, source_sha, version, output):
    output.mkdir(parents=True, exist_ok=False)
    sdk = output / "sdk"
    sdk.mkdir()
    shutil.copytree(ROOT / "public", sdk / "public")
    shutil.copyfile(ROOT / "LICENSE", sdk / "LICENSE")
    if target == "macos":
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
                    ROOT / "buildtools/gn/gn",
                    "gen",
                    build,
                    "--root=" + str(ROOT),
                    "--args=" + flags,
                ]
            )
            # Keep diagnostics from pinned third-party code without making Daily
            # packaging another compiler warning gate.
            for ninja in (build / "obj").rglob("*.ninja"):
                ninja.write_text(
                    "\n".join(
                        (
                            line
                            + " -Wno-error=shorten-64-to-32 -Wno-error=nontrivial-memcall"
                            if line.startswith("cflags_cc = ")
                            else line
                        )
                        for line in ninja.read_text().split("\n")
                    )
                )
            run(
                [
                    ROOT / "buildtools/ninja/ninja",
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
    elif target == "android":
        env = dict(os.environ)
        java = env.get("JAVA_HOME_11_X64")
        if not java:
            raise ValueError(
                "JDK 11 is required for the existing Android Gradle plugin"
            )
        env.update(JAVA_HOME=java, PATH=java + "/bin:" + env["PATH"])
        project = ROOT / "platform/android"
        (project / "local.properties").write_text(
            "sdk.dir=" + os.environ["ANDROID_HOME"] + "\n"
        )
        run(["./gradlew", "assembleRelease", "--no-daemon"], cwd=project, env=env)
        shutil.copyfile(
            project / "lynxtextra/build/outputs/aar/lynxtextra-release.aar",
            sdk / "lynxtextra.aar",
        )
    elif target == "ios":
        project = ROOT / "demos/darwin/ios/TextlayoutDemo"
        run(["bash", "bundle_install.sh"], cwd=project)
        for kind, destination in [
            ("device", "generic/platform=iOS"),
            ("simulator", "generic/platform=iOS Simulator"),
        ]:
            run(
                [
                    "xcodebuild",
                    "archive",
                    "-workspace",
                    "TextlayoutDemo.xcworkspace",
                    "-scheme",
                    "LynxTextra",
                    "-configuration",
                    "Release",
                    "-archivePath",
                    output / (kind + ".xcarchive"),
                    "-destination",
                    destination,
                    "SKIP_INSTALL=NO",
                    "BUILD_LIBRARIES_FOR_DISTRIBUTION=YES",
                    "IPHONEOS_DEPLOYMENT_TARGET=12.0",
                    "ONLY_ACTIVE_ARCH=NO",
                    "CODE_SIGNING_ALLOWED=NO",
                ],
                cwd=project,
            )
        run(
            [
                "xcodebuild",
                "-create-xcframework",
                "-framework",
                output
                / "device.xcarchive/Products/Library/Frameworks/LynxTextra.framework",
                "-framework",
                output
                / "simulator.xcarchive/Products/Library/Frameworks/LynxTextra.framework",
                "-output",
                sdk / "LynxTextra.xcframework",
            ]
        )
    else:
        module = ROOT / "platform/harmony/lynxtextra"
        shutil.copyfile(ROOT / "LICENSE", module / "LICENSE")
        # Version editing and HAR assembly are local operations. Never ohpm publish.
        run(["ohpm", "version", version], cwd=module)
        project = ROOT / "demos/harmony/lynxtextra_demo"
        run(["ohpm", "install"], cwd=project)
        run([sys.executable, "publish.py", "--modules", "lynxtextra"], cwd=project)
        shutil.copyfile(
            module / "build/default/outputs/default/lynxtextra.har",
            sdk / "lynxtextra.har",
        )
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


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument(
        "--platform", choices=["macos", "ios", "android", "harmony"], required=True
    )
    p.add_argument("--source-sha", required=True)
    p.add_argument("--tag", required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    actual = subprocess.check_output(
        ["git", "rev-parse", "HEAD"], text=True, cwd=ROOT
    ).strip()
    if actual != args.source_sha:
        raise ValueError("Daily checkout is not the pinned main commit")
    build(
        args.platform,
        args.source_sha,
        args.tag.removeprefix("v"),
        args.output.resolve(),
    )


if __name__ == "__main__":
    main()
