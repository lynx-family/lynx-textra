#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Collect small data-only shards; missing scopes remain explicitly unavailable."""
import argparse
import json
from pathlib import Path
import shutil
import tempfile

from report import COVERAGE, collect


def aggregate(root, platform, baseline, candidate):
    with tempfile.TemporaryDirectory() as directory:
        target = Path(directory)
        for backend, disabled in COVERAGE[platform]:
            cache = 'off' if disabled else 'on'
            source = root/f'performance-shard-{platform}-render-{backend}-{cache}'/'report.json'
            if source.is_file():
                destination = target/'rendering'/backend/cache/'report.json'
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, destination)
        return collect(target, platform, baseline, candidate, 'success')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--baseline', required=True)
    parser.add_argument('--candidate', required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    for platform in COVERAGE:
        report = aggregate(args.root, platform, args.baseline, args.candidate)
        destination = args.output/platform/'report.json'
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(json.dumps(report, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
