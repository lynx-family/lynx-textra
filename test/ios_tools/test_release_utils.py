# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

import importlib.util
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
from contextlib import redirect_stdout
import json
import plistlib
import zipfile


ROOT = Path(__file__).resolve().parents[2]
MODULE = importlib.util.spec_from_file_location(
    "release_utils", ROOT / "tools/ios_tools/release_utils.py"
)
release_utils = importlib.util.module_from_spec(MODULE)
MODULE.loader.exec_module(release_utils)


class FakeGithub:
    """Exercise gh's HTTP envelope without any external GitHub request."""
    repository = "lynx-family/lynx-textra"
    source_sha = "a" * 40
    tag = "0.0.1-alpha.207.20261202.1"

    def __init__(self):
        self.tags = {}
        self.tag_objects = {}
        self.releases = {}
        self.commits = {self.source_sha: self.source_sha, "main": self.source_sha}
        self.requests = []
        self.lost_responses = set()
        self.failed_requests = {}

    def seed(self, sha=None, *, prerelease=True, draft=False, target=None):
        self.tags[self.tag] = {"type": "commit", "sha": sha or self.source_sha}
        self.releases[self.tag] = {
            "tag_name": self.tag, "target_commitish": target or self.source_sha,
            "prerelease": prerelease, "draft": draft,
        }

    def __call__(self, arguments, *, input, text, stdout, stderr):
        assert arguments[:3] == ["gh", "api", "--include"]
        method = arguments[arguments.index("--method") + 1]
        endpoint = arguments[arguments.index("--method") + 2]
        assert endpoint.startswith("repos/" + self.repository + "/")
        path = endpoint.removeprefix("repos/" + self.repository + "/")
        payload = json.loads(input) if input is not None else None
        self.requests.append((method, path, payload))
        if (method, path) in self.failed_requests:
            status, data = self.failed_requests[(method, path)], {"message": "Request failed"}
        elif method == "GET" and path.startswith("commits/"):
            ref = path.removeprefix("commits/")
            status, data = (200, {"sha": self.commits[ref]}) if ref in self.commits else (404, {})
        elif method == "GET" and path.startswith("git/ref/tags/"):
            tag = path.removeprefix("git/ref/tags/")
            status, data = (200, {"object": self.tags[tag]}) if tag in self.tags else (404, {})
        elif method == "GET" and path.startswith("git/tags/"):
            sha = path.removeprefix("git/tags/")
            status, data = (200, {"object": self.tag_objects[sha]}) if sha in self.tag_objects else (404, {})
        elif method == "GET" and path.startswith("releases/tags/"):
            tag = path.removeprefix("releases/tags/")
            status, data = (200, self.releases[tag]) if tag in self.releases else (404, {})
        elif method == "POST" and path == "git/refs":
            tag = payload["ref"].removeprefix("refs/tags/")
            if tag in self.tags:
                status, data = 422, {"message": "Reference already exists"}
            else:
                self.tags[tag] = {"type": "commit", "sha": payload["sha"]}
                status, data = 201, {"object": self.tags[tag]}
        elif method == "POST" and path == "releases":
            tag = payload["tag_name"]
            if tag in self.releases:
                status, data = 422, {"message": "Release already exists"}
            else:
                self.releases[tag] = {key: value for key, value in payload.items() if key != "make_latest"}
                status, data = 201, self.releases[tag]
        else:
            raise AssertionError("Unexpected GitHub request: " + repr((method, path, payload)))
        response = "HTTP/2.0 " + str(status) + " Status\r\nContent-Type: application/json\r\n\r\n" + json.dumps(data)
        failed = status >= 400 or (method, path) in self.lost_responses
        return subprocess.CompletedProcess(arguments, 1 if failed else 0, response, "Lost response" if failed else "")


class PrepareValidationTest(unittest.TestCase):
    def setUp(self):
        self.github = FakeGithub()
        self.patch = mock.patch.object(subprocess, "run", side_effect=self.github)
        self.run = self.patch.start()
        self.addCleanup(self.patch.stop)
        self.environment = mock.patch.dict(os.environ, {"GH_TOKEN": "workflow-test-token"})
        self.environment.start()
        self.addCleanup(self.environment.stop)

    def prepare(self, **overrides):
        arguments = {"repository": self.github.repository, "tag": self.github.tag,
                     "source_sha": self.github.source_sha}
        arguments.update(overrides)
        return release_utils.prepare_validation(**arguments)

    def writes(self):
        return [request for request in self.github.requests if request[0] == "POST"]

    def test_creates_exact_commit_tag_and_non_latest_prerelease(self):
        self.assertEqual(self.prepare(), {"tag": self.github.tag,
                                         "version": self.github.tag,
                                         "checkout_ref": self.github.source_sha})
        tag_write, release_write = self.writes()
        self.assertEqual(tag_write[1:], ("git/refs", {"ref": "refs/tags/" + self.github.tag,
                                                     "sha": self.github.source_sha}))
        self.assertEqual(release_write[1], "releases")
        self.assertIs(release_write[2]["prerelease"], True)
        self.assertIs(release_write[2]["draft"], False)
        self.assertEqual(release_write[2]["make_latest"], "false")
        self.assertEqual(release_write[2]["target_commitish"], self.github.source_sha)

    def test_rerun_reuses_identical_tag_and_prerelease_without_writes(self):
        self.github.seed()
        self.prepare()
        self.assertEqual(self.writes(), [])

    def test_existing_annotated_tag_is_peeled_to_its_commit(self):
        self.github.seed()
        annotation = "b" * 40
        self.github.tags[self.github.tag] = {"type": "tag", "sha": annotation}
        self.github.tag_objects[annotation] = {"type": "commit", "sha": self.github.source_sha}
        self.prepare()
        self.assertIn(("GET", "git/tags/" + annotation, None), self.github.requests)
        self.assertEqual(self.writes(), [])

    def test_existing_tag_at_another_commit_is_not_moved(self):
        self.github.seed(sha="b" * 40)
        with self.assertRaisesRegex(ValueError, "Refusing to move"):
            self.prepare()
        self.assertEqual(self.writes(), [])

    def test_annotated_tag_cycles_are_rejected_without_writes(self):
        self.github.seed()
        annotation = "b" * 40
        target = {"type": "tag", "sha": annotation}
        self.github.tags[self.github.tag] = target
        self.github.tag_objects[annotation] = target
        with self.assertRaisesRegex(ValueError, "resolve to a commit"):
            self.prepare()
        self.assertEqual(self.writes(), [])

    def test_release_without_matching_tag_is_not_repaired_by_creating_a_tag(self):
        self.github.seed()
        self.github.tags.clear()
        with self.assertRaisesRegex(ValueError, "no matching tag"):
            self.prepare()
        self.assertEqual(self.writes(), [])

    def test_optional_v_prefix_does_not_enter_the_pod_version(self):
        self.github.tag = "v" + self.github.tag
        result = self.prepare(source_sha=self.github.source_sha.upper())
        self.assertEqual(result["version"], self.github.tag[1:])
        self.assertEqual(result["checkout_ref"], self.github.source_sha)

    def test_stable_or_draft_release_cannot_impersonate_validation(self):
        for state in ({"prerelease": False}, {"draft": True}):
            self.github.seed(**state)
            with self.subTest(state=state), self.assertRaisesRegex(ValueError, "published prerelease"):
                self.prepare()
        self.assertEqual(self.writes(), [])

    def test_release_target_must_resolve_to_the_same_commit(self):
        self.github.seed(target="main")
        self.prepare()
        self.github.commits["main"] = "b" * 40
        with self.assertRaisesRegex(ValueError, "different source"):
            self.prepare()
        self.assertEqual(self.writes(), [])

    def test_tag_and_release_create_errors_are_confirmed_without_retrying(self):
        self.github.lost_responses = {("POST", "git/refs"), ("POST", "releases")}
        self.prepare()
        self.assertEqual(len(self.writes()), 2)

    def test_failed_tag_creation_without_a_remote_tag_fails(self):
        self.github.failed_requests[("POST", "git/refs")] = 500
        with self.assertRaises(subprocess.CalledProcessError):
            self.prepare()
        self.assertEqual(len(self.writes()), 1)
        self.assertEqual(self.github.releases, {})

    def test_failed_release_creation_without_a_remote_release_fails(self):
        self.github.failed_requests[("POST", "releases")] = 500
        with self.assertRaises(subprocess.CalledProcessError):
            self.prepare()
        self.assertEqual(len(self.writes()), 2)
        self.assertEqual(self.github.releases, {})

    def test_permission_or_network_failure_does_not_mean_missing_tag(self):
        for status in (403, 500):
            self.github.failed_requests[("GET", "git/ref/tags/" + self.github.tag)] = status
            with self.subTest(status=status), self.assertRaises(subprocess.CalledProcessError):
                self.prepare()
        self.assertEqual(self.writes(), [])

    def test_unknown_source_commit_does_not_create_anything(self):
        with self.assertRaises(subprocess.CalledProcessError):
            self.prepare(source_sha="b" * 40)
        self.assertEqual(self.writes(), [])

    def test_invalid_inputs_fail_before_any_request(self):
        cases = [{"tag": "1.0.0"}, {"tag": "0.0.1"}, {"tag": "0.0.0-alpha.1"},
                 {"tag": "0.0.1-alpha.release"}, {"tag": "0.0.1-alpha.01"},
                 {"tag": "0.0.1-alpha.1\nversion=bad"},
                 {"source_sha": "main"}, {"source_sha": "a" * 39},
                 {"repository": "https://github.com/lynx-family/lynx-textra"},
                 {"repository": "../.."}]
        for arguments in cases:
            with self.subTest(arguments=arguments), self.assertRaises(ValueError):
                self.prepare(**arguments)
        self.run.assert_not_called()

    def test_missing_explicit_token_does_not_fall_back_to_personal_gh_auth(self):
        with mock.patch.dict(os.environ, {"GH_TOKEN": ""}):
            with self.assertRaisesRegex(ValueError, "GH_TOKEN"):
                self.prepare()
        self.run.assert_not_called()

    def test_cli_emits_the_plan_and_workflow_outputs(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "outputs"
            with mock.patch.object(sys, "argv", ["release_utils.py", "prepare-validation",
                                                "--tag", self.github.tag,
                                                "--repository", self.github.repository,
                                                "--source-sha", self.github.source_sha,
                                                "--github-output", str(output)]), redirect_stdout(io.StringIO()) as stream:
                release_utils.main()
            self.assertEqual(json.loads(stream.getvalue())["checkout_ref"], self.github.source_sha)
            self.assertIn("version=" + self.github.tag + "\n", output.read_text())
            self.assertNotIn("workflow-test-token", stream.getvalue() + output.read_text())


class ReleasePlanTest(unittest.TestCase):
    def test_lightweight_and_annotated_tags_resolve_to_their_commit(self):
        with tempfile.TemporaryDirectory() as directory:
            def git(*args):
                return subprocess.check_output(
                    ["git", "-C", directory, *args], stderr=subprocess.DEVNULL,
                    text=True
                ).strip()

            git("init")
            git("config", "user.name", "Release Test")
            git("config", "user.email", "release@example.invalid")
            git("commit", "--allow-empty", "-m", "release")
            sha = git("rev-parse", "HEAD")
            git("tag", "v1.2.3-alpha.1")
            git("tag", "-a", "1.2.3", "-m", "annotated")
            for tag, version in [("v1.2.3-alpha.1", "1.2.3-alpha.1"),
                                 ("1.2.3", "1.2.3")]:
                self.assertEqual(release_utils.resolve(tag, directory),
                                 {"tag": tag, "version": version, "checkout_ref": sha})
            with self.assertRaises(subprocess.CalledProcessError):
                release_utils.resolve("v9.9.9", directory)

    def test_invalid_tags_fail_before_git_or_output_injection(self):
        for tag in ["", "main", "v1.2", "v01.2.3", "v1.2.3\nversion=bad",
                    "v1.2.3;touch /tmp/unwanted", "v1.2.3+build", "--help"]:
            with self.subTest(tag=tag), mock.patch.object(subprocess, "check_output") as git:
                with self.assertRaises(ValueError):
                    release_utils.resolve(tag, ".")
                git.assert_not_called()


class PublicationPolicyTest(unittest.TestCase):
    def test_release_flag_controls_policy_independently_of_version_name(self):
        for tag in ["1.2.3", "v1.2.3-rc.1"]:
            for prerelease in [True, False]:
                with self.subTest(tag=tag, prerelease=prerelease):
                    data = {"tagName": tag, "isDraft": False,
                            "isPrerelease": prerelease, "assets": []}
                    with mock.patch.object(subprocess, "check_output",
                                           return_value=json.dumps(data)) as gh:
                        self.assertEqual(
                            release_utils.publication_policy("owner/repo", tag),
                            {"publish_registries": str(not prerelease).lower()})
                        self.assertIn("tagName,isDraft,isPrerelease,assets",
                                      gh.call_args.args[0])

    def test_missing_or_invalid_status_fails_closed(self):
        for status in [None, "false", "true", 0, 1]:
            with self.subTest(status=status), \
                    mock.patch.object(release_utils, "release",
                                      return_value={"isPrerelease": status}):
                with self.assertRaisesRegex(ValueError, "prerelease status"):
                    release_utils.publication_policy("owner/repo", "1.2.3")

    def test_draft_mismatch_and_api_failure_do_not_enable_publication(self):
        for data in [{"tagName": "1.2.3", "isDraft": True, "isPrerelease": False},
                     {"tagName": "1.2.4", "isDraft": False, "isPrerelease": False}]:
            with self.subTest(data=data), mock.patch.object(
                    subprocess, "check_output", return_value=json.dumps(data)):
                with self.assertRaises(ValueError):
                    release_utils.publication_policy("owner/repo", "1.2.3")
        with mock.patch.object(subprocess, "check_output", side_effect=
                               subprocess.CalledProcessError(1, ["gh"])):
            with self.assertRaises(subprocess.CalledProcessError):
                release_utils.publication_policy("owner/repo", "1.2.3")

    def test_cli_emits_lowercase_boolean_job_output(self):
        for prerelease in [True, False]:
            with self.subTest(prerelease=prerelease), tempfile.TemporaryDirectory() as directory:
                output = Path(directory) / "outputs"
                with mock.patch.object(sys, "argv", [
                        "release_utils.py", "publication-policy", "--repository",
                        "owner/repo", "--tag", "1.2.3", "--github-output", str(output)]), \
                        mock.patch.object(release_utils, "release",
                                          return_value={"isPrerelease": prerelease}), \
                        redirect_stdout(io.StringIO()):
                    release_utils.main()
                self.assertEqual(output.read_text(),
                                 "publish_registries=" + str(not prerelease).lower() + "\n")


class ReleaseAssetTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.asset = self.root / "LynxTextra-v1.2.3.xcframework.zip"
        self.asset.write_bytes(b"verified binary")

    def remote(self, *names):
        return {"tagName": "v1.2.3", "isDraft": False,
                "assets": [{"name": name} for name in names]}

    def download(self, repository, tag, filename, directory):
        (Path(directory) / filename).write_bytes(self.asset.read_bytes())

    def test_draft_release_and_mismatched_tag_are_rejected(self):
        for reply in ['{"tagName":"v1.2.3","isDraft":true}',
                      '{"tagName":"v1.2.4","isDraft":false}']:
            with mock.patch.object(subprocess, "check_output", return_value=reply):
                with self.assertRaises(ValueError):
                    release_utils.release("lynx-family/lynx-textra", "v1.2.3")

    def test_restore_reuses_existing_archive_and_rejects_orphan_spec(self):
        with mock.patch.object(release_utils, "release", return_value=self.remote()), \
                mock.patch.object(release_utils, "download") as download:
            self.assertFalse(release_utils.restore_archive("owner/repo", "v1.2.3", self.root))
            download.assert_not_called()
        with mock.patch.object(release_utils, "release", return_value=self.remote(self.asset.name)), \
                mock.patch.object(release_utils, "download") as download:
            self.assertTrue(release_utils.restore_archive("owner/repo", "v1.2.3", self.root))
            download.assert_called_once()
        with mock.patch.object(release_utils, "release", return_value=self.remote("LynxTextra.podspec")):
            with self.assertRaises(ValueError):
                release_utils.restore_archive("owner/repo", "v1.2.3", self.root)

    def test_existing_identical_asset_is_not_reuploaded(self):
        with mock.patch.object(release_utils, "release", return_value=self.remote(self.asset.name)), \
                mock.patch.object(release_utils, "download", side_effect=self.download), \
                mock.patch.object(subprocess, "run") as upload:
            release_utils.upload_asset("owner/repo", "v1.2.3", self.asset)
            upload.assert_not_called()

    def test_existing_different_asset_cannot_be_replaced(self):
        def different(repository, tag, filename, directory):
            (Path(directory) / filename).write_bytes(b"different binary")
        with mock.patch.object(release_utils, "release", return_value=self.remote(self.asset.name)), \
                mock.patch.object(release_utils, "download", side_effect=different), \
                mock.patch.object(subprocess, "run") as upload:
            with self.assertRaisesRegex(ValueError, "different content"):
                release_utils.upload_asset("owner/repo", "v1.2.3", self.asset)

            upload.assert_not_called()

    def test_successful_upload_is_downloaded_and_verified(self):
        with mock.patch.object(release_utils, "release", return_value=self.remote()), \
                mock.patch.object(release_utils, "download", side_effect=self.download) as download, \
                mock.patch.object(subprocess, "run") as upload:
            release_utils.upload_asset("owner/repo", "v1.2.3", self.asset)
            upload.assert_called_once()
            self.assertNotIn("--clobber", upload.call_args.args[0])
            download.assert_called_once()

    def test_lost_upload_reply_requires_remote_content_verification(self):
        with mock.patch.object(release_utils, "release", side_effect=[self.remote(), self.remote(self.asset.name)]), \
                mock.patch.object(release_utils, "download", side_effect=self.download), \
                mock.patch.object(subprocess, "run", side_effect=subprocess.CalledProcessError(1, "gh")):
            release_utils.upload_asset("owner/repo", "v1.2.3", self.asset)

    def test_failed_upload_with_no_remote_asset_fails(self):
        with mock.patch.object(release_utils, "release", return_value=self.remote()), \
                mock.patch.object(subprocess, "run", side_effect=subprocess.CalledProcessError(1, "gh")):
            with self.assertRaises(subprocess.CalledProcessError):
                release_utils.upload_asset("owner/repo", "v1.2.3", self.asset)


class ArchiveMetadataTest(unittest.TestCase):
    def test_archive_cannot_advertise_an_older_os_than_its_binary(self):
        libraries = [
            {"LibraryIdentifier": "ios-arm64", "LibraryPath": "LynxTextra.framework",
             "SupportedPlatform": "ios", "SupportedArchitectures": ["arm64"]},
            {"LibraryIdentifier": "ios-arm64_x86_64-simulator", "LibraryPath": "LynxTextra.framework",
             "SupportedPlatform": "ios", "SupportedPlatformVariant": "simulator",
             "SupportedArchitectures": ["arm64", "x86_64"]},
        ]
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / "LynxTextra.xcframework.zip"
            spec_path = Path(directory) / "LynxTextra.podspec.json"
            with zipfile.ZipFile(archive, "w") as package:
                package.writestr("LynxTextra.xcframework/Info.plist", plistlib.dumps({"AvailableLibraries": libraries}))
                for library in libraries:
                    package.writestr("LynxTextra.xcframework/" + library["LibraryIdentifier"] +
                                     "/LynxTextra.framework/Info.plist",
                                     plistlib.dumps({"MinimumOSVersion": "15.0"}))
            spec = {"platforms": {"ios": "10.0"},
                    "source": {"sha256": release_utils.sha256(archive)}}
            spec_path.write_text(json.dumps(spec))
            with self.assertRaisesRegex(ValueError, "requires iOS 15.0"):
                release_utils.verify_archive(archive, spec_path)
            spec["platforms"]["ios"] = "15.0"
            spec_path.write_text(json.dumps(spec))
            release_utils.verify_archive(archive, spec_path)
            spec["source"]["sha256"] = "0" * 64
            spec_path.write_text(json.dumps(spec))
            with self.assertRaisesRegex(ValueError, "SHA256"):
                release_utils.verify_archive(archive, spec_path)

    def test_missing_arm64_simulator_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "device and simulator"):
            release_utils.check_deployment_targets([], lambda path: {}, {"platforms": {"ios": "15.0"}})


if __name__ == "__main__":
    unittest.main()
