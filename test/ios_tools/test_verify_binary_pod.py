# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.

import copy
from pathlib import Path
import sys
import unittest


ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/ios_tools"))
import verify_binary_pod as verifier


def binary_spec():
    return {
        "name": "LynxTextra",
        "version": "0.0.1-alpha.207.20261202.1",
        "source": {"http": "https://example.invalid/LynxTextra.zip", "sha256": "a" * 64},
        "platforms": {"ios": "12.0"},
        "vendored_frameworks": "LynxTextra.xcframework",
        "static_framework": True,
    }


class SpecsConsumerTest(unittest.TestCase):
    def test_specs_mode_only_uses_exact_version_and_index(self):
        spec = binary_spec()
        podfile = verifier.make_podfile("12.0", specs_version=spec["version"],
                                        specs_url=verifier.DEFAULT_SPECS_URL)
        self.assertIn("pod 'LynxTextra', \"" + spec["version"] + "\", :source =>", podfile)
        self.assertIn('source "https://github.com/lynx-family/Specs.git"', podfile)
        self.assertNotIn(":podspec", podfile)
        self.assertNotIn(":path", podfile)

    def test_direct_mode_remains_an_explicit_binary_podspec(self):
        podfile = verifier.make_podfile("15.0", direct_spec=Path("/tmp/release/spec.json"))
        self.assertIn('pod \'LynxTextra\', :podspec => "/tmp/release/spec.json"', podfile)
        self.assertNotIn(":path", podfile)

    def test_installed_spec_must_match_every_release_attribute(self):
        expected = binary_spec()
        reordered = dict(reversed(list(expected.items())))
        verifier.check_installed_spec(reordered, expected, expected["version"])
        for field, value in (("version", "9.9.9"), ("platforms", {"ios": "15.0"}),
                             ("source", {"http": expected["source"]["http"], "sha256": "b" * 64})):
            installed = copy.deepcopy(expected)
            installed[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                verifier.check_installed_spec(installed, expected, expected["version"])

    def test_remote_source_pod_cannot_pass_binary_validation(self):
        installed = binary_spec()
        installed["source_files"] = "src/**/*"
        with self.assertRaisesRegex(ValueError, "source_files"):
            verifier.check_installed_spec(installed, binary_spec(), installed["version"])

    def test_lock_proves_exact_version_from_expected_index(self):
        spec = binary_spec()
        lock = {"PODS": ["LynxTextra (" + spec["version"] + ")"],
                "SPEC CHECKSUMS": {"LynxTextra": "a" * 40},
                "SPEC REPOS": {verifier.DEFAULT_SPECS_URL: ["LynxTextra"]}}
        verifier.check_specs_lock(lock, spec["version"], verifier.DEFAULT_SPECS_URL, "a" * 40)
        wrong_source = copy.deepcopy(lock)
        wrong_source["SPEC REPOS"] = {"https://cdn.cocoapods.org/": ["LynxTextra"]}
        with self.assertRaisesRegex(ValueError, "requested Specs index"):
            verifier.check_specs_lock(wrong_source, spec["version"], verifier.DEFAULT_SPECS_URL, "a" * 40)
        wrong_version = copy.deepcopy(lock)
        wrong_version["PODS"] = ["LynxTextra (9.9.9)"]
        with self.assertRaisesRegex(ValueError, "exact requested version"):
            verifier.check_specs_lock(wrong_version, spec["version"], verifier.DEFAULT_SPECS_URL, "a" * 40)
        with self.assertRaisesRegex(ValueError, "lock checksum"):
            verifier.check_specs_lock(lock, spec["version"], verifier.DEFAULT_SPECS_URL, "b" * 40)

    def test_local_or_external_override_is_rejected_even_with_matching_index(self):
        spec = binary_spec()
        lock = {"PODS": ["LynxTextra (" + spec["version"] + ")"],
                "SPEC CHECKSUMS": {"LynxTextra": "a" * 40},
                "SPEC REPOS": {verifier.DEFAULT_SPECS_URL: ["LynxTextra"]},
                "EXTERNAL SOURCES": {"LynxTextra": {":podspec": "/tmp/spec.json"}}}
        with self.assertRaisesRegex(ValueError, "external or local"):
            verifier.check_specs_lock(lock, spec["version"], verifier.DEFAULT_SPECS_URL, "a" * 40)

    def test_index_url_cannot_carry_credentials_or_inject_ruby(self):
        verifier.check_specs_url(verifier.DEFAULT_SPECS_URL)
        for url in ("http://example.invalid/Specs.git", "https://user:secret@example.invalid/Specs.git",
                    "https://example.invalid/Specs.git\nputs 'bad'", "https://example.invalid/Specs.git?token=secret"):
            with self.subTest(url=url), self.assertRaises(ValueError):
                verifier.check_specs_url(url)
        self.assertEqual(verifier.ruby_string('#{system("bad")}'), '"\\#{system(\\"bad\\")}"')


if __name__ == "__main__":
    unittest.main()
