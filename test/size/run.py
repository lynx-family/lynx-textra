#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Build comparable Release libraries from two pinned revisions, then report size."""
import argparse
import hashlib
import json
import os
import platform as host_platform
import re
import shutil
import subprocess
import sys
from pathlib import Path

from report import android_artifacts, artifact, compare, markdown, THRESHOLD

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'perf'))
from paired_build import build_pair, job_budget
from platform_build import checkout, cleanup, execute


def windows_exports(tree):
    names = set()
    for header in (tree / 'public/textra/capi').glob('*.h'):
        text = re.sub(r'/\*.*?\*/|//[^\n]*', '', header.read_text(), flags=re.S)
        names.update(re.findall(r'TEXTRA_API\s+[^;{}]*?\b(textra_[a-z0-9_]+)\s*\(', text))
    if not names:
        raise ValueError('no C API exports found')
    return 'EXPORTS\n' + '\n'.join(sorted(names)) + '\n'


def native_build(source, tree, output, platform, cpu, jobs, test_candidate=False):
    arguments = dict(is_debug=False, use_flutter_cxx=False, target_cpu=cpu)
    if platform == 'windows':
        arguments.update(target_os='win', is_clang=True)
        adapter = tree / 'test/size'
        adapter.mkdir(parents=True, exist_ok=True)
        shutil.copy2(HERE / 'BUILD.gn', adapter / 'BUILD.gn')
        (adapter / 'textra.def').write_text(windows_exports(tree))
        root = tree / 'BUILD.gn'
        root.write_text(root.read_text() + '\ngroup("size_check") { deps = [ "//test/size:size_library" ] }\n')
        target, filename = 'test/size:size_library', 'lynxtextra.dll'
    else:
        arguments.update(use_xcode=True, use_flutter_cxx=True)
        target, filename = 'platform/mac:lynxtextra', 'liblynxtextra.dylib'
    flags = ' '.join(key + '=' + json.dumps(value) for key, value in arguments.items())
    suffix = '.exe' if os.name == 'nt' else ''
    subprocess.run([str(source / ('buildtools/gn/gn' + suffix)), 'gen', str(output),
                    '--root=' + str(tree), '--args=' + flags], check=True)
    # Match the paired benchmark's historical-build compatibility: retain
    # diagnostics without making size measurement a duplicate warning gate.
    diagnostics = ['-Wno-error=shorten-64-to-32']
    if platform == 'macos':
        flag = '-Wno-error=nontrivial-memcall'
        probe = subprocess.run(['xcrun', 'clang++', '-Werror', flag, '-fsyntax-only', '-x', 'c++', '-'],
                               input='', text=True, capture_output=True)
        if probe.returncode == 0:
            diagnostics.append(flag)
    for path in (output / 'obj').rglob('*.ninja'):
        selected = diagnostics if not test_candidate or 'third_party' in path.parts else []
        path.write_text('\n'.join(line + ' ' + ' '.join(selected)
                                  if line.startswith('cflags_cc = ') else line
                                  for line in path.read_text().split('\n')))
    targets = [target]
    if test_candidate and platform == 'macos':
        targets += ['backend_test', 'capi_test', 'capi_host_paint_test']
    subprocess.run([str(source / ('buildtools/ninja/ninja' + suffix)), '-C', str(output),
                    '-j', str(jobs)] + targets, check=True)
    if test_candidate and platform == 'macos':
        for name in ('backend_test', 'capi_test', 'capi_host_paint_test'):
            subprocess.run([str(output / name)], cwd=output, check=True)
    raw = output / filename
    if platform == 'macos':
        stripped = output / ('stripped-' + filename)
        subprocess.run(['xcrun', 'strip', '-S', '-x', '-o', str(stripped), str(raw)], check=True)
        raw = stripped
    return raw, dict(gn=arguments, diagnostics=diagnostics)


def android_build(tree, output, jobs):
    project = tree / 'platform/android'
    sdk = os.environ.get('ANDROID_HOME') or os.environ.get('ANDROID_SDK_ROOT')
    if not sdk:
        raise ValueError('Android SDK unavailable')
    (project / 'local.properties').write_text('sdk.dir=' + Path(sdk).as_posix() + '\n')
    # Bound the external Ninja compiler as well as Gradle's worker pool. Apply
    # identical scheduling-only settings to both owned checkouts.
    cmake = project / 'lynxtextra/CMakeLists.txt'
    text = cmake.read_text()
    marker = 'project(lynxtextra)'
    if text.count(marker) != 1:
        raise ValueError('unrecognized Android CMake project')
    text = text.replace(marker, marker + '\nset_property(GLOBAL PROPERTY JOB_POOLS size_compile=' +
                        str(jobs) + ' size_link=1)\nset(CMAKE_JOB_POOL_COMPILE size_compile)\n' +
                        'set(CMAKE_JOB_POOL_LINK size_link)')
    cmake.write_text(text)
    subprocess.run([str(project / 'gradlew'), ':lynxtextra:assembleRelease', '--no-daemon',
                    '--max-workers=' + str(jobs)], cwd=project, check=True)
    aar = project / 'lynxtextra/build/outputs/aar/lynxtextra-release.aar'
    destination = output / 'lynxtextra-release.aar'
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(aar, destination)
    (output / 'build.json').write_text(json.dumps(dict(
        command=[':lynxtextra:assembleRelease', '--no-daemon', '--max-workers=' + str(jobs)],
        sdk=str(Path(sdk).resolve()), jdk=os.environ.get('JAVA_HOME'),
        configuration='platform/android Release AAR; all configured ABIs'), indent=2))
    return destination


def compile_artifacts(source, tree, build, platform, jobs, test_candidate=False):
    if platform == 'android':
        return android_artifacts(android_build(tree, build, jobs))
    result, configurations = {}, {}
    host_cpu = 'arm64' if host_platform.machine().lower() in ('arm64', 'aarch64') else 'x64'
    for cpu in (('arm64', 'x64') if platform == 'macos' else ('x64',)):
        binary, flags = native_build(source, tree, build / cpu, platform, cpu, jobs,
                                     test_candidate=test_candidate and cpu == host_cpu)
        result[cpu + '/' + binary.name] = artifact(binary)
        configurations[cpu] = flags
    (build / 'build.json').write_text(json.dumps(configurations, indent=2))
    return result


def build_contract():
    files = (HERE / 'run.py', HERE / 'BUILD.gn', HERE / 'report.py',
             HERE.parent / 'perf/platform_build.py', HERE.parent / 'perf/paired_build.py')
    return hashlib.sha256(b''.join(file.read_bytes() for file in files)).hexdigest()


def execution_context():
    return dict(host=host_platform.node(), machine=host_platform.machine(), python=sys.version,
                ci={key: os.environ.get(key) for key in
                    ('GITHUB_RUN_ID', 'GITHUB_RUN_ATTEMPT', 'GITHUB_JOB', 'RUNNER_NAME')})


def prepared_artifacts(directory, platform, revision):
    data = json.loads((directory / 'prepared.json').read_text())
    if (data['revision'] != revision or data['platform'] != platform or data['schema'] != 1
            or data.get('contract') != build_contract() or data.get('context') != execution_context()):
        raise ValueError('prepared artifact identity mismatch')
    if not data['artifacts'] or any(Path(name).is_absolute() or '..' in Path(name).parts
                                    for name in data['artifacts']):
        raise ValueError('invalid prepared artifact paths')
    expected = ({'arm64/stripped-liblynxtextra.dylib', 'x64/stripped-liblynxtextra.dylib'}
                if platform == 'macos' else {'x64/lynxtextra.dll'})
    if platform != 'android' and set(data['artifacts']) != expected:
        raise ValueError('prepared artifact architecture set mismatch')
    # This is a same-job handoff, never an arbitrary prior-run artifact/cache.
    result = (android_artifacts(directory / 'lynxtextra-release.aar') if platform == 'android'
              else {name: artifact(directory / name) for name in data['artifacts']})
    if result != data['artifacts']:
        raise ValueError('prepared artifact bytes changed')
    return result


def prepare(source, output, platform, revision, jobs):
    if not re.fullmatch('[0-9a-f]{40}', revision) or execute(['git', '-C', source, 'rev-parse', 'HEAD']) != revision:
        raise ValueError('candidate does not match checkout')
    output.mkdir(parents=True, exist_ok=False)
    tree = output / 'source'
    try:
        checkout(source, revision, tree)
        artifacts = compile_artifacts(source, tree, output, platform, job_budget(jobs), test_candidate=True)
        (output / 'prepared.json').write_text(json.dumps(dict(schema=1, revision=revision,
            platform=platform, contract=build_contract(), context=execution_context(), artifacts=artifacts), indent=2))
    finally:
        cleanup(source, tree)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--platform', choices=['android', 'macos', 'windows'], required=True)
    parser.add_argument('--baseline')
    parser.add_argument('--prepare-candidate', action='store_true')
    parser.add_argument('--candidate-build', type=Path)
    parser.add_argument('--candidate', required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--source', type=Path, default=HERE.parents[1])
    parser.add_argument('--jobs', type=int)
    args = parser.parse_args()
    source, output = args.source.resolve(), args.output.resolve()
    if args.prepare_candidate:
        prepare(source, output, args.platform, args.candidate, args.jobs)
        return 0
    if not args.baseline:
        parser.error('--baseline is required for comparison')
    output.mkdir(parents=True, exist_ok=False)
    report = dict(schema=1, platform=args.platform, baseline=args.baseline, candidate=args.candidate,
                  threshold_bytes=THRESHOLD, status='error', artifacts=[])
    trees = []
    try:
        if not all(re.fullmatch('[0-9a-f]{40}', sha) for sha in (args.baseline, args.candidate)):
            raise ValueError('full revision SHAs are required')
        if execute(['git', '-C', source, 'rev-parse', 'HEAD']) != args.candidate:
            raise ValueError('candidate does not match checkout')
        if execute(['git', '-C', source, 'diff', 'HEAD', '--', 'src', 'public', 'platform', 'config.gni', 'BUILD.gn']):
            raise ValueError('candidate engine has uncommitted changes')
        revisions = [('baseline', args.baseline), ('candidate', args.candidate)]
        candidate = (prepared_artifacts(args.candidate_build.resolve(), args.platform, args.candidate)
                     if args.candidate_build else None)
        builds = revisions[:1] if candidate is not None else revisions
        for version, revision in builds:
            tree = output / (version + '-source')
            trees.append(tree)
            checkout(source, revision, tree)

        def compile_revision(item, jobs):
            version, _ = item
            tree, build = output / (version + '-source'), output / (version + '-build')
            return compile_artifacts(source, tree, build, args.platform, jobs)

        if candidate is None:
            baseline, candidate = build_pair(compile_revision, revisions, args.jobs)
        else:
            baseline = compile_revision(revisions[0], job_budget(args.jobs))
            report['candidate_reused'] = True
        report['artifacts'] = compare(baseline, candidate)
        report['status'] = 'warning' if any(row['warning'] for row in report['artifacts']) else 'ok'
        for row in report['artifacts']:
            if row['warning']:
                print('::warning::{} package size: {} grew by {} bytes (>10 KiB)'.format(
                    args.platform, row['artifact'], row['delta']))
        return 0
    except Exception as error:
        report['error'] = str(error)
        print('::warning::Package size comparison unavailable; see size report and build logs.')
        raise
    finally:
        (output / 'report.json').write_text(json.dumps(report, indent=2))
        (output / 'summary.md').write_text(markdown(report))
        for tree in trees:
            cleanup(source, tree)


if __name__ == '__main__':
    raise SystemExit(main())
