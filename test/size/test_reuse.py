# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Verify the same-job artifact handoff without requiring a native toolchain."""
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import run


class ReuseTest(unittest.TestCase):
    def prepared(self, root):
        binary = root / 'x64/lynxtextra.dll'
        binary.parent.mkdir()
        binary.write_bytes(b'native library')
        artifacts = {'x64/lynxtextra.dll': run.artifact(binary)}
        manifest = dict(schema=1, revision='b' * 40, platform='windows',
                        contract=run.build_contract(), context=run.execution_context(), artifacts=artifacts)
        (root / 'prepared.json').write_text(json.dumps(manifest))
        return artifacts, manifest

    def test_rehashes_and_checks_revision_platform_and_contract(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            artifacts, manifest = self.prepared(root)
            self.assertEqual(artifacts, run.prepared_artifacts(root, 'windows', 'b' * 40))
            for platform, revision in [('macos', 'b' * 40), ('windows', 'a' * 40)]:
                with self.assertRaisesRegex(ValueError, 'identity mismatch'):
                    run.prepared_artifacts(root, platform, revision)
            (root / 'x64/lynxtextra.dll').write_bytes(b'changed')
            with self.assertRaisesRegex(ValueError, 'bytes changed'):
                run.prepared_artifacts(root, 'windows', 'b' * 40)
            manifest['contract'] = 'old-builder'
            (root / 'prepared.json').write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError, 'identity mismatch'):
                run.prepared_artifacts(root, 'windows', 'b' * 40)

    def test_reuse_builds_only_baseline(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            prepared = root / 'prepared'
            prepared.mkdir()
            artifacts, _ = self.prepared(prepared)
            output = root / 'comparison'
            argv = ['run.py', '--platform', 'windows', '--baseline', 'a' * 40,
                    '--candidate', 'b' * 40, '--candidate-build', str(prepared),
                    '--output', str(output)]
            with patch.object(sys, 'argv', argv), \
                 patch.object(run, 'execute', side_effect=['b' * 40, '']), \
                 patch.object(run, 'checkout') as checkout, \
                 patch.object(run, 'cleanup'), \
                 patch.object(run, 'compile_artifacts', return_value=artifacts) as compile_one, \
                 patch.object(run, 'build_pair') as build_pair:
                self.assertEqual(0, run.main())
            self.assertEqual(1, checkout.call_count)
            self.assertEqual('a' * 40, checkout.call_args.args[1])
            self.assertEqual(1, compile_one.call_count)
            build_pair.assert_not_called()
            self.assertTrue(json.loads((output / 'report.json').read_text())['candidate_reused'])

    def test_missing_prepared_output_is_unavailable_not_rebuilt(self):
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / 'comparison'
            argv = ['run.py', '--platform', 'windows', '--baseline', 'a' * 40,
                    '--candidate', 'b' * 40, '--candidate-build', tmp, '--output', str(output)]
            with patch.object(sys, 'argv', argv), \
                 patch.object(run, 'execute', side_effect=['b' * 40, '']), \
                 patch.object(run, 'compile_artifacts') as compile_one:
                with self.assertRaises(FileNotFoundError):
                    run.main()
            compile_one.assert_not_called()
            self.assertEqual('error', json.loads((output / 'report.json').read_text())['status'])

    def test_different_ci_attempt_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self.prepared(root)
            with patch.dict(run.os.environ, {'GITHUB_RUN_ATTEMPT': 'other-attempt'}):
                with self.assertRaisesRegex(ValueError, 'identity mismatch'):
                    run.prepared_artifacts(root, 'windows', 'b' * 40)

    def test_failed_candidate_tests_never_publish_manifest(self):
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / 'prepared'
            with patch.object(run, 'execute', return_value='b' * 40), \
                 patch.object(run, 'checkout'), patch.object(run, 'cleanup') as cleanup, \
                 patch.object(run, 'compile_artifacts', side_effect=RuntimeError('test failure')):
                with self.assertRaisesRegex(RuntimeError, 'test failure'):
                    run.prepare(Path(tmp), output, 'macos', 'b' * 40, 2)
            cleanup.assert_called_once()
            self.assertFalse((output / 'prepared.json').exists())

    def test_incomplete_architecture_set_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            _, manifest = self.prepared(root)
            manifest['platform'] = 'macos'
            (root / 'prepared.json').write_text(json.dumps(manifest))
            with self.assertRaisesRegex(ValueError, 'architecture set mismatch'):
                run.prepared_artifacts(root, 'macos', 'b' * 40)
