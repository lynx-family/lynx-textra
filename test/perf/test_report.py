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

    def test_skity_probe_keeps_real_timings_without_fabricating_deltas(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            config, report = self.fixture(root)
            probe = dict(id='Vai-Lao-Balinese-Han', text='ꕥ᭄້兜兜...')
            config.update(platform='macos', backend='skity', unpaired_marks=[probe['id']])
            report.update(platform='macos', passed=True)
            report['cases'][0]['status'] = 'pass'
            report['cases'].append(dict(case=probe['id'], status='candidate_only',
                                        total=dict(candidate_us=12)))
            folder = root/'results/skity'
            folder.mkdir()
            (folder/'config.json').write_text(json.dumps(config))
            (folder/'report.json').write_text(json.dumps(report))
            entry = collect(root, 'macos', 'base', 'head', 'success', [CASE, probe])['results'][1]
            self.assertEqual([r['case'] for r in entry['cases']], ['mixed'])
            self.assertEqual(entry['candidate_only'][0]['total'], {'candidate_us': 12})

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
