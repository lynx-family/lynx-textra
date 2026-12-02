#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Resolve release inputs and reuse immutable GitHub Release assets."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import subprocess
import tempfile
import zipfile


VERSION_RE = re.compile(
    r"v?((?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)"
    r"(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?)\Z"
)
REPOSITORY_RE = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+\Z")


def resolve(tag, repository_path):
    match = VERSION_RE.fullmatch(tag)
    if not match:
        raise ValueError("Expected a release tag such as v1.2.3 or v1.2.3-alpha.1")
    sha = subprocess.check_output(
        ["git", "-C", str(repository_path), "rev-parse", "--verify",
         "refs/tags/" + tag + "^{commit}"], text=True
    ).strip()
    return {"tag": tag, "version": match.group(1), "checkout_ref": sha}


def release(repository, tag):
    if not REPOSITORY_RE.fullmatch(repository) or not VERSION_RE.fullmatch(tag):
        raise ValueError("Invalid GitHub repository or release tag")
    data = json.loads(subprocess.check_output(
        ["gh", "release", "view", tag, "--repo", repository,
         "--json", "tagName,isDraft,assets"], text=True
    ))
    if data["tagName"] != tag or data["isDraft"]:
        raise ValueError("The release must already be published before installing its binary pod")
    return data


def download(repository, tag, filename, directory):
    subprocess.run(
        ["gh", "release", "download", tag, "--repo", repository,
         "--pattern", filename, "--dir", str(directory), "--clobber"], check=True
    )


def restore_archive(repository, tag, directory):
    data = release(repository, tag)
    archive = "LynxTextra-" + tag + ".xcframework.zip"
    names = {asset["name"] for asset in data["assets"]}
    if "LynxTextra.podspec" in names and archive not in names:
        raise ValueError("The release contains a podspec without its XCFramework archive")
    if archive not in names:
        return False
    directory.mkdir(parents=True, exist_ok=True)
    download(repository, tag, archive, directory)
    return True


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def check_deployment_targets(libraries, load_plist, spec):
    """Do not advertise an older OS than either packaged framework supports."""
    def version(value):
        if not isinstance(value, str) or not re.fullmatch(r"[0-9]+(?:\.[0-9]+){0,2}", value):
            raise ValueError("Missing or invalid iOS deployment target")
        parts = [int(part) for part in value.split(".")]
        return tuple(parts + [0] * (3 - len(parts)))

    declared = spec.get("platforms", {}).get("ios")
    declared_version = version(declared)
    required = {"device", "simulator"}
    for library in libraries:
        if library.get("SupportedPlatform") != "ios":
            continue
        variant = library.get("SupportedPlatformVariant", "device")
        if variant not in ("device", "simulator") or "arm64" not in library.get("SupportedArchitectures", []):
            continue
        info = load_plist(library["LibraryIdentifier"] + "/" + library["LibraryPath"] + "/Info.plist")
        minimum = info.get("MinimumOSVersion")
        if version(minimum) > declared_version:
            raise ValueError(f"{variant} framework requires iOS {minimum}, but Podspec declares {declared}")
        required.discard(variant)
    if required:
        raise ValueError("XCFramework must contain device and simulator arm64 slices")


def verify_archive(archive, spec_path):
    spec = json.loads(spec_path.read_text())
    if spec.get("source", {}).get("sha256") != sha256(archive):
        raise ValueError("XCFramework archive SHA256 does not match Podspec")
    with zipfile.ZipFile(archive) as package:
        prefix = "LynxTextra.xcframework/"

        def load_plist(path):
            return plistlib.loads(package.read(prefix + path))

        info = load_plist("Info.plist")
        check_deployment_targets(info["AvailableLibraries"], load_plist, spec)


def compare_asset(repository, tag, path):
    with tempfile.TemporaryDirectory(prefix="textra-release-asset-") as directory:
        download(repository, tag, path.name, directory)
        if sha256(path) != sha256(Path(directory) / path.name):
            raise ValueError("Release asset already exists with different content: " + path.name)


def upload_asset(repository, tag, path):
    """Never replace an asset, including after an ambiguous upload failure."""
    if path.name in {asset["name"] for asset in release(repository, tag)["assets"]}:
        compare_asset(repository, tag, path)
        return
    try:
        subprocess.run(
            ["gh", "release", "upload", tag, str(path), "--repo", repository], check=True
        )
    except subprocess.CalledProcessError:
        # The upload may have succeeded before the connection failed.
        if path.name not in {asset["name"] for asset in release(repository, tag)["assets"]}:
            raise
    compare_asset(repository, tag, path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    plan = commands.add_parser("resolve")
    plan.add_argument("--tag", required=True)
    plan.add_argument("--repository-path", type=Path, default=Path.cwd())
    plan.add_argument("--github-output", type=Path)
    restore = commands.add_parser("restore-archive")
    restore.add_argument("--repository", required=True)
    restore.add_argument("--tag", required=True)
    restore.add_argument("--directory", type=Path, required=True)
    restore.add_argument("--github-output", type=Path)
    upload = commands.add_parser("upload")
    upload.add_argument("--repository", required=True)
    upload.add_argument("--tag", required=True)
    upload.add_argument("assets", nargs="+", type=Path)
    verify = commands.add_parser("verify-archive")
    verify.add_argument("--archive", type=Path, required=True)
    verify.add_argument("--spec", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "resolve":
        result = resolve(args.tag, args.repository_path)
    elif args.command == "restore-archive":
        restored = restore_archive(args.repository, args.tag, args.directory)
        result = {"restored": str(restored).lower()}
    elif args.command == "upload":
        for asset in args.assets:
            upload_asset(args.repository, args.tag, asset.resolve(strict=True))
        return
    else:
        verify_archive(args.archive, args.spec)
        print("Archive checksum, iOS slices and deployment targets verified")
        return
    print(json.dumps(result, indent=2))
    output = args.github_output or os.environ.get("GITHUB_OUTPUT")
    if output:
        with Path(output).open("a") as stream:
            for key, value in result.items():
                stream.write(f"{key}={value}\n")


if __name__ == "__main__":
    main()
