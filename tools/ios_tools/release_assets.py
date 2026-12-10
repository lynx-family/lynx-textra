#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

"""Store and restore complete, immutable SDK packages."""

import argparse
import json
import os
from pathlib import Path
import shutil
import tempfile
import tarfile
from urllib.parse import quote
import xml.etree.ElementTree as ET
import zipfile

import release_utils


def asset_names(platform, tag):
    match = release_utils.VERSION_RE.fullmatch(tag)
    if not match:
        raise ValueError("Invalid release tag")
    version = match.group(1)
    if platform in ("macos", "macos-snapshot"):
        return [f"lynxtextra-macos-{tag}.tar.gz"]
    if platform in ("ios", "ios-snapshot"):
        return [f"LynxTextra-{tag}.xcframework.zip", "LynxTextra.podspec",
                "LynxTextra.podspec.json"]
    return {
        "android-snapshot": [f"lynxtextra-{tag}.aar"],
        "android": [f"lynxtextra-{tag}.aar", f"lynxtextra-maven-{tag}.zip"],
        "harmony-snapshot": [f"lynxtextra-harmony-{version}-SNAPSHOT.har"],
        "harmony": [f"lynxtextra-harmony-{version}.har",
                    f"lynxtextra-harmony-changelog-{version}.md"],
    }[platform]


def manifest_name(platform, tag):
    return f"textra-{platform}-{tag}.manifest.json"


def require_source(repository, tag, source_sha):
    if not release_utils.COMMIT_RE.fullmatch(source_sha):
        raise ValueError("Expected a full source commit SHA")
    reference = release_utils.github_api(
        repository, "git/ref/tags/" + quote(tag, safe=""))
    if release_utils.tag_commit(repository, reference) != source_sha:
        raise ValueError("Release tag no longer matches the packaged source")


def verify_android(directory, tag):
    aar_name, bundle_name = asset_names("android", tag)
    version = release_utils.VERSION_RE.fullmatch(tag).group(1)
    prefix = f"org/lynxsdk/lynx/lynxtextra/{version}/lynxtextra-{version}"
    with zipfile.ZipFile(directory / bundle_name) as bundle:
        entries = bundle.namelist()
        if len(entries) != len(set(entries)):
            raise ValueError("Duplicate Maven ZIP entries")
        for entry in entries:
            if (entry.startswith("/") or ".." in entry.split("/")
                    or "\\" in entry):
                raise ValueError("Unsafe Maven ZIP entry")
        for extension in ["aar", "pom"]:
            name = prefix + "." + extension
            if name not in entries or name + ".asc" not in entries:
                raise ValueError("Maven bundle must contain signed AAR and POM")
            if not bundle.read(name + ".asc").strip():
                raise ValueError("Empty Maven signature")
        if bundle.read(prefix + ".aar") != (directory / aar_name).read_bytes():
            raise ValueError("Maven AAR differs from the GitHub AAR")
        pom = ET.fromstring(bundle.read(prefix + ".pom"))
        namespace = {"m": "http://maven.apache.org/POM/4.0.0"}
        expected = {"groupId": "org.lynxsdk.lynx", "artifactId": "lynxtextra",
                    "version": version}
        for field, value in expected.items():
            if pom.findtext("m:" + field, namespaces=namespace) != value:
                raise ValueError("Maven POM does not match package " + field)


def verify_package(platform, tag, source_sha, directory):
    for name in asset_names(platform, tag):
        if not (directory / name).is_file() or not (directory / name).stat().st_size:
            raise ValueError("Missing or empty release asset: " + name)
    if platform == "android":
        verify_android(directory, tag)
    elif platform == "harmony-snapshot":
        expected = release_utils.VERSION_RE.fullmatch(tag).group(1) + "-SNAPSHOT"
        with tarfile.open(directory / asset_names(platform, tag)[0], "r:gz") as archive:
            entry = archive.getmember("package/oh-package.json5")
            if not entry.isfile() or entry.size > 1024 * 1024:
                raise ValueError("Invalid HAR package descriptor")
            with archive.extractfile(entry) as descriptor:
                info = json.load(descriptor)
        if info.get("name") != "@lynx/lynxtextra" or info.get("version") != expected:
            raise ValueError("Harmony snapshot package identity mismatch")
    elif platform in ("macos", "macos-snapshot"):
        version = release_utils.VERSION_RE.fullmatch(tag).group(1)
        if platform == "macos-snapshot":
            version += "-SNAPSHOT"
        with tarfile.open(directory / asset_names(platform, tag)[0], "r:gz") as archive:
            metadata = archive.getmember("sdk.json")
            library = archive.getmember("lib/liblynxtextra.dylib")
            license_file = archive.getmember("LICENSE")
            headers = any(entry.isfile() and entry.size and entry.name.startswith("public/textra/")
                          and entry.name.endswith(".h") for entry in archive.getmembers())
            if (not headers or metadata.size > 1024 * 1024
                    or not all(entry.isfile() and entry.size
                               for entry in (metadata, library, license_file))):
                raise ValueError("Incomplete macOS SDK archive")
            with archive.extractfile(metadata) as descriptor:
                info = json.load(descriptor)
        if (info.get("schema") != 1 or info.get("platform") != "macos"
                or info.get("source_sha") != source_sha or info.get("version") != version
                or info.get("publish_registries") is not False):
            raise ValueError("macOS SDK metadata does not match the source or package channel")
    elif platform in ("ios", "ios-snapshot"):
        version = release_utils.VERSION_RE.fullmatch(tag).group(1)
        if platform == "ios-snapshot":
            version += "-SNAPSHOT"
        spec = directory / "LynxTextra.podspec.json"
        if json.loads(spec.read_text()).get("version") != version:
            raise ValueError("Podspec version does not match the package channel")
        release_utils.verify_archive(directory / asset_names(platform, tag)[0], spec)


def package_manifest(repository, platform, tag, source_sha, directory):
    verify_package(platform, tag, source_sha, directory)
    return {
        "schema": 1, "repository": repository, "platform": platform,
        "tag": tag, "source_sha": source_sha,
        "files": {name: {"sha256": release_utils.sha256(directory / name),
                         "size": (directory / name).stat().st_size}
                  for name in asset_names(platform, tag)},
    }


def restore(repository, platform, tag, source_sha, directory, require_existing):
    data = release_utils.release(repository, tag)
    require_source(repository, tag, source_sha)
    names = {asset["name"] for asset in data["assets"]}
    manifest = manifest_name(platform, tag)
    expected = set(asset_names(platform, tag))
    if manifest not in names:
        if require_existing or names & expected:
            raise ValueError("No complete package manifest; refusing to rebuild or publish")
        return False
    if not expected <= names:
        raise ValueError("Manifest exists but release package assets are missing")
    # Verify in isolation before exposing any files to a publisher.
    with tempfile.TemporaryDirectory(prefix="textra-package-") as temporary:
        staging = Path(temporary)
        for name in [manifest, *sorted(expected)]:
            release_utils.download(repository, tag, name, staging)
        actual = json.loads((staging / manifest).read_text())
        wanted = package_manifest(repository, platform, tag, source_sha, staging)
        if actual != wanted:
            raise ValueError("Release package manifest, source or checksum mismatch")
        directory.mkdir(parents=True, exist_ok=True)
        for name in [manifest, *sorted(expected)]:
            shutil.copyfile(staging / name, directory / name)
    return True


def upload(repository, platform, tag, source_sha, directory):
    release_utils.release(repository, tag)
    require_source(repository, tag, source_sha)
    manifest = package_manifest(repository, platform, tag, source_sha, directory)
    destination = directory / manifest_name(platform, tag)
    destination.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n")
    # The manifest is the completion marker. Never publish it before all files.
    for name in [*asset_names(platform, tag), destination.name]:
        release_utils.upload_asset(repository, tag, directory / name)


def require_stable(repository, tag):
    if release_utils.publication_policy(repository, tag)["publish_registries"] != "true":
        raise ValueError("Registry publication requires a regular GitHub Release")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", choices=["restore", "upload", "require-stable"])
    parser.add_argument("--repository", required=True)
    parser.add_argument("--tag", required=True)
    parser.add_argument("--platform", choices=["android", "android-snapshot", "ios", "ios-snapshot",
                                               "harmony", "harmony-snapshot", "macos", "macos-snapshot"])
    parser.add_argument("--source-sha")
    parser.add_argument("--directory", type=Path)
    parser.add_argument("--require-existing", action="store_true")
    args = parser.parse_args()
    if args.command == "require-stable":
        require_stable(args.repository, args.tag)
        return
    if not all([args.platform, args.source_sha, args.directory]):
        parser.error("Package operations require platform, source-sha and directory")
    arguments = (args.repository, args.platform, args.tag, args.source_sha,
                 args.directory)
    if args.command == "upload":
        upload(*arguments)
        return
    restored = restore(*arguments, args.require_existing)
    if os.environ.get("GITHUB_OUTPUT"):
        with Path(os.environ["GITHUB_OUTPUT"]).open("a") as output:
            output.write("restored=" + str(restored).lower() + "\n")
    print(json.dumps({"restored": restored}))


if __name__ == "__main__":
    main()
