#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Extract small data-only PR artifacts from measured rendering reports."""
import argparse
import json
from pathlib import Path

COVERAGE = {'macos': [('macos', True), ('macos', False), ('skity', True)],
            'ios': [('ios', True), ('ios', False), ('skity_coretext', True)],
            'android': [('android', True), ('android', False), ('skity', True)]}


def collect(root, platform, baseline, candidate, outcome):
    results = []
    for backend, disabled in COVERAGE[platform]:
        entry = dict(backend=backend, cache_disabled=disabled, status='unavailable')
        file = root/'rendering'/backend/('off' if disabled else 'on')/'report.json'
        if outcome in ('success', 'failure') and file.is_file():
            report = json.loads(file.read_text())
            if (report.get('schema') == 1 and report.get('platform') == platform and
                    report.get('backend') == backend and report.get('mode') == 'render' and
                    report.get('cache_disabled') is disabled and
                    report.get('baseline') == baseline and report.get('candidate') == candidate):
                entry.update({key: report[key] for key in
                              ('cases', 'identity', 'rounds', 'iterations', 'issues', 'decision_stage', 'confirmation')})
                entry['status'] = 'pass' if report['passed'] else 'fail'
                entry['request_schedule'] = report.get('request_schedule', 'case-paired')
        results.append(entry)
    return dict(schema=1, platform=platform, baseline=baseline, candidate=candidate,
                scope='cpu-layout-draw', measurement_outcome=outcome, results=results)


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
