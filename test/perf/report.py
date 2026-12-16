#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Export existing shaping-gate results without changing measurement or policy."""
import argparse
import json
from pathlib import Path

from gate import MIXED_MARKS, digest

HERE = Path(__file__).resolve().parent
COVERAGE = {'macos': [('macos', True), ('skity', True)],
            'ios': [('ios', True)], 'android': [('android', True)]}


def collect(root, platform, baseline, candidate, outcome, cases=None):
    manifest = json.loads((HERE/'cases.json').read_text())['cases'] if cases is None else cases
    texts = {case['id']: case['text'] for case in manifest}
    results = []
    for backend, disabled in COVERAGE[platform]:
        entry = dict(backend=backend, cache_disabled=disabled, status='unavailable')
        directory = root/'results'/backend if platform == 'macos' else root/'results'
        report_path, config_path = directory/'report.json', directory/'config.json'
        if outcome in ('success', 'failure') and report_path.is_file() and config_path.is_file():
            try:
                report = json.loads(report_path.read_text())
                config = json.loads(config_path.read_text())
                rows = report['cases']
                valid = (report.get('schema') == 1 and report.get('platform') == platform
                         and config.get('platform') == platform and config.get('backend') == backend
                         and config.get('mode', 'shape') == 'shape' and config.get('cache_disabled', True) is True
                         and config['baseline']['revision'] == baseline
                         and config['candidate']['revision'] == candidate
                         and len(rows) == len(texts) and {row['case'] for row in rows} == set(texts))
                if cases is None:
                    valid = valid and config.get('cases_sha256') == digest(HERE/'cases.json')
                unpaired = set(config.get('unpaired_marks', []))
                if unpaired and (backend != 'skity' or not unpaired <= MIXED_MARKS):
                    continue
                if valid:
                    entry.update({key: report[key] for key in
                                  ('identity', 'issues', 'decision_stage', 'confirmation')})
                    # Only paired rows have deltas for the PR bot. Keep first-run
                    # Skity timings in the job summary and full JSON artifact.
                    labeled = [dict(row, text=texts[row['case']]) for row in rows]
                    entry.update(cases=[row for row in labeled if row['case'] not in unpaired],
                                 candidate_only=[row for row in labeled if row['case'] in unpaired],
                                 rounds=config.get('rounds', 8), iterations=config.get('iterations', 1000),
                                 status='pass' if report['passed'] else 'fail')
            except (ValueError, KeyError, TypeError):
                pass  # Malformed, stale or incomplete data is never promoted to a pass.
        results.append(entry)
    return dict(schema=1, platform=platform, baseline=baseline, candidate=candidate,
                scope='shape', measurement_outcome=outcome, results=results)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--platform', choices=COVERAGE, required=True)
    parser.add_argument('--baseline', required=True)
    parser.add_argument('--candidate', required=True)
    parser.add_argument('--outcome', required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    report = collect(args.root, args.platform, args.baseline, args.candidate, args.outcome)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
