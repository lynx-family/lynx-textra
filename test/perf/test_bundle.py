# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
import io
import json
from pathlib import Path
import tarfile
import tempfile
import unittest

import bundle
from fetch_fonts import require_font
from aggregate import aggregate
from test_gate import BASE, HEAD


class BundleTest(unittest.TestCase):
    def test_relocation_and_integrity(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            binary = root/'host.apk';binary.write_bytes(b'binary')
            meta = root/'metadata.json';meta.write_text('{}')
            config = dict(platform='android', architecture='x86_64', fonts=['fixed.ttf'],
                          benchmark_sha256=bundle.benchmark_digest(bundle.HERE))
            for version, revision in [('baseline', BASE), ('candidate', HEAD)]:
                config[version] = dict(revision=revision, app=str(binary), metadata=str(meta),
                                      command=['old-path'], artifacts=[dict(path=str(p), sha256=bundle.digest(p)) for p in [binary, meta]])
            archive = bundle.export(config, root/'portable')
            relocated = bundle.unpack(archive, root/'elsewhere')
            loaded = bundle.load(relocated, BASE, HEAD)
            self.assertNotIn('command', loaded['baseline'])
            self.assertTrue(loaded['baseline']['app'].startswith(str(relocated.resolve())))
            with self.assertRaises(ValueError):bundle.load(relocated, BASE, BASE)
            Path(loaded['baseline']['app']).write_bytes(b'corrupt')
            with self.assertRaisesRegex(ValueError, 'checksum'):bundle.load(relocated, BASE, HEAD)

    def test_archive_traversal_and_symlinks_rejected(self):
        for name, kind in [('../escaped', tarfile.REGTYPE), ('link', tarfile.SYMTYPE)]:
            with tempfile.TemporaryDirectory() as directory:
                root = Path(directory); archive = root/'bad.tar'
                with tarfile.open(archive, 'w') as package:
                    member = tarfile.TarInfo(name);member.type = kind
                    package.addfile(member, io.BytesIO())
                with self.assertRaises(ValueError):bundle.unpack(archive, root/'out')
                self.assertFalse((root/'escaped').exists())

    def test_lfs_pointer_never_packaged_as_font(self):
        with tempfile.TemporaryDirectory() as directory:
            font = Path(directory)/'test.ttf'
            font.write_bytes(b'version https://git-lfs.github.com/spec/v1')
            with self.assertRaisesRegex(ValueError, 'Git LFS'):require_font(font)
            font.write_bytes(b'OTTOtest');require_font(font)

    def test_missing_shards_cannot_pass(self):
        with tempfile.TemporaryDirectory() as directory:
            report = aggregate(Path(directory), 'ios', BASE, HEAD)
            self.assertTrue(all(r['status']=='unavailable' for r in report['results']))

    def test_android_build_abi_comes_from_runner_avd_without_booting(self):
        from unittest import mock
        import android_emulator
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            avd = root/'device.avd';avd.mkdir()
            (root/'device.ini').write_text('path='+str(avd))
            (avd/'config.ini').write_text('abi.type=x86\n')
            with mock.patch.dict('os.environ', {'ANDROID_AVD_HOME':str(root)}):
                self.assertEqual('x86', android_emulator.avd_abi('device'))
