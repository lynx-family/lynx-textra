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
import shutil
import subprocess
import tempfile
from urllib.error import HTTPError
from urllib.parse import quote, urlencode
from urllib.request import Request, urlopen
import zipfile


STABLE_VERSION_PATTERN = r"(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)"
VERSION_RE = re.compile(
    rf"v?({STABLE_VERSION_PATTERN}(?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?)\Z"
)
REPOSITORY_RE = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+\Z")
# A 0.0.0 prerelease is below CocoaPods' default external dependency floor (>= 0).
VALIDATION_TAG_RE = re.compile(r"v?(0\.0\.1-alpha\.(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*))*)\Z")
COMMIT_RE = re.compile(r"[0-9a-fA-F]{40}\Z")


def repository_path(repository):
    if (not REPOSITORY_RE.fullmatch(repository)
            or any(part in (".", "..") for part in repository.split("/"))):
        raise ValueError("Invalid GitHub repository")
    return "repos/" + repository


def github_request(url, *, method="GET", data=None,
                   accept="application/vnd.github+json", headers=None):
    request = Request(url, method=method, data=data, headers={
        "Accept": accept,
        "User-Agent": "textra-release-tools",
        "X-GitHub-Api-Version": "2022-11-28",
        **(headers or {}),
    })
    token = os.environ.get("GH_TOKEN")
    if token:
        # Asset downloads can redirect to signed URLs on a different host.
        request.add_unredirected_header("Authorization", "Bearer " + token)
    elif method != "GET":
        raise ValueError("Writing GitHub releases requires GH_TOKEN")
    return urlopen(request, timeout=60)


def github_api(repository, path, *, method="GET", payload=None, missing_ok=False):
    """Only an HTTP 404 may mean an optional resource is absent."""
    url = "https://api.github.com/" + repository_path(repository) + "/" + path
    data = json.dumps(payload).encode("utf-8") if payload is not None else None
    headers = {"Content-Type": "application/json"} if data is not None else None
    try:
        with github_request(url, method=method, data=data, headers=headers) as response:
            return json.load(response)
    except HTTPError as error:
        if missing_ok and method == "GET" and error.code == 404:
            error.close()
            return None
        raise


def tag_commit(repository, reference):
    """Peel lightweight or annotated tags, refusing non-commit objects."""
    seen = set()
    target = reference.get("object", {})
    for _ in range(16):
        kind, sha = target.get("type"), target.get("sha", "")
        if not isinstance(sha, str) or not COMMIT_RE.fullmatch(sha):
            break
        sha = sha.lower()
        if kind == "commit":
            return sha
        if kind != "tag" or sha in seen:
            break
        seen.add(sha)
        target = github_api(repository, "git/tags/" + sha).get("object", {})
    raise ValueError("Validation tag must resolve to a commit")


def require_validation_release(repository, data, tag, source_sha):
    if (not isinstance(data, dict) or data.get("tag_name") != tag
            or data.get("draft") is not False or data.get("prerelease") is not True):
        raise ValueError("Existing validation release must be a published prerelease")
    target = data.get("target_commitish")
    if not isinstance(target, str) or not target:
        raise ValueError("Validation release has no target commit")
    if COMMIT_RE.fullmatch(target):
        actual_sha = target.lower()
    else:
        actual_sha = github_api(repository, "commits/" + quote(target, safe="")).get("sha")
    if actual_sha != source_sha:
        raise ValueError("Validation release targets a different source commit")


def create_then_confirm(repository, path, payload, read_path):
    """An ambiguous write is resolved by reading, never a second blind write."""
    write_error = None
    try:
        github_api(repository, path, method="POST", payload=payload)
    except (OSError, ValueError) as error:
        write_error = error
    actual = github_api(repository, read_path, missing_ok=True)
    if actual is None:
        if write_error is not None:
            raise write_error
        raise ValueError("Created GitHub resource could not be confirmed")
    return actual


def prepare_validation(repository, tag, source_sha):
    """Create an isolated prerelease using the run's own GITHUB_TOKEN.

    The workflow must set GH_TOKEN to github.token, not an App or personal token:
    repository-token release events do not recursively trigger other releases.
    """
    version = VALIDATION_TAG_RE.fullmatch(tag)
    repository_path(repository)
    if not version:
        raise ValueError("Validation requires a 0.0.1-alpha.<numbers> prerelease tag")
    if not COMMIT_RE.fullmatch(source_sha):
        raise ValueError("Validation source must be a full 40-character commit SHA")
    if not os.environ.get("GH_TOKEN"):
        raise ValueError("GH_TOKEN must explicitly contain the workflow's GITHUB_TOKEN")
    source_sha = source_sha.lower()
    if github_api(repository, "commits/" + source_sha).get("sha") != source_sha:
        raise ValueError("Validation source commit could not be confirmed")

    tag_path = "git/ref/tags/" + tag
    release_path = "releases/tags/" + tag
    reference = github_api(repository, tag_path, missing_ok=True)
    existing = github_api(repository, release_path, missing_ok=True)
    if reference is not None and tag_commit(repository, reference) != source_sha:
        raise ValueError("Refusing to move an existing validation tag")
    if existing is not None:
        require_validation_release(repository, existing, tag, source_sha)
        if reference is None:
            raise ValueError("Existing validation release has no matching tag")

    if reference is None:
        reference = create_then_confirm(
            repository, "git/refs", {"ref": "refs/tags/" + tag, "sha": source_sha}, tag_path
        )
        if tag_commit(repository, reference) != source_sha:
            raise ValueError("Created validation tag points to a different commit")
    if existing is None:
        existing = create_then_confirm(repository, "releases", {
            "tag_name": tag,
            "target_commitish": source_sha,
            "name": "iOS binary package validation " + tag,
            "body": "Isolated iOS publication verification for source commit " + source_sha + ".",
            "draft": False,
            "prerelease": True,
            "make_latest": "false",
        }, release_path)
    require_validation_release(repository, existing, tag, source_sha)
    final_reference = github_api(repository, tag_path)
    if tag_commit(repository, final_reference) != source_sha:
        raise ValueError("Validation tag changed during release preparation")
    return {"tag": tag, "version": version.group(1), "checkout_ref": source_sha}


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
    if not VERSION_RE.fullmatch(tag):
        raise ValueError("Invalid GitHub release tag")
    data = github_api(repository, "releases/tags/" + tag)
    if not isinstance(data, dict) or data.get("tag_name") != tag or data.get("draft") is not False:
        raise ValueError("The release must already be published before installing its binary pod")
    return data


def publication_policy(repository, tag, expected_channel=None):
    if tag.lstrip("v").startswith("0.0.1-daily."):
        raise ValueError("Daily packages are published only to GitHub")
    data = release(repository, tag)
    prerelease = data.get("prerelease")
    if not isinstance(prerelease, bool):
        raise ValueError("GitHub Release has no boolean prerelease status")
    version = VERSION_RE.fullmatch(tag).group(1)
    if version.upper().endswith("-SNAPSHOT"):
        raise ValueError("Release tags must omit the registry SNAPSHOT suffix")
    channel = "prerelease" if prerelease else "stable"
    if expected_channel and channel != expected_channel:
        raise ValueError("GitHub Release channel does not match " + expected_channel)
    if not prerelease:
        if not re.fullmatch(STABLE_VERSION_PATTERN, version):
            raise ValueError("Regular Release versions must have the format a.b.c without a suffix")
        names = {asset["name"] for asset in data.get("assets", [])}
        snapshot_assets = {
            f"textra-{platform}-snapshot-{tag}.manifest.json"
            for platform in ("android", "ios", "harmony", "macos")
        }
        snapshot_assets.add(f"lynxtextra-harmony-{version}-SNAPSHOT.har")
        if names & snapshot_assets:
            raise ValueError("This tag contains Snapshot packages. Use a new tag for a regular Release.")
    return {
        "publish_registries": str(not prerelease).lower(),
        "channel": channel,
        "registry_version": version + "-SNAPSHOT" if prerelease else version,
    }


def download(repository, tag, filename, directory):
    if filename in ("", ".", "..") or Path(filename).name != filename or "\\" in filename:
        raise ValueError("Release asset name must be a filename")
    assets = [asset for asset in release(repository, tag)["assets"] if asset["name"] == filename]
    if len(assets) != 1 or assets[0].get("state") != "uploaded":
        raise ValueError("Expected one uploaded release asset named " + filename)
    asset = assets[0]
    asset_id, size = asset.get("id"), asset.get("size")
    if type(asset_id) is not int or asset_id <= 0 or type(size) is not int or size < 0:
        raise ValueError("Invalid GitHub release asset metadata")
    url = f"https://api.github.com/{repository_path(repository)}/releases/assets/{asset_id}"
    directory = Path(directory)
    with tempfile.TemporaryDirectory(prefix=".textra-download-", dir=directory) as work:
        staging = Path(work) / filename
        with github_request(url, accept="application/octet-stream") as response, staging.open("wb") as output:
            shutil.copyfileobj(response, output)
        if staging.stat().st_size != size:
            raise ValueError("Downloaded release asset size does not match GitHub metadata: " + filename)
        staging.replace(directory / filename)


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
    data = release(repository, tag)
    if path.name in {asset["name"] for asset in data["assets"]}:
        compare_asset(repository, tag, path)
        return
    release_id = data.get("id")
    if type(release_id) is not int or release_id <= 0:
        raise ValueError("Invalid GitHub release ID")
    url = f"https://uploads.github.com/{repository_path(repository)}/releases/{release_id}/assets"
    url += "?" + urlencode({"name": path.name})
    try:
        with path.open("rb") as asset:
            headers = {
                "Content-Type": "application/octet-stream",
                "Content-Length": str(os.fstat(asset.fileno()).st_size),
            }
            with github_request(url, method="POST", data=asset, headers=headers) as response:
                response.read()
    except OSError:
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
    policy = commands.add_parser("publication-policy")
    policy.add_argument("--tag", required=True)
    policy.add_argument("--repository", required=True)
    policy.add_argument("--expected-channel", choices=["prerelease", "stable"])
    policy.add_argument("--github-output", type=Path)
    validation = commands.add_parser("prepare-validation")
    validation.add_argument("--tag", required=True)
    validation.add_argument("--repository", required=True)
    validation.add_argument("--source-sha", required=True)
    validation.add_argument("--github-output", type=Path)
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
    elif args.command == "publication-policy":
        result = publication_policy(args.repository, args.tag, args.expected_channel)
    elif args.command == "prepare-validation":
        result = prepare_validation(args.repository, args.tag, args.source_sha)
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
