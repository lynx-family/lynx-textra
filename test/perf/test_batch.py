# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Batching must preserve every case, pairing, and failure decision."""
import contextlib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

import app_adapter

import gate
from test_gate import ADAPTER, BASE, HEAD


class BatchTest(unittest.TestCase):
    def test_round_batching_keeps_all_samples_and_rotates_order(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            server = root/'server.py'
            log = root/'envelopes.jsonl'
            body = ADAPTER[ADAPTER.index('identity = '):].replace('sys.stdout)', 'sys.stdout); print(flush=True)')
            server.write_text('import json, sys\nfrom pathlib import Path\nversion, mode = sys.argv[1:]\n'
                              'for line in sys.stdin:\n    envelope = json.loads(line)\n'
                              f'    with Path({str(log)!r}).open("a") as log: log.write(json.dumps([version, [r["case"]["id"] for r in envelope["requests"]]])+"\\n")\n'
                              '    for r in envelope["requests"]:\n'+''.join('        '+line+'\n' for line in body.splitlines()))
            config = dict(schema=1, platform='ios', backend='ios', batch_requests=True,
                          rounds=8, warmup=1, batches=3, iterations=1, timeout=5)
            for version, revision in [('baseline', BASE), ('candidate', HEAD)]:
                config[version] = dict(revision=revision, protocol='jsonl',
                                      command=[sys.executable, str(server), version, 'pass'],
                                      artifacts=[dict(path=str(server), sha256=gate.digest(server))])
            cases = [dict(id=str(i), text='abc', rtl=False, primary='default') for i in range(33)]
            with contextlib.redirect_stdout(io.StringIO()):
                report = gate.run(config, cases, root/'results')
            self.assertTrue(report['passed'], report['issues'])
            self.assertEqual('round-batch', report['request_schedule'])
            envelopes = [json.loads(line) for line in log.read_text().splitlines()]
            self.assertEqual(16, len(envelopes))
            self.assertEqual(528, len(json.loads((root/'results/raw.json').read_text())))
            for trial in range(8):
                a, b = envelopes[trial*2:trial*2+2]
                self.assertEqual(['baseline', 'candidate'] if trial % 2 == 0 else ['candidate', 'baseline'], [a[0], b[0]])
                self.assertEqual(a[1], b[1])
                self.assertEqual(str(trial), a[1][0])

            for version in ('baseline', 'candidate'):
                config[version]['command'][-1] = 'slow'
            log.write_text('')
            with contextlib.redirect_stdout(io.StringIO()):
                report = gate.run(config, cases[:3], root/'confirmation')
            self.assertFalse(report['passed'])
            self.assertEqual('confirmation', report['decision_stage'])
            self.assertEqual(48, len(log.read_text().splitlines()))
            self.assertEqual(3, len(report['cases']))
            self.assertEqual(16, report['rounds'])

    def test_batch_exit_and_timeout_fail_without_hanging(self):
        import subprocess
        for body, error in [('import sys\nsys.exit(3)', ValueError),
                            ('import time\ntime.sleep(10)', subprocess.TimeoutExpired)]:
            with tempfile.TemporaryDirectory() as directory:
                adapter = gate.JsonLinesAdapter([sys.executable, '-c', body], Path(directory)/'stderr')
                try:
                    with self.assertRaises(error):
                        list(adapter.invoke_many([{}, {}], .1))
                finally:
                    adapter.close(force=True)
                    adapter.stderr.close()

    def test_ios_batch_rejects_stale_reply_and_times_out_missing_cases(self):
        requests = [dict(request_id='first', case=dict(id='a')),
                    dict(request_id='second', case=dict(id='b'))]
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            state = dict(directory=root)
            def launch(*args, **kwargs):
                (root/'response.jsonl').write_text(json.dumps(dict(request_id='wrong'))+'\n')
            with mock.patch.object(app_adapter, 'call', side_effect=launch):
                with self.assertRaisesRegex(ValueError, 'out-of-order'):
                    list(app_adapter.ios_batch('device', 'package', requests, .1, state))
            def partial(*args, **kwargs):
                (root/'response.jsonl').write_text(json.dumps(dict(request_id='first'))+'\n')
            with mock.patch.object(app_adapter, 'call', side_effect=partial):
                responses = app_adapter.ios_batch('device', 'package', requests, .01, state)
                self.assertEqual('first', next(responses)['request_id'])
                with self.assertRaisesRegex(TimeoutError, 'b'):
                    next(responses)

    def test_native_failure_preserves_error_code(self):
        with self.assertRaisesRegex(ValueError, 'code=3'):
            gate.validate_response(dict(error='font load', code=3), {})


if __name__ == '__main__':
    unittest.main()
