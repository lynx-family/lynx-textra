# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
import json
import tempfile
import unittest
from pathlib import Path

from report import collect, COVERAGE


class ReportTest(unittest.TestCase):
    def test_cache_on_is_only_expected_for_native_backends(self):
        self.assertEqual(10, sum(map(len, COVERAGE.values())))
        for platform, rows in COVERAGE.items():
            self.assertEqual([(platform, False)], [r for r in rows if not r[1]])

    def test_missing_or_skipped_measurements_never_pass(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for outcome in ('success', 'failure', 'skipped', 'cancelled', ''):
                result = collect(root, 'macos', 'base', 'head', outcome)
                self.assertTrue(all(r['status'] == 'unavailable' for r in result['results']))

    def test_only_matching_final_reports_are_extracted(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            file = root/'rendering/ios/off/report.json'
            file.parent.mkdir(parents=True)
            report = dict(schema=1, platform='ios', backend='ios', mode='render',
                          cache_disabled=True, baseline='base', candidate='head',
                          passed=False, cases=[dict(case='mixed-scripts')], identity={},
                          rounds=16, iterations=1000, issues=[], decision_stage='confirmation',
                          confirmation=dict(attempted=True))
            file.write_text(json.dumps(report))
            result = collect(root, 'ios', 'base', 'head', 'failure')
            self.assertEqual('fail', result['results'][0]['status'])
            self.assertEqual('confirmation', result['results'][0]['decision_stage'])
            self.assertEqual('unavailable', result['results'][1]['status'])
            for candidate, outcome in [('old', 'success'), ('head', 'skipped')]:
                self.assertEqual('unavailable', collect(root, 'ios', 'base', candidate, outcome)['results'][0]['status'])


if __name__ == '__main__':
    unittest.main()
