#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Daily orchestration, packaged binding and paired benchmark protocol tests."""
from datetime import datetime, timezone
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "test/daily"))
spec = importlib.util.spec_from_file_location(
    "daily_release", ROOT / "tools/daily_release.py"
)
daily = importlib.util.module_from_spec(spec)
spec.loader.exec_module(daily)
import compare as benchmark

SHA = "a" * 40
TAG = "v0.0.1-daily.20261210.g" + SHA[:12]


def manifest():
    assets = {
        f"sdk-{p}.tar.gz": dict(sha256="b" * 64, size=10) for p in daily.PLATFORMS
    }
    assets.update(
        {
            f"performance-{p}.tar.gz": dict(sha256="b" * 64, size=10)
            for p in daily.RUNTIME
        }
    )
    return dict(
        schema=1,
        tag=TAG,
        source_sha=SHA,
        platforms={p: {} for p in daily.PLATFORMS},
        assets=assets,
    )


class ReleaseTest(unittest.TestCase):
    def test_first_daily_pins_main_without_parent_baseline(self):
        with patch.object(
            daily.gh, "github_api", return_value={"object": {"sha": SHA}}
        ), patch.object(daily, "previous_daily", return_value=None):
            result = daily.plan(
                "lynx-family/lynx-textra", datetime(2026, 12, 10, tzinfo=timezone.utc)
            )
        self.assertTrue(result["changed"])
        self.assertEqual(result["source_sha"], SHA)
        self.assertIsNone(result["previous"])
        self.assertEqual(result["tag"], TAG)
        self.assertFalse(result["publish_registries"])

    def test_unchanged_main_never_creates_release(self):
        with patch.object(
            daily.gh, "github_api", return_value={"object": {"sha": SHA}}
        ) as api, patch.object(daily, "previous_daily", return_value=manifest()):
            result = daily.plan("lynx-family/lynx-textra")
            self.assertFalse(result["changed"])
            api.reset_mock()
            daily.reserve("lynx-family/lynx-textra", result)
            api.assert_not_called()

    def test_latest_complete_package_excludes_partial_and_non_daily(self):
        complete = dict(
            tag_name=TAG,
            prerelease=True,
            draft=False,
            assets=[{"name": "daily-manifest.json"}],
            published_at="2026-12-10",
            id=1,
        )
        partial = dict(
            complete, tag_name=TAG.replace("20261210", "20261211"), assets=[], id=2
        )
        regular = dict(complete, tag_name="v1.0.0", prerelease=False, id=3)

        def api(repo, path, **kwargs):
            return (
                [complete, partial, regular]
                if path.startswith("releases?")
                else {"object": {"type": "commit", "sha": SHA}}
            )

        with patch.object(daily.gh, "github_api", side_effect=api), patch.object(
            daily, "read_asset", return_value=manifest()
        ):
            self.assertEqual(
                daily.previous_daily("lynx-family/lynx-textra")["tag"], TAG
            )

    def test_moved_baseline_tag_is_rejected(self):
        complete = dict(
            tag_name=TAG,
            prerelease=True,
            draft=False,
            assets=[{"name": "daily-manifest.json"}],
            published_at="2026-12-10",
            id=1,
        )
        with patch.object(
            daily.gh,
            "github_api",
            side_effect=[[complete], {"object": {"type": "commit", "sha": "c" * 40}}],
        ), patch.object(daily, "read_asset", return_value=manifest()):
            with self.assertRaisesRegex(ValueError, "moved"):
                daily.previous_daily("lynx-family/lynx-textra")

    def test_manifest_requires_all_four_sdks_and_three_hosts(self):
        self.assertEqual(daily.validate_manifest(manifest(), TAG)["source_sha"], SHA)
        for name in manifest()["assets"]:
            data = manifest()
            del data["assets"][name]
            with self.assertRaises(ValueError):
                daily.validate_manifest(data, TAG)

    def test_candidate_can_run_before_harmony_finishes(self):
        release = dict(assets=[{"name": "daily-ios.json"}])
        marker = dict(
            schema=1,
            tag=TAG,
            source_sha=SHA,
            platform="ios",
            assets={k: v for k, v in manifest()["assets"].items() if "-ios." in k},
        )
        with patch.object(daily, "require_daily", return_value=release), patch.object(
            daily, "read_asset", return_value=marker
        ) as read:
            candidate = daily.candidate_manifest("repo", manifest(), "ios")
            self.assertEqual(candidate, marker)
            read.assert_called_once_with("repo", TAG, "daily-ios.json")
            with self.assertRaises(ValueError):
                daily.candidate_manifest("repo", manifest(), "android")
            marker["source_sha"] = "c" * 40
            with self.assertRaises(ValueError):
                daily.candidate_manifest("repo", manifest(), "ios")
            marker["source_sha"] = SHA
            del marker["assets"]["performance-ios.tar.gz"]
            with self.assertRaises(ValueError):
                daily.candidate_manifest("repo", manifest(), "ios")

    def test_invalid_sealed_candidate_cannot_fall_back_to_platform(self):
        release = dict(assets=[{"name": "daily-manifest.json"}])
        invalid = manifest()
        del invalid["assets"]["sdk-harmony.tar.gz"]
        with patch.object(daily, "require_daily", return_value=release), patch.object(
            daily, "read_asset", return_value=invalid
        ) as read:
            with self.assertRaises(ValueError):
                daily.candidate_manifest("repo", manifest(), "ios")
            read.assert_called_once_with("repo", TAG, "daily-manifest.json")

    def test_partial_release_reports_available_platforms(self):
        release = dict(id=1, assets=[{"name": "daily-ios.json"}])
        env = dict(GITHUB_RUN_ID="5", GITHUB_RUN_ATTEMPT="1", GITHUB_STEP_SUMMARY="")
        with tempfile.TemporaryDirectory() as temp, patch.dict(
            daily.os.environ, env
        ), patch.object(daily, "require_daily", return_value=release), patch.object(
            daily.gh, "github_api"
        ) as api, patch.object(daily.gh, "upload_asset") as upload:
            directory = Path(temp)
            ios = directory / "ios"
            ios.mkdir()
            (ios / "summary.md").write_text("iOS results")
            (ios / "report.json").write_text(json.dumps(dict(candidate=SHA, passed=True)))
            self.assertFalse(daily.publish_report("repo", dict(manifest(), previous=None), directory))
            self.assertEqual(upload.call_count, 2)
            body = api.call_args.kwargs["payload"]["body"]
            self.assertIn("Incomplete SDK set", body)
            self.assertIn("iOS results", body)
            self.assertEqual(body.count("Unavailable:"), 2)

    def test_download_rejects_changed_bytes(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            with patch.object(
                daily.gh,
                "download",
                side_effect=lambda repo, tag, name, dest: (
                    Path(dest) / name
                ).write_bytes(b"corrupt"),
            ):
                with self.assertRaisesRegex(ValueError, "checksum"):
                    daily.download(
                        "lynx-family/lynx-textra", manifest(), "sdk-ios.tar.gz", folder
                    )

    def test_daily_promoted_to_stable_still_cannot_publish_registries(self):
        with patch.object(daily.gh, "release", return_value={"prerelease": False}) as release:
            with self.assertRaisesRegex(ValueError, "only to GitHub"):
                daily.gh.publication_policy("lynx-family/lynx-textra", TAG)
            release.assert_not_called()

    def test_unsafe_tar_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            archive = folder / "bad.tar.gz"
            with tarfile.open(archive, "w:gz") as out:
                info = tarfile.TarInfo("../escape")
                info.size = 1
                out.addfile(info, io.BytesIO(b"x"))
            with self.assertRaisesRegex(ValueError, "unsafe"):
                benchmark.unpack(archive, folder / "out")

    def test_archive_host_must_bind_exact_published_sdk(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            sdk, host = folder / "sdk", folder / "host"
            (sdk / "lib").mkdir(parents=True)
            host.mkdir()
            binary = sdk / "lib/liblynxtextra.dylib"
            binary.write_bytes(b"SDK")
            (sdk / "sdk.json").write_text(
                json.dumps(dict(source_sha=SHA, platform="macos"))
            )
            data = dict(
                schema=1,
                source_sha=SHA,
                platform="macos",
                files={},
                sdk_records=[
                    dict(
                        path="runtime/liblynxtextra.dylib",
                        sha256=hashlib.sha256(b"SDK").hexdigest(),
                    )
                ],
            )
            (host / "host.json").write_text(json.dumps(data))
            benchmark.verify_host(host, sdk, "macos", manifest())
            binary.write_bytes(b"DIFFERENT SDK")
            with self.assertRaisesRegex(ValueError, "different SDK"):
                benchmark.verify_host(host, sdk, "macos", manifest())


class BenchmarkTest(unittest.TestCase):
    def setUp(self):
        self.hosts = {
            v: dict(
                source_sha=SHA,
                metadata=dict(benchmark="b", dependencies="d", fonts="f", arch="arm64"),
            )
            for v in ["baseline", "candidate"]
        }
        self.cases = [dict(id="latin", text="Hello", rtl=False, primary="default")]
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.out = Path(self.temporary.name)
        self.requests = []

    def response(self, request, multiplier=1, pixels="456"):
        self.requests.append(request)
        timing = dict(setup=1.0, layout=10.0, draw=5.0, cleanup=2.0, total=18.0)
        return dict(
            request_id=request["request_id"],
            revision=SHA,
            case=request["case"]["id"],
            cache_disabled=request["cache_disabled"],
            identity=dict(
                backend=request["backend"], **self.hosts["candidate"]["metadata"]
            ),
            output=dict(geometry="123", pixels=pixels),
            batches=[
                {k: v * multiplier for k, v in timing.items()}
                for _ in range(request["batches"])
            ],
        )

    def invoke(self, version, requests):
        for request in requests:
            yield self.response(request)

    def test_paired_layout_draw_total_all_recorded(self):
        result = benchmark.compare(
            self.hosts, self.cases, "macos", True, self.out, self.invoke
        )
        self.assertTrue(result["passed"])
        self.assertEqual(len(self.requests), 16)
        self.assertEqual(result["cases"][0]["draw"]["paired_percent"], 0)
        self.assertEqual(result["cases"][0]["total"]["candidate_us"], 18)
        self.assertEqual(self.requests[0]["iterations"], 100)
        self.assertEqual(self.requests[0]["warmup"], 20)

    def test_first_daily_only_records_current_baseline(self):
        hosts = {"candidate": self.hosts["candidate"]}
        result = benchmark.compare(
            hosts, self.cases, "macos", True, self.out, self.invoke
        )
        self.assertTrue(result["passed"])
        self.assertEqual(len(self.requests), 8)
        self.assertEqual(result["cases"][0]["status"], "baseline")
        self.assertNotIn("baseline_us", result["cases"][0]["layout"])

    def test_regression_requires_independent_confirmation(self):
        def invoke(version, requests):
            for r in requests:
                yield self.response(r, 1.2 if version == "candidate" else 1)

        result = benchmark.compare(
            self.hosts, self.cases, "macos", True, self.out, invoke
        )
        self.assertFalse(result["passed"])
        self.assertEqual(result["decision_stage"], "confirmation")
        self.assertEqual(len(self.requests), 48)
        self.assertEqual(result["rounds"], 16)
        self.assertEqual(result["initial_cases"][0]["status"], "regression")

    def test_changed_output_never_retries_timing(self):
        def invoke(version, requests):
            for r in requests:
                yield self.response(r, pixels="1" if version == "candidate" else "2")

        result = benchmark.compare(
            self.hosts, self.cases, "macos", True, self.out, invoke
        )
        self.assertFalse(result["passed"])
        self.assertEqual(result["decision_stage"], "initial")
        self.assertEqual(result["cases"][0]["status"], "output_changed")

    def test_output_change_between_independent_stages_cannot_pass(self):
        def invoke(version, requests):
            for r in requests:
                confirmation = len(self.requests) >= 16
                yield self.response(
                    r,
                    1 if confirmation else 1.2 if version == "candidate" else 1,
                    pixels="999" if confirmation else "456",
                )

        result = benchmark.compare(
            self.hosts, self.cases, "macos", True, self.out, invoke
        )
        self.assertFalse(result["passed"])
        self.assertTrue(result["issues"])

    def test_protocol_failure_is_not_a_performance_pass(self):
        def invoke(version, requests):
            for r in requests:
                response = self.response(r)
                response["request_id"] = "stale"
                yield response

        result = benchmark.compare(
            self.hosts, self.cases, "macos", True, self.out, invoke
        )
        self.assertFalse(result["passed"])
        self.assertTrue(result["issues"])
        self.assertEqual(len(self.requests), 1)

    def test_manifest_coverage(self):
        cases = json.loads((ROOT / "test/perf/cases.json").read_text())["cases"]
        self.assertEqual(len(cases), 35)
        self.assertTrue(benchmark.is_mixed_marks_upgrade(cases[:-2], cases))
        self.assertFalse(benchmark.is_mixed_marks_upgrade(cases, cases))
        self.assertFalse(benchmark.is_mixed_marks_upgrade(cases[2:], cases))
        self.assertEqual(
            sum(len(scopes) for scopes in benchmark.COVERAGE.values()) * len(cases), 315
        )
        for scopes in benchmark.COVERAGE.values():
            self.assertEqual([disabled for _, disabled in scopes], [True, False, True])

    def test_workflow_is_daily_only_two_stages(self):
        text = (ROOT / ".github/workflows/daily.yml").read_text()
        self.assertIn("0 17 * * *", text)
        self.assertNotIn("pull_request:", text)
        self.assertNotIn("publish-maven", text)
        self.assertNotIn("publish_specs", text)
        self.assertNotIn("ohpm publish", text)
        self.assertIn("complete-packages:", text)
        tests = text[text.index("  performance:") : text.index("  report:")]
        self.assertIn("compare.py", tests)
        self.assertIn("- build-sdk", tests)
        self.assertNotIn("complete-packages", tests)
        self.assertNotIn("actions/setup-python", text[text.index("  build-harmony:"):])
        self.assertIn("android_sdk.sh --install", text)
        self.assertIn("android_sdk.sh", tests)
        self.assertNotIn("needs.complete-packages.result == 'success'", text)
        self.assertNotIn("build_sdk.py", tests)
        self.assertNotIn("package.py", tests)
        for workflow in ["release.yml", "harmony_release.yaml"]:
            self.assertIn(
                "!startsWith(github.event.release.tag_name || inputs.tag, 'v0.0.1-daily.')",
                (ROOT / ".github/workflows" / workflow).read_text(),
            )


if __name__ == "__main__":
    unittest.main()
