#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.

"""Build a distributable SDK payload from a prepared source checkout."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


def run(command, project, **kwargs):
    subprocess.run([str(arg) for arg in command], cwd=project, check=True, **kwargs)


def build_android(source, output):
    project = source / "platform/android"
    env = os.environ.copy()
    java = env.get("JAVA_HOME_11_X64")
    if java:
        env.update(JAVA_HOME=java, PATH=java + "/bin:" + env["PATH"])
    sdk = env.get("ANDROID_HOME") or env.get("ANDROID_SDK_ROOT")
    if not sdk:
        raise ValueError("Android SDK location is required")
    (project / "local.properties").write_text("sdk.dir=" + sdk + "\n")
    run(["bash", "gradlew", ":lynxtextra:assembleRelease", "--no-daemon"], project, env=env)
    shutil.copyfile(project / "lynxtextra/build/outputs/aar/lynxtextra-release.aar", output)


def build_ios(source, output):
    project = source / "demos/darwin/ios/TextlayoutDemo"
    run(["bash", "bundle_install.sh"], project)
    minimum = os.environ.get("IOS_DEPLOYMENT_TARGET", "12.0")
    with tempfile.TemporaryDirectory(prefix="textra-xcarchive-") as temporary:
        frameworks = []
        for sdk in ("iOS", "iOS Simulator"):
            archive = Path(temporary) / (sdk + ".xcarchive")
            run(
                [
                    "xcodebuild", "archive", "-workspace", "TextlayoutDemo.xcworkspace",
                    "-scheme", "LynxTextra", "-configuration", "Release",
                    "-archivePath", archive, "-destination", "generic/platform=" + sdk,
                    "SKIP_INSTALL=NO", "BUILD_LIBRARIES_FOR_DISTRIBUTION=YES",
                    "IPHONEOS_DEPLOYMENT_TARGET=" + minimum,
                    "ONLY_ACTIVE_ARCH=NO", "CODE_SIGNING_ALLOWED=NO",
                ],
                project,
            )
            frameworks.extend(["-framework", archive / "Products/Library/Frameworks/LynxTextra.framework"])
        run(["xcodebuild", "-create-xcframework", *frameworks, "-output", output], project)


def build_harmony(source, output, version):
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?", version):
        raise ValueError("Harmony build requires a valid package version")
    module = source / "platform/harmony/lynxtextra"
    project = source / "demos/harmony/lynxtextra_demo"
    shutil.copyfile(source / "LICENSE", module / "LICENSE")
    run(["ohpm", "install"], project)
    # The existing --publish_har option stamps the version before HVIGOR runs.
    # The script builds a local HAR; publication is a separate workflow step.
    run([sys.executable, "publish.py", "--modules", "lynxtextra",
         "--publish_har", "--version", version], project)
    shutil.copyfile(module / "build/default/outputs/default/lynxtextra.har", output)


def build_sdk(platform, source, output, version=None):
    source, output = source.resolve(), output.resolve()
    if output.exists():
        raise ValueError("SDK output already exists: " + str(output))
    output.parent.mkdir(parents=True, exist_ok=True)
    if platform == "android":
        build_android(source, output)
    elif platform == "ios":
        build_ios(source, output)
    elif platform == "harmony" and version:
        build_harmony(source, output, version)
    else:
        raise ValueError("A supported platform and Harmony package version are required")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("platform", choices=["android", "ios", "harmony"])
    parser.add_argument("--source", type=Path, default=Path.cwd())
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--version")
    args = parser.parse_args()
    build_sdk(args.platform, args.source, args.output, args.version)


if __name__ == "__main__":
    main()
