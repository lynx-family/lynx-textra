# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
import json
import tempfile
import unittest
from pathlib import Path

from report import collect, COVERAGE

CASE = dict(id='mixed', text='Hello 中文 مرحبا')


class ReportTest(unittest.TestCase):
    def test_coverage_only_uses_existing_cache_off_shape_backends(self):
        self.assertEqual({'macos': [('macos', True), ('skity', True)],
                          'ios': [('ios', True)], 'android': [('android', True)]}, COVERAGE)

    def fixture(self, root):
        directory = root/'results';directory.mkdir()
        config = dict(schema=1, platform='ios', backend='ios', baseline=dict(revision='base'),
                      candidate=dict(revision='head'), rounds=16, iterations=1000)
        report = dict(schema=1, platform='ios', passed=False, cases=[dict(case='mixed', status='regression')],
                      identity={}, issues=[], decision_stage='confirmation', confirmation=dict(attempted=True))
        (directory/'config.json').write_text(json.dumps(config))
        (directory/'report.json').write_text(json.dumps(report))
        return config, report

    def test_extracts_original_format_without_changing_gate(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp);self.fixture(root)
            result = collect(root, 'ios', 'base', 'head', 'failure', [CASE])
            row = result['results'][0]
            self.assertEqual('shape', result['scope'])
            self.assertEqual('fail', row['status'])
            self.assertEqual('confirmation', row['decision_stage'])
            self.assertEqual(16, row['rounds'])
            self.assertEqual(1000, row['iterations'])
            self.assertEqual(CASE['text'], row['cases'][0]['text'])

    def test_missing_stale_skipped_incomplete_or_rendering_reports_never_pass(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            self.assertTrue(all(r['status']=='unavailable' for r in collect(root, 'macos', 'base', 'head', 'success', [CASE])['results']))
            config, report = self.fixture(root)
            for mutate in [lambda: config.update(mode='render'),
                           lambda: config.update(cache_disabled=False),
                           lambda: config['candidate'].update(revision='stale'),
                           lambda: report.update(cases=[])]:
                mutate()
                (root/'results/config.json').write_text(json.dumps(config))
                (root/'results/report.json').write_text(json.dumps(report))
                self.assertEqual('unavailable', collect(root, 'ios', 'base', 'head', 'success', [CASE])['results'][0]['status'])
                config, report = dict(config, mode='shape', cache_disabled=True, candidate=dict(revision='head')), dict(report, cases=[dict(case='mixed')])
            self.assertEqual('unavailable', collect(root, 'ios', 'base', 'head', 'skipped', [CASE])['results'][0]['status'])
            (root/'results/report.json').write_text('{broken')
            self.assertEqual('unavailable', collect(root, 'ios', 'base', 'head', 'success', [CASE])['results'][0]['status'])
