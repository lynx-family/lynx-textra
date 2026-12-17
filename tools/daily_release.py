#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Immutable, GitHub-only Daily SDK releases and their complete-package baseline."""
import argparse
from datetime import datetime, timedelta, timezone
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from urllib.parse import quote

sys.path.insert(0, str(Path(__file__).resolve().parent / "ios_tools"))
import release_utils as gh

PREFIX = "v0.0.1-daily."
TAG = re.compile(r"v0\.0\.1-daily\.[0-9]{8}\.g[0-9a-f]{12}\Z")
PLATFORMS = ("ios", "android", "harmony", "macos")
RUNTIME = ("ios", "android", "macos")


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def read_asset(repository, tag, name):
    with tempfile.TemporaryDirectory() as directory:
        gh.download(repository, tag, name, directory)
        return json.loads((Path(directory) / name).read_text())


def validate_manifest(data, tag):
    if (
        not isinstance(data, dict)
        or data.get("schema") != 1
        or data.get("tag") != tag
        or not TAG.fullmatch(tag)
        or not tag.endswith(".g" + data.get("source_sha", "")[:12])
        or not gh.COMMIT_RE.fullmatch(data.get("source_sha", ""))
        or set(data.get("platforms", {})) != set(PLATFORMS)
    ):
        raise ValueError("invalid complete Daily manifest: " + tag)
    expected = {"sdk-" + p + ".tar.gz" for p in PLATFORMS} | {
        "performance-" + p + ".tar.gz" for p in RUNTIME
    }
    records = data.get("assets", {})
    if set(records) != expected or any(
        not re.fullmatch("[0-9a-f]{64}", v.get("sha256", ""))
        or type(v.get("size")) is not int
        or v["size"] <= 0
        for v in records.values()
    ):
        raise ValueError("Daily manifest has incomplete/checksum-less assets")
    return data


def previous_daily(repository):
    releases = []
    for page in range(1, 101):
        items = gh.github_api(repository, f"releases?per_page=100&page={page}")
        if not isinstance(items, list):
            raise ValueError("invalid GitHub release listing")
        releases.extend(
            r
            for r in items
            if TAG.fullmatch(r.get("tag_name", ""))
            and not r.get("draft")
            and r.get("prerelease") is True
            and any(a.get("name") == "daily-manifest.json" for a in r.get("assets", []))
        )
        if len(items) < 100:
            break
    else:
        raise ValueError("Daily release listing exceeded pagination limit")
    if not releases:
        return None
    release = max(releases, key=lambda r: (r["published_at"], r["id"]))
    tag = release["tag_name"]
    data = validate_manifest(read_asset(repository, tag, "daily-manifest.json"), tag)
    reference = gh.github_api(repository, "git/ref/tags/" + quote(tag, safe=""))
    if gh.tag_commit(repository, reference) != data["source_sha"]:
        raise ValueError("previous Daily tag has moved")
    return data


def plan(repository, now=None):
    if not gh.REPOSITORY_RE.fullmatch(repository):
        raise ValueError("invalid repository")
    source = gh.github_api(repository, "git/ref/heads/main")["object"]["sha"]
    if not gh.COMMIT_RE.fullmatch(source):
        raise ValueError("invalid main commit")
    previous = previous_daily(repository)
    changed = previous is None or previous["source_sha"] != source
    day = (now or datetime.now(timezone(timedelta(hours=8)))).strftime("%Y%m%d")
    return dict(
        schema=1,
        changed=changed,
        source_sha=source,
        previous=previous,
        tag=PREFIX + day + ".g" + source[:12],
        publish_registries=False,
    )


def require_daily(repository, tag, source):
    if not TAG.fullmatch(tag) or not gh.COMMIT_RE.fullmatch(source):
        raise ValueError("invalid Daily identity")
    release = gh.github_api(repository, "releases/tags/" + quote(tag, safe=""))
    if release.get("draft") is not False or release.get("prerelease") is not True:
        raise ValueError("Daily assets require a published prerelease")
    reference = gh.github_api(repository, "git/ref/tags/" + quote(tag, safe=""))
    if gh.tag_commit(repository, reference) != source:
        raise ValueError("Daily source/tag mismatch")
    return release


def reserve(repository, data):
    if not data["changed"]:
        return
    tag, source = data["tag"], data["source_sha"]
    ref_path, release_path = "git/ref/tags/" + tag, "releases/tags/" + tag
    ref = gh.github_api(repository, ref_path, missing_ok=True)
    if ref is None:
        ref = gh.create_then_confirm(
            repository, "git/refs", {"ref": "refs/tags/" + tag, "sha": source}, ref_path
        )
    if gh.tag_commit(repository, ref) != source:
        raise ValueError("refusing to move Daily tag")
    release = gh.github_api(repository, release_path, missing_ok=True)
    if release is None:
        gh.create_then_confirm(
            repository,
            "releases",
            dict(
                tag_name=tag,
                target_commitish=source,
                name="Daily " + tag,
                body="Daily SDK build in progress. GitHub assets only; no registry publication.",
                draft=False,
                prerelease=True,
                make_latest="false",
            ),
            release_path,
        )
    require_daily(repository, tag, source)


def upload_platform(repository, tag, source, platform, directory):
    require_daily(repository, tag, source)
    names = ["sdk-" + platform + ".tar.gz"] + (
        ["performance-" + platform + ".tar.gz"] if platform in RUNTIME else []
    )
    records = {
        name: dict(
            sha256=digest(directory / name), size=(directory / name).stat().st_size
        )
        for name in names
    }
    data = dict(schema=1, tag=tag, source_sha=source, platform=platform, assets=records)
    marker = directory / ("daily-" + platform + ".json")
    marker.write_text(json.dumps(data, sort_keys=True, indent=2) + "\n")
    for name in names + [marker.name]:
        gh.upload_asset(repository, tag, directory / name)


def seal(repository, data, output):
    tag, source = data["tag"], data["source_sha"]
    release = require_daily(repository, tag, source)
    available = {a["name"]: a for a in release["assets"]}
    records, platforms = {}, {}
    for platform in PLATFORMS:
        p = platform_marker(repository, data, platform)
        for name, record in p["assets"].items():
            asset = available.get(name, {})
            if asset.get("size") != record["size"] or (
                asset.get("digest") and asset["digest"] != "sha256:" + record["sha256"]
            ):
                raise ValueError("uploaded Daily asset changed: " + name)
        records.update(p["assets"])
        platforms[platform] = p
    result = dict(
        schema=1,
        tag=tag,
        source_sha=source,
        previous_tag=(data["previous"] or {}).get("tag"),
        assets=records,
        platforms=platforms,
        publish_registries=False,
    )
    validate_manifest(result, tag)
    output.write_text(json.dumps(result, sort_keys=True, indent=2) + "\n")
    gh.upload_asset(repository, tag, output)
    return result


def download(repository, manifest, name, directory):
    record = manifest["assets"][name]
    directory.mkdir(parents=True, exist_ok=True)
    gh.download(repository, manifest["tag"], name, directory)
    path = directory / name
    if digest(path) != record["sha256"] or path.stat().st_size != record["size"]:
        raise ValueError("Daily download checksum mismatch: " + name)
    return path


def platform_marker(repository, data, platform):
    marker_name = "daily-" + platform + ".json"
    marker = read_asset(repository, data["tag"], marker_name)
    if (
        marker.get("source_sha") != data["source_sha"]
        or marker.get("tag") != data["tag"]
        or marker.get("platform") != platform
    ):
        raise ValueError("Daily platform marker identity mismatch")
    expected = {"sdk-" + platform + ".tar.gz"}
    if platform in RUNTIME:
        expected.add("performance-" + platform + ".tar.gz")
    if set(marker.get("assets", {})) != expected:
        raise ValueError("Incomplete Daily platform marker")
    return marker


def restore_platform(repository, data, platform, directory):
    release = require_daily(repository, data["tag"], data["source_sha"])
    marker_name = "daily-" + platform + ".json"
    if not any(a["name"] == marker_name for a in release["assets"]):
        return False
    marker = platform_marker(repository, data, platform)
    for name in marker["assets"]:
        download(repository, marker, name, directory)
    return True


def candidate_manifest(repository, data, platform):
    release = require_daily(repository, data["tag"], data["source_sha"])
    if not any(a["name"] == "daily-manifest.json" for a in release["assets"]):
        # Runtime packages can be measured before all four SDKs are sealed.
        return platform_marker(repository, data, platform)
    manifest = validate_manifest(
        read_asset(repository, data["tag"], "daily-manifest.json"), data["tag"]
    )
    if manifest["source_sha"] != data["source_sha"]:
        raise ValueError("Downloaded Daily manifest differs from pinned main")
    return manifest


def publish_report(repository, data, directory):
    release = require_daily(repository, data["tag"], data["source_sha"])
    complete = any(a["name"] == "daily-manifest.json" for a in release["assets"])
    run = os.environ["GITHUB_RUN_ID"]
    attempt = os.environ["GITHUB_RUN_ATTEMPT"]
    if not run.isdigit() or not attempt.isdigit():
        raise ValueError("Invalid Actions report identity")
    lines = [
        "# Daily SDK performance",
        "",
        "Current: `" + data["source_sha"] + "`",
        "Previous: `"
        + (
            (data["previous"] or {}).get("source_sha")
            or "first Daily; no comparison"
        )
        + "`",
        "",
        "SDK assets are GitHub-only. No Maven, CocoaPods or OHPM publication.",
        "",
        "[Full logs](https://github.com/" + repository + "/actions/runs/" + run + ")",
        "",
    ]
    if not complete:
        lines += ["**Incomplete SDK set. This Daily is excluded from baselines.**", ""]
    passed = True
    for platform in RUNTIME:
        report = directory / platform / "report.json"
        summary = directory / platform / "summary.md"
        if not report.is_file() or not summary.is_file():
            passed = False
            lines += [
                "## " + platform,
                "Unavailable: test job did not produce a report.",
                "",
            ]
            continue
        result = json.loads(report.read_text())
        if result.get("candidate") not in (data["source_sha"], "unknown"):
            raise ValueError("Report source differs from Daily SDK")
        passed &= result.get("passed") is True
        lines += [summary.read_text(), ""]
        for file in (report, summary):
            asset = directory / (
                "performance-" + platform + "-" + run + "-" + attempt + file.suffix
            )
            asset.write_bytes(file.read_bytes())
            gh.upload_asset(repository, data["tag"], asset)
    text = "\n".join(lines)
    release = require_daily(repository, data["tag"], data["source_sha"])
    gh.github_api(
        repository,
        "releases/" + str(release["id"]),
        method="PATCH",
        payload={"body": text, "prerelease": True, "make_latest": "false"},
    )
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        Path(os.environ["GITHUB_STEP_SUMMARY"]).write_text(text)
    return passed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "command",
        choices=[
            "prepare",
            "seal",
            "upload-platform",
            "restore-platform",
            "download",
            "report",
        ],
    )
    parser.add_argument("--repository", required=True)
    parser.add_argument("--plan", type=Path, required=True)
    parser.add_argument("--platform", choices=PLATFORMS)
    parser.add_argument("--directory", type=Path)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.command == "prepare":
        data = plan(args.repository)
        reserve(args.repository, data)
        args.plan.write_text(json.dumps(data, indent=2) + "\n")
        if os.environ.get("GITHUB_OUTPUT"):
            with open(os.environ["GITHUB_OUTPUT"], "a") as stream:
                for k, v in dict(
                    changed=str(data["changed"]).lower(),
                    source_sha=data["source_sha"],
                    tag=data["tag"],
                ).items():
                    stream.write(k + "=" + v + "\n")
        print(json.dumps(data))
        return
    data = json.loads(args.plan.read_text())
    if args.command == "upload-platform":
        upload_platform(
            args.repository,
            data["tag"],
            data["source_sha"],
            args.platform,
            args.directory,
        )
    elif args.command == "restore-platform":
        restored = restore_platform(
            args.repository, data, args.platform, args.directory
        )
        if os.environ.get("GITHUB_OUTPUT"):
            with open(os.environ["GITHUB_OUTPUT"], "a") as out:
                out.write("restored=" + str(restored).lower() + "\n")
    elif args.command == "report":
        if not publish_report(args.repository, data, args.directory):
            raise SystemExit(1)
    elif args.command == "seal":
        seal(args.repository, data, args.output)
    else:
        manifest = candidate_manifest(args.repository, data, args.platform)
        for version, m in [("candidate", manifest), ("baseline", data["previous"])]:
            if m:
                download(
                    args.repository,
                    m,
                    "sdk-" + args.platform + ".tar.gz",
                    args.directory / version,
                )
                download(
                    args.repository,
                    m,
                    "performance-" + args.platform + ".tar.gz",
                    args.directory / version,
                )
                (args.directory / version / "manifest.json").write_text(
                    json.dumps(m, indent=2)
                )


if __name__ == "__main__":
    main()
