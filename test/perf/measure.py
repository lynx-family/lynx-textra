#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License, Version 2.0.
"""Measure a previously built pair on one runner/device, without rebuilding."""
import argparse
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import zipfile

from bundle import load
from gate import run
from run_platform import ios_simulator

HERE = Path(__file__).resolve().parent


def execute(command):
    return subprocess.check_output(command, text=True).strip()


def extract_app(archive, destination):
    with zipfile.ZipFile(archive) as package:
        for name in package.namelist():
            path = Path(name)
            if path.is_absolute() or '..' in path.parts:
                raise ValueError('unsafe app archive')
        package.extractall(destination)
    apps = list(destination.glob('*.app'))
    if len(apps) != 1:
        raise ValueError('expected one benchmark app')
    (apps[0]/'perf_host').chmod(0o755)
    return apps[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--bundle', type=Path, required=True)
    parser.add_argument('--baseline', required=True)
    parser.add_argument('--candidate', required=True)
    parser.add_argument('--backend', required=True)
    parser.add_argument('--mode', choices=['shape', 'render'], required=True)
    parser.add_argument('--cache', choices=['off', 'on'], default='off')
    parser.add_argument('--device')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    config = load(args.bundle.resolve(), args.baseline, args.candidate)
    target = config['platform']
    native = args.backend == target
    if args.cache == 'on' and (not native or args.mode != 'render'):
        parser.error('cache-on is only measured for native rendering')
    config.update(backend=args.backend, mode=args.mode, cache_disabled=args.cache == 'off',
                  batch_requests=target != 'macos', iterations=100 if args.mode == 'render' else 1000)
    if native:
        config['fonts'] = []
    args.output.mkdir(parents=True, exist_ok=False)
    device, owned = None, False
    adb = str(Path(os.environ.get('ANDROID_HOME', ''))/'platform-tools/adb')
    installed = []
    try:
        if target == 'ios':
            device, owned = ios_simulator(args.device)
            subprocess.run(['xcrun', 'simctl', 'boot', device], capture_output=True, check=False)
            subprocess.run(['xcrun', 'simctl', 'bootstatus', device, '-b'], check=True, timeout=300)
        elif target == 'android':
            device = args.device or os.environ.get('ANDROID_SERIAL')
            if not device or not device.startswith('emulator-'):
                raise ValueError('an owned Android emulator is required')
        arch = (execute([adb, '-s', device, 'shell', 'getprop', 'ro.product.cpu.abi'])
                if target == 'android' else platform.machine())
        normalize = {'aarch64': 'arm64', 'arm64-v8a': 'arm64', 'amd64': 'x86_64'}
        if normalize.get(arch.lower(), arch.lower()) != normalize.get(config['bundle_architecture'].lower(), config['bundle_architecture'].lower()):
            raise ValueError('runner and bundle architectures differ')
        for version in ('baseline', 'candidate'):
            item = config[version]
            if target == 'macos':
                item['command'] = [item['executable'], item['metadata'], '--server']
                continue
            package = item['package']
            if target == 'ios':
                app = extract_app(item['app'], args.output/('deploy-'+version))
                subprocess.run(['xcrun', 'simctl', 'install', device, str(app)], check=True)
            else:
                subprocess.run([adb, '-s', device, 'install', '--no-incremental', '-r', item['app']], check=True)
            installed.append(package)
            item['command'] = [sys.executable, str(HERE/'app_adapter.py'), '--platform', target,
                               '--device', device, '--package', package, '--timeout', str(config.get('timeout', 60))]
            if target == 'android':
                item['command'] += ['--adb', adb]
        (args.output/'config.json').write_text(json.dumps(config, indent=2))
        report = run(config, json.loads((HERE/'cases.json').read_text())['cases'], args.output/'results')
        return 0 if report['passed'] else 1
    finally:
        for package in installed:
            commands = ([['xcrun', 'simctl', 'terminate', device, package],
                         ['xcrun', 'simctl', 'uninstall', device, package]] if target == 'ios' else
                        [[adb, '-s', device, 'shell', 'am', 'force-stop', package],
                         [adb, '-s', device, 'uninstall', package]])
            for command in commands:
                subprocess.run(command, capture_output=True, timeout=20, check=False)
        if owned:
            subprocess.run(['xcrun', 'simctl', 'delete', device], capture_output=True, timeout=30, check=False)
        for version in ('baseline', 'candidate'):
            shutil.rmtree(args.output/('deploy-'+version), ignore_errors=True)


if __name__ == '__main__':
    raise SystemExit(main())
