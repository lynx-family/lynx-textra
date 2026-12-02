# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock
import json
import plistlib
import zipfile


ROOT = Path(__file__).resolve().parents[2]
MODULE = importlib.util.spec_from_file_location(
    "release_utils", ROOT / "tools/ios_tools/release_utils.py"
)
release_utils = importlib.util.module_from_spec(MODULE)
MODULE.loader.exec_module(release_utils)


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
