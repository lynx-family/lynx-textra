#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Regression tests for the gate's pass/fail contract, with synthetic timings."""
import contextlib
import copy
import io
import json
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

from pathlib import Path

import gate

BASE = '1' * 40
HEAD = '2' * 40
CASE = dict(id='ascii', text='abc', rtl=False, primary='default')
ADAPTER = '''import json, sys
r = json.load(sys.stdin)
version, mode = sys.argv[1:]
if mode == 'exit': sys.exit(3)
identity = {k: k for k in ['device','os','arch','fonts','dependencies','benchmark']}
identity['backend'] = r['backend']
if mode == 'identity': identity['os'] = version
value = 12 if mode == 'slow' and version == 'candidate' else 10
output = dict(glyphs=3, missing=0, signature='same')
if mode == 'changed' and version == 'candidate': output['signature'] = 'changed'
if mode == 'missing': output['missing'] = 1
json.dump(dict(schema=1, request_id=r['request_id'], revision=r['revision'],
case=r['case']['id'], cache_disabled=True, identity=identity, output=output,
batches=[dict(shape=value-1, cleanup=1, total=value) for _ in range(r['batches'])]), sys.stdout)
'''


class GateTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.adapter = self.root / 'adapter.py'
        self.adapter.write_text(ADAPTER)

    def config(self, mode='pass'):
        config = dict(schema=1, platform='macos', backend='macos', rounds=8,
                      warmup=1, batches=3, iterations=1, timeout=5)
        for version, revision in [('baseline', BASE), ('candidate', HEAD)]:
            config[version] = dict(revision=revision,
                command=[sys.executable, str(self.adapter), version, mode],
                artifacts=[dict(path=str(self.adapter), sha256=gate.digest(self.adapter))])
        return config

    def measure(self, mode):
        with contextlib.redirect_stdout(io.StringIO()):
            report = gate.run(self.config(mode), [CASE], self.root / mode)
        self.assertTrue((self.root / mode / 'raw.json').exists())
        return report

    def test_rendering_cache_states_and_direct_total(self):
        code = ADAPTER.replace("cache_disabled=True, identity=identity", "cache_disabled=r['cache_disabled'], mode='render', identity=identity")
        code = code.replace("dict(shape=value-1, cleanup=1, total=value)",
                            "dict(setup=1, layout=value-4, draw=2, cleanup=1, total=value)")
        self.adapter.write_text(code)
        for disabled in (True, False):
            config = dict(self.config(), mode='render', cache_disabled=disabled)
            with contextlib.redirect_stdout(io.StringIO()):
                report = gate.run(config, [CASE], self.root/str(disabled))
            self.assertTrue(report['passed'])
            self.assertIs(report['cache_disabled'], disabled)
            self.assertEqual(CASE['text'], report['cases'][0]['text'])
            for phase in ('setup', 'layout', 'draw', 'cleanup', 'total'):
                self.assertIn(phase, report['cases'][0])
        with self.assertRaises(ValueError):
            gate.validate_config(dict(self.config(), mode='render', backend='skity', cache_disabled=False))

    def staged_adapter(self, mode):
        counter = self.root / 'invocations.txt'
        code = ADAPTER.replace("version, mode = sys.argv[1:]", """version, mode = sys.argv[1:]
from pathlib import Path
counter = Path({counter!r})
n = int(counter.read_text()) + 1 if counter.exists() else 1
counter.write_text(str(n))""".format(counter=str(counter)))
        code = code.replace("value = 12 if mode == 'slow' and version == 'candidate' else 10",
            "value = 12 if version == 'candidate' and n <= 16 else 10")
        if mode == 'drift':
            code = code.replace("output = dict(glyphs=3, missing=0, signature='same')",
                                "output = dict(glyphs=3, missing=0, signature='same' if n <= 16 else 'different')")
        if mode == 'identity_drift':
            code = code.replace("identity['backend'] = r['backend']",
                                "identity['backend'] = r['backend']; identity['os'] = 'old' if n <= 16 else 'new'")
        if mode == 'later_exit':
            code += "\nif n > 16: sys.exit(3)\n"
        self.adapter.write_text(code)
        return self.config(mode)

    def test_transient_timing_failure_requires_independent_full_confirmation(self):
        config = self.staged_adapter('transient')
        output = self.root / 'transient'
        with contextlib.redirect_stdout(io.StringIO()):
            report = gate.run(config, [CASE], output)
        self.assertTrue(report['passed'])
        self.assertEqual('confirmation', report['decision_stage'])
        self.assertEqual('regression', report['initial_cases'][0]['status'])
        self.assertEqual(16, json.loads((output/'config.json').read_text())['rounds'])
        self.assertEqual(16, len(json.loads((output/'initial/raw.json').read_text())))
        self.assertEqual(32, len(json.loads((output/'confirmation/raw.json').read_text())))
        self.assertEqual(json.loads((output/'confirmation/raw.json').read_text()),
                         json.loads((output/'raw.json').read_text()))
        self.assertIn('Initial timing-only regressions: ascii', (output/'summary.md').read_text())

    def test_cross_stage_identity_output_and_execution_errors_fail(self):
        for mode in ('drift', 'identity_drift', 'later_exit'):
            config = self.staged_adapter(mode)
            # Reset the fixture counter for an independent initial stage.
            (self.root/'invocations.txt').unlink(missing_ok=True)
            with contextlib.redirect_stdout(io.StringIO()):
                report = gate.run(config, [CASE], self.root/mode)
            self.assertFalse(report['passed'])
            self.assertTrue(report['issues'])
            self.assertIn('Performance gate: FAIL', (self.root/mode/'summary.md').read_text())

    def test_correctness_failure_is_not_confirmed(self):
        report = self.measure('changed')
        self.assertFalse(report['confirmation']['attempted'])
        self.assertFalse((self.root/'changed/confirmation').exists())

    def test_aa_control_preserves_initial_noise_failure(self):
        config = self.config('slow')
        config['candidate']['revision'] = BASE
        config['aa_control'] = True
        with contextlib.redirect_stdout(io.StringIO()):
            report = gate.run(config, [CASE], self.root/'aa')
        self.assertFalse(report['passed'])
        self.assertFalse(report['confirmation']['attempted'])
        self.assertEqual(8, report['cases'][0]['total']['slower_pairs'])

    def test_sampling_defaults_and_confirmation_policy(self):
        config = self.config()
        del config['iterations']
        self.adapter.write_text(ADAPTER.replace('output=output,', "output=output, observed_iterations=r['iterations'],"))
        for v in ('baseline', 'candidate'):
            config[v]['artifacts'][0]['sha256'] = gate.digest(self.adapter)
        with contextlib.redirect_stdout(io.StringIO()):
            gate.run(config, [CASE], self.root/'defaults')
        response = json.loads((self.root/'defaults/initial/0-baseline-ascii.stdout').read_text())
        self.assertEqual(1000, response['observed_iterations'])
        for value in (8, True, 15, '16'):
            config['confirmation_rounds'] = value
            with self.assertRaises(ValueError): gate.validate_config(config)
        config['confirmation_rounds'] = 16
        config['confirm_regressions'] = 'yes'
        with self.assertRaises(ValueError): gate.validate_config(config)
        self.assertTrue(gate.classify([10]*16, [12]*14+[9]*2, {})['regression'])
        self.assertFalse(gate.classify([10]*16, [12]*13+[9]*3, {})['regression'])

    def test_confirmation_cannot_ignore_a_new_failing_case(self):
        config = self.staged_adapter('move')
        text = self.adapter.read_text().replace(
            "value = 12 if version == 'candidate' and n <= 16 else 10",
            "value = 12 if version == 'candidate' and ((n <= 32 and r['case']['id'] == 'ascii') or (n > 32 and r['case']['id'] == 'second')) else 10")
        self.adapter.write_text(text)
        for v in ('baseline', 'candidate'):
            config[v]['artifacts'][0]['sha256'] = gate.digest(self.adapter)
        with contextlib.redirect_stdout(io.StringIO()):
            report = gate.run(config, [CASE, dict(CASE, id='second')], self.root/'move')
        self.assertFalse(report['passed'])
        self.assertEqual(['ascii'], report['confirmation']['initial_regressions'])
        self.assertEqual(['pass', 'regression'], [r['status'] for r in report['cases']])

    def test_diagnostic_opt_out_keeps_initial_failure(self):
        config = dict(self.config('slow'), confirm_regressions=False)
        with contextlib.redirect_stdout(io.StringIO()):
            report = gate.run(config, [CASE], self.root/'optout')
        self.assertFalse(report['passed'])
        self.assertFalse(report['confirmation']['attempted'])

    def test_missing_artifact_before_confirmation_preserves_failure_report(self):
        original = gate._run_once
        def measure(config, cases, output):
            report = original(config, cases, output)
            if output.name == 'initial': self.adapter.unlink()
            return report
        with mock.patch.object(gate, '_run_once', side_effect=measure), \
             contextlib.redirect_stdout(io.StringIO()):
            report = gate.run(self.config('slow'), [CASE], self.root/'removed')
        self.assertFalse(report['passed'])
        self.assertFalse(report['confirmation']['completed'])
        self.assertIn('confirmation invalid', report['issues'][0]['reason'])
        self.assertTrue((self.root/'removed/report.json').exists())

    def test_equal_timings_pass(self):
        self.assertTrue(self.measure('pass')['passed'])

    def test_sustained_regression_fails(self):
        report = self.measure('slow')
        self.assertFalse(report['passed'])
        self.assertEqual(report['cases'][0]['status'], 'regression')
        self.assertEqual(report['cases'][0]['total']['slower_pairs'], 16)

    def test_output_change_and_missing_glyphs_fail(self):
        self.assertEqual(self.measure('changed')['cases'][0]['status'], 'output_changed')
        self.assertEqual(self.measure('missing')['cases'][0]['status'], 'missing_glyphs')

    def test_identity_drift_and_crashes_fail_without_repeated_attempts(self):
        self.assertFalse(self.measure('identity')['passed'])
        report = self.measure('exit')
        self.assertFalse(report['passed'])
        self.assertEqual(len(report['issues']), 2)

    def test_single_noisy_round_and_tiny_absolute_change_do_not_fail(self):
        self.assertFalse(gate.classify([10]*8, [10]*7+[30], {})['regression'])
        self.assertFalse(gate.classify([1]*8, [1.5]*8, {})['regression'])
        self.assertTrue(gate.classify([10]*8, [12]*8, {})['regression'])

    def test_bad_sampling_and_policy_are_rejected(self):
        for key, value in [('rounds', 7), ('rounds', True), ('batches', 1),
                           ('iterations', -1), ('warmup', 0)]:
            config = self.config()
            config[key] = value
            with self.assertRaises(ValueError): gate.validate_config(config)
        config = self.config()
        config['policy'] = dict(relative=float('nan'))
        with self.assertRaises(ValueError): gate.validate_config(config)

    def test_artifact_drift_is_rejected(self):
        config = self.config()
        self.adapter.write_text(ADAPTER + '\n# changed\n')
        with self.assertRaises(ValueError): gate.validate_config(config)

    def test_same_revision_requires_explicit_aa_control(self):
        config = self.config()
        config['candidate']['revision'] = BASE
        with self.assertRaises(ValueError): gate.validate_config(config)
        config['aa_control'] = True
        gate.validate_config(config)

    def test_stale_wrong_revision_and_nan_responses_are_rejected(self):
        request = dict(schema=1, request_id='fresh', revision=HEAD, backend='macos',
                       case=CASE, batches=3)
        response = dict(schema=1, request_id='fresh', revision=HEAD, case='ascii',
                        cache_disabled=True, identity={k: k for k in gate.IDENTITY},
                        output=dict(glyphs=3, missing=0, signature='abc'),
                        batches=[dict(shape=9, cleanup=1, total=10)]*3)
        response['identity']['backend'] = 'macos'
        gate.validate_response(response, request)
        for key, value in [('request_id', 'stale'), ('revision', BASE),
                           ('cache_disabled', False)]:
            bad = copy.deepcopy(response)
            bad[key] = value
            with self.assertRaises(ValueError): gate.validate_response(bad, request)
        bad = copy.deepcopy(response)
        bad['batches'][0]['total'] = float('nan')
        with self.assertRaises(ValueError): gate.validate_response(bad, request)

    def test_persistent_adapter_reuses_process_and_reports_regressions(self):
        lines = ADAPTER.splitlines()
        server = lines[0] + '\nfor line in sys.stdin:\n' + '\n'.join(
            '    ' + line.replace('r = json.load(sys.stdin)', 'r = json.loads(line)')
            for line in lines[1:]) + "\n    sys.stdout.write('\\n'); sys.stdout.flush()\n"
        self.adapter.write_text(server)
        config = self.config('slow')
        for version in ['baseline', 'candidate']:
            config[version]['protocol'] = 'jsonl'
        with contextlib.redirect_stdout(io.StringIO()):
            report = gate.run(config, [CASE, dict(CASE, id='second')], self.root/'persistent')
        self.assertFalse(report['passed'])
        self.assertTrue(all(x['status'] == 'regression' for x in report['cases']))
        self.assertEqual(report['issues'], [])

    def test_persistent_timeout_restarts_host_for_next_case(self):
        self.adapter.write_text("import json,sys,time\nfor line in sys.stdin:\n"
            " r=json.loads(line)\n if r.get('hang'): time.sleep(10)\n"
            " print(json.dumps({'ok':True}),flush=True)\n")
        adapter = gate.JsonLinesAdapter([sys.executable, str(self.adapter)], self.root/'host.log')
        try:
            with self.assertRaises(subprocess.TimeoutExpired):
                adapter.invoke(dict(hang=True), 0.05)
            self.assertIsNone(adapter.process)
            self.assertEqual(json.loads(adapter.invoke(dict(hang=False), 2).stdout), {'ok': True})
        finally:
            adapter.close()
            adapter.stderr.close()

    def test_gate_does_not_restart_failed_persistent_hosts_for_remaining_texts(self):
        for error in [ValueError('persistent adapter exited 1'),
                      subprocess.TimeoutExpired(['host'], 60)]:
            with self.subTest(error=error):
                config = self.config()
                for version in ['baseline', 'candidate']:
                    config[version]['protocol'] = 'jsonl'
                directory = self.root/('timeout' if isinstance(error, subprocess.TimeoutExpired) else 'exit')
                with mock.patch.object(gate.JsonLinesAdapter, 'invoke', side_effect=error) as invoke, \
                        contextlib.redirect_stdout(io.StringIO()):
                    report = gate.run(config, [CASE, dict(CASE, id='second')], directory)
                self.assertEqual(invoke.call_count, 2)
                self.assertFalse(report['passed'])
                self.assertFalse(report['confirmation']['attempted'])
                self.assertEqual(len(report['issues']), 2)
                self.assertTrue(all(row['status'] == 'invalid' for row in report['cases']))

    def test_append_only_journal_matches_raw_round_snapshots(self):
        config = self.config()
        directory = self.root/'journal'
        with contextlib.redirect_stdout(io.StringIO()):
            gate.run(config, [CASE], directory)
        raw = json.loads((directory/'initial/raw.json').read_text())
        journal = [json.loads(line) for line in
                   (directory/'initial/samples.jsonl').read_text().splitlines()]
        self.assertEqual(raw, journal)
        self.assertEqual(len(journal), 16)
        self.assertTrue(all(row['adapter_wall_seconds'] > 0 for row in raw))

    def test_persistent_close_allows_app_launcher_cleanup(self):
        marker = self.root/'cleaned'
        self.adapter.write_text("import json,sys\ntry:\n for line in sys.stdin:\n"
            "  print(json.dumps({'ok':True}),flush=True)\nfinally:\n"
            + " open("+repr(str(marker))+",'w').write('stopped')\n")
        adapter = gate.JsonLinesAdapter([sys.executable,str(self.adapter)],self.root/'host.log')
        try:
            adapter.invoke({},2)
        finally:
            adapter.close()
            adapter.stderr.close()
        self.assertEqual(marker.read_text(),'stopped')

    def test_all_platform_labels_use_the_same_validation_contract(self):
        for platform in gate.PLATFORMS:
            config = self.config()
            config['platform'] = platform
            config['backend'] = 'skity' if platform == 'windows' else platform
            gate.validate_config(config)

    def test_timeout_stops_adapter(self):
        with self.assertRaises(subprocess.TimeoutExpired):
            gate.invoke([sys.executable, '-c', 'import time; time.sleep(10)'], {}, 0.05)


if __name__ == '__main__':
    unittest.main()
