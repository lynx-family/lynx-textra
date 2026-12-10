# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

import io
import json
import tarfile
from pathlib import Path
import plistlib
import sys
import tempfile
import unittest
from unittest import mock
import zipfile


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ios_tools"))
import release_assets  # noqa: E402
import release_utils  # noqa: E402


class ReleasePackageTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.build = self.root / "build"
        self.build.mkdir()
        self.tag = "v1.2.3"
        self.sha = "a" * 40
        self.repository = "owner/repo"
        self.remote = {}
        self.prerelease = True
        self.uploads = []
        self.patch("release", side_effect=self.release)
        self.patch("github_api", return_value={
            "object": {"type": "commit", "sha": self.sha}})
        self.patch("download", side_effect=self.download)
        self.patch("upload_asset", side_effect=self.upload_asset)

    def patch(self, name, **kwargs):
        patch = mock.patch.object(release_utils, name, **kwargs)
        value = patch.start()
        self.addCleanup(patch.stop)
        return value

    def release(self, repository, tag):
        return {"assets": [{"name": name} for name in self.remote],
                "prerelease": self.prerelease}

    def download(self, repository, tag, name, directory):
        (Path(directory) / name).write_bytes(self.remote[name])

    def upload_asset(self, repository, tag, path):
        self.uploads.append(path.name)
        if path.name in self.remote:
            self.assertEqual(self.remote[path.name], path.read_bytes())
        self.remote[path.name] = path.read_bytes()

    def make_package(self, platform):
        names = release_assets.asset_names(platform, self.tag)
        for name in names:
            (self.build / name).write_bytes(b"package content")
        if platform == "android":
            self.make_maven_bundle()
        elif platform in ("ios", "ios-snapshot"):
            self.make_xcframework("1.2.3-SNAPSHOT" if platform == "ios-snapshot" else "1.2.3")
        elif platform == "harmony-snapshot":
            self.make_harmony_snapshot("1.2.3-SNAPSHOT")
        elif platform in ("macos", "macos-snapshot"):
            self.make_macos_package("1.2.3-SNAPSHOT" if platform == "macos-snapshot" else "1.2.3")

    def make_maven_bundle(self, version="1.2.3", aar=b"package content"):
        prefix = "org/lynxsdk/lynx/lynxtextra/1.2.3/lynxtextra-1.2.3"
        bundle = self.build / release_assets.asset_names("android", self.tag)[1]
        pom = ('<project xmlns="http://maven.apache.org/POM/4.0.0">'
               '<groupId>org.lynxsdk.lynx</groupId><artifactId>lynxtextra</artifactId>'
               f'<version>{version}</version></project>')
        with zipfile.ZipFile(bundle, "w") as package:
            for extension, content in [("aar", aar), ("pom", pom)]:
                package.writestr(prefix + "." + extension, content)
                # Fixtures test packaging/integrity, not cryptographic signing.
                package.writestr(prefix + "." + extension + ".asc", b"signature")

    def make_xcframework(self, version="1.2.3"):
        archive = self.build / release_assets.asset_names("ios", self.tag)[0]
        libraries = []
        with zipfile.ZipFile(archive, "w") as package:
            for variant in ["device", "simulator"]:
                library = {"SupportedPlatform": "ios", "LibraryIdentifier": variant,
                           "LibraryPath": "LynxTextra.framework",
                           "SupportedArchitectures": ["arm64"]}
                if variant == "simulator":
                    library["SupportedPlatformVariant"] = variant
                libraries.append(library)
                package.writestr(
                    f"LynxTextra.xcframework/{variant}/LynxTextra.framework/Info.plist",
                    plistlib.dumps({"MinimumOSVersion": "12.0"}))
            package.writestr("LynxTextra.xcframework/Info.plist",
                             plistlib.dumps({"AvailableLibraries": libraries}))
        spec = {"version": version, "platforms": {"ios": "12.0"},
                "source": {"sha256": release_utils.sha256(archive)}}
        (self.build / "LynxTextra.podspec.json").write_text(json.dumps(spec))

    def upload(self, platform):
        release_assets.upload(self.repository, platform, self.tag, self.sha,
                              self.build)

    def restore(self, platform, required=True):
        return release_assets.restore(self.repository, platform, self.tag,
                                      self.sha, self.root / "publish", required)

    def make_harmony_snapshot(self, version):
        name, = release_assets.asset_names("harmony-snapshot", self.tag)
        descriptor = json.dumps({"name": "@lynx/lynxtextra", "version": version}).encode()
        with tarfile.open(self.build / name, "w:gz") as archive:
            entry = tarfile.TarInfo("package/oh-package.json5")
            entry.size = len(descriptor)
            archive.addfile(entry, io.BytesIO(descriptor))

    def make_macos_package(self, version):
        name, = release_assets.asset_names("macos", self.tag)
        metadata = {"schema": 1, "platform": "macos", "version": version,
                    "source_sha": self.sha, "publish_registries": False}
        with tarfile.open(self.build / name, "w:gz") as archive:
            for path, content in {
                "sdk.json": json.dumps(metadata).encode(),
                "lib/liblynxtextra.dylib": b"library",
                "public/textra/capi/textra.h": b"header",
                "LICENSE": b"license",
            }.items():
                entry = tarfile.TarInfo(path)
                entry.size = len(content)
                archive.addfile(entry, io.BytesIO(content))

    def test_macos_archive_must_match_its_channel(self):
        self.make_macos_package("1.2.3")
        with self.assertRaisesRegex(ValueError, "metadata does not match"):
            self.upload("macos-snapshot")
        self.make_macos_package("1.2.3-SNAPSHOT")
        with self.assertRaisesRegex(ValueError, "metadata does not match"):
            self.upload("macos")

    def test_ios_podspec_must_match_its_channel(self):
        self.make_package("ios")
        with self.assertRaisesRegex(ValueError, "Podspec version"):
            self.upload("ios-snapshot")
        self.make_xcframework("1.2.3-SNAPSHOT")
        with self.assertRaisesRegex(ValueError, "Podspec version"):
            self.upload("ios")

    def test_harmony_snapshot_must_have_the_version_inside_the_built_har(self):
        self.make_harmony_snapshot("1.2.3")
        with self.assertRaisesRegex(ValueError, "identity mismatch"):
            self.upload("harmony-snapshot")

    def test_retries_restore_identical_assets_for_each_channel(self):
        for platform in ("android", "ios", "harmony", "macos",
                         "android-snapshot", "ios-snapshot", "harmony-snapshot", "macos-snapshot"):
            with self.subTest(platform=platform):
                self.remote.clear()
                self.uploads.clear()
                self.prerelease = platform.endswith("-snapshot")
                self.make_package(platform)
                self.upload(platform)
                manifest = release_assets.manifest_name(platform, self.tag)
                names = release_assets.asset_names(platform, self.tag)
                self.assertEqual(self.uploads, [*names, manifest])
                self.assertTrue(self.restore(platform))
                for name in names:
                    self.assertEqual((self.root / "publish" / name).read_bytes(),
                                     (self.build / name).read_bytes())

    def test_switch_to_regular_release_is_rejected_for_snapshot_assets(self):
        self.prerelease = False
        for platform in ("android-snapshot", "ios-snapshot", "harmony-snapshot", "macos-snapshot"):
            with self.subTest(platform=platform):
                marker = release_assets.manifest_name(platform, self.tag)
                self.remote = {marker: b"manifest"}
                with self.assertRaisesRegex(ValueError, "Use a new tag"):
                    release_assets.require_stable(self.repository, self.tag)
        name, = release_assets.asset_names("harmony-snapshot", self.tag)
        self.remote = {name: b"HAR uploaded before completion marker"}
        with self.assertRaisesRegex(ValueError, "Use a new tag"):
            release_assets.require_stable(self.repository, self.tag)

    def test_absent_packages_may_build_only_when_not_publish_only(self):
        self.assertFalse(self.restore("android", required=False))
        with self.assertRaisesRegex(ValueError, "refusing to rebuild"):
            self.restore("android")

    def test_partial_and_legacy_packages_are_never_rebuilt(self):
        for platform in ["android", "ios", "harmony"]:
            with self.subTest(platform=platform):
                self.remote = {release_assets.asset_names(platform, self.tag)[0]: b"old"}
                with self.assertRaisesRegex(ValueError, "refusing to rebuild"):
                    self.restore(platform, required=False)

    def test_missing_file_and_corrupted_bytes_fail_before_exposing_to_publisher(self):
        self.make_package("android")
        self.upload("android")
        name = release_assets.asset_names("android", self.tag)[0]
        original = self.remote.pop(name)
        with self.assertRaisesRegex(ValueError, "assets are missing"):
            self.restore("android")
        self.remote[name] = original
        manifest = release_assets.manifest_name("android", self.tag)
        data = json.loads(self.remote[manifest])
        data["files"][name]["sha256"] = "0" * 64
        self.remote[manifest] = json.dumps(data).encode()
        with self.assertRaisesRegex(ValueError, "checksum mismatch"):
            self.restore("android")
        self.assertFalse((self.root / "publish").exists())

    def test_moved_tag_and_wrong_source_manifest_are_rejected(self):
        self.make_package("harmony")
        self.upload("harmony")
        with mock.patch.object(release_utils, "github_api", return_value={
                "object": {"type": "commit", "sha": "b" * 40}}):
            with self.assertRaisesRegex(ValueError, "no longer matches"):
                self.restore("harmony")
        name = release_assets.manifest_name("harmony", self.tag)
        data = json.loads(self.remote[name])
        data["source_sha"] = "b" * 40
        self.remote[name] = json.dumps(data).encode()
        with self.assertRaisesRegex(ValueError, "source or checksum mismatch"):
            self.restore("harmony")

    def test_android_bundle_requires_identical_aar_correct_version_and_signatures(self):
        self.make_package("android")
        for version, aar in [("9.9.9", b"package content"), ("1.2.3", b"other")]:
            with self.subTest(version=version, aar=aar):
                self.make_maven_bundle(version, aar)
                with self.assertRaises(ValueError):
                    self.upload("android")
        bundle = self.build / release_assets.asset_names("android", self.tag)[1]
        with zipfile.ZipFile(bundle, "w") as package:
            package.writestr("../outside", b"unsafe")
        with self.assertRaisesRegex(ValueError, "Unsafe"):
            self.upload("android")
        self.assertEqual(self.remote, {})

    def test_unsigned_maven_bundle_cannot_be_uploaded(self):
        self.make_package("android")
        bundle = self.build / release_assets.asset_names("android", self.tag)[1]
        with zipfile.ZipFile(bundle) as package:
            contents = {name: package.read(name) for name in package.namelist()
                        if not name.endswith(".asc")}
        with zipfile.ZipFile(bundle, "w") as package:
            for name, content in contents.items():
                package.writestr(name, content)
        with self.assertRaisesRegex(ValueError, "signed AAR and POM"):
            self.upload("android")
        self.assertEqual(self.remote, {})

    def test_corrupt_ios_archive_and_cross_release_manifest_are_rejected(self):
        self.make_package("ios")
        archive = self.build / release_assets.asset_names("ios", self.tag)[0]
        with archive.open("ab") as output:
            output.write(b"changed archive")
        with self.assertRaisesRegex(ValueError, "SHA256"):
            self.upload("ios")
        self.make_package("harmony")
        self.upload("harmony")
        name = release_assets.manifest_name("harmony", self.tag)
        data = json.loads(self.remote[name])
        data["tag"] = "v9.9.9"
        self.remote[name] = json.dumps(data).encode()
        with self.assertRaisesRegex(ValueError, "manifest"):
            self.restore("harmony")


if __name__ == "__main__":
    unittest.main()
