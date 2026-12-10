#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Build two pinned engines with one benchmark and run a paired macOS gate."""
import argparse
import hashlib
import json
import os
import platform
import re
import subprocess
import sys
from pathlib import Path

from gate import benchmark_digest, digest, run
from report import COVERAGE
from paired_build import build_pair, verify_shared_dependencies
from fetch_fonts import require_font
from bundle import export

HERE = Path(__file__).resolve().parent
GN_ARGS = 'is_debug=false use_xcode=true use_flutter_cxx=false dynamic_load_harfbuzz=false'


def command(args, **kwargs):
    return subprocess.check_output([str(x) for x in args], text=True, **kwargs).strip()


def prepare(source, baseline, output):
    if not re.fullmatch('[0-9a-f]{40}', baseline):
        raise ValueError('baseline must be a full commit SHA')
    before = output / 'baseline-source'
    subprocess.run(['git', '-C', str(source), 'worktree', 'add', '--detach', str(before), baseline],
                   env={**os.environ, 'GIT_LFS_SKIP_SMUDGE': '1'}, check=True)
    # Both engines intentionally use the same fetched dependencies/toolchain.
    # Renderer SDK is shared explicitly; all core/toolchain inputs must match.
    verify_shared_dependencies(before, source)
    for directory in ('build', 'buildtools', 'third_party', 'tools_shared'):
        if (before / directory).exists():
            raise ValueError('dependency path is tracked: ' + directory)
        (before / directory).symlink_to(source / directory, target_is_directory=True)
    return before


def metadata(source, revision, gn_args, skity, harfbuzz, fonts, destination):
    dependencies = {'gn_args': gn_args, 'builder': digest(HERE / 'build_macos.py'), 'deps': digest(source / 'DEPS'),
                    'compiler': command(['xcrun', 'clang++', '--version']),
                    'sdk': command(['xcrun', '--sdk', 'macosx', '--show-sdk-version'])}
    for directory in ('harfbuzz', 'libcxx', 'libcxxabi', 'rapidjson'):
        dependencies[directory] = command(['git', '-C', source / 'third_party' / directory,
                                           'rev-parse', 'HEAD'])
    if harfbuzz:
        dependencies['harfbuzz_library'] = digest(harfbuzz)
    if skity:
        dependencies['skity_library'] = digest(skity)
    identity = hashlib.sha256(json.dumps(dependencies, sort_keys=True).encode()).hexdigest()
    data = dict(revision=revision, dependencies=identity,
                benchmark=benchmark_digest(HERE))
    data['fonts'] = hashlib.sha256(json.dumps([digest(f) for f in fonts]).encode()).hexdigest()
    destination.write_text(json.dumps(data, indent=2))
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=HERE.parents[1])
    parser.add_argument('--baseline', required=True)
    parser.add_argument('--candidate', required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--backend', choices=['macos', 'skity', 'both'], default='macos')
    parser.add_argument('--rendering', action='store_true', help='also compare CPU layout/draw, including native cache-on')
    parser.add_argument('--build-only', action='store_true', help='export one relocatable engine pair without sampling')
    parser.add_argument('--jobs', type=int, help='total Ninja job budget shared by both revisions')
    parser.add_argument('--skity-framework', type=Path,
                        help='directory containing the released skity.framework')
    parser.add_argument('--harfbuzz-library', type=Path,
                        help='optional pinned dynamic HarfBuzz; default builds bundled HarfBuzz')
    parser.add_argument('--fonts', type=Path, help='JSON array of fixed font file paths for Skity')
    args = parser.parse_args()
    source, output = args.source.resolve(), args.output.resolve()
    skity = (args.skity_framework.resolve() / 'skity.framework/Versions/A/skity'
             if args.skity_framework else None)
    if skity and not skity.is_file():
        parser.error('Skity release framework binary unavailable')
    if command(['git', '-C', source, 'rev-parse', 'HEAD']) != args.candidate:
        parser.error('checkout does not match candidate SHA')
    if command(['git', '-C', source, 'diff', 'HEAD', '--', 'src', 'public', 'platform',
                'BUILD.gn', 'config.gni']):
        parser.error('candidate engine has uncommitted changes')
    if (args.backend in ('skity', 'both') or args.rendering) and (not skity or not args.fonts):
        parser.error('Skity requires a release framework and a fixed font manifest')
    # The same source tree supplies headers to the external benchmark only via
    # each engine's own compile command. No candidate engine headers leak into
    # the baseline build.
    output.mkdir(parents=True, exist_ok=False)
    before = output / 'baseline-source'
    gn_args = GN_ARGS
    runtime = []
    if args.harfbuzz_library:
        library = args.harfbuzz_library.resolve()
        if not library.is_file():
            parser.error('dynamic HarfBuzz library missing')
        runtime_dir = output / 'runtime'
        runtime_dir.mkdir()
        (runtime_dir / 'libharfbuzz.so').symlink_to(library)
        runtime = ['/usr/bin/env', 'DYLD_LIBRARY_PATH=' + str(runtime_dir)]
        gn_args = gn_args.replace('dynamic_load_harfbuzz=false', 'dynamic_load_harfbuzz=true')
    config = dict(iterations=1000, confirmation_rounds=16, schema=1, platform='macos', backend=args.backend,
                  benchmark_sha256=benchmark_digest(HERE),
                  fonts=json.loads(args.fonts.read_text()) if args.fonts else [])
    config['fonts'] = [str((source / f).resolve()) for f in config['fonts']]
    for font in config['fonts']:
        if not Path(font).is_file():
            parser.error('fixed font unavailable: ' + font)
        require_font(font)
    config['architecture'] = platform.machine()
    try:
        prepare(source, args.baseline, output)
        revisions = [('baseline', before, args.baseline), ('candidate', source, args.candidate)]
        def compile_revision(item, jobs):
            version,tree,_ = item
            build = output / (version + '-build')
            subprocess.run([str(source / 'buildtools/gn/gn'), 'gen', str(build),
                            '--root=' + str(tree), '--args=' + gn_args], check=True)
            executable = output / version
            build_command = [sys.executable, str(HERE / 'build_macos.py'), '--source', str(tree),
                             '--build', str(build), '--output', str(executable), '--jobs', str(jobs)]
            if args.skity_framework:
                build_command += ['--skity-framework', str(args.skity_framework.resolve())]
            subprocess.run(build_command, check=True)
            return executable
        compiled = build_pair(compile_revision, revisions, args.jobs)
        for (version,tree,revision),executable in zip(revisions,compiled):
            meta = output / (version + '.metadata.json')
            metadata(source, revision, gn_args, skity, args.harfbuzz_library, config['fonts'], meta)
            artifacts = [dict(path=str(path), sha256=digest(path))
                         for path in [executable, meta] +
                         ([skity.resolve()] if skity else []) +
                         ([args.harfbuzz_library.resolve()] if args.harfbuzz_library else []) +
                         [Path(f) for f in config['fonts']]]
            config[version] = dict(revision=revision, protocol='jsonl',
                                   command=runtime + [str(executable), str(meta), '--server'], artifacts=artifacts,
                                   executable=str(executable), metadata=str(meta))
        if args.build_only:
            if args.harfbuzz_library:
                parser.error('portable builds use bundled HarfBuzz')
            print(export(config, output/'portable'))
            return 0
        manifest = json.loads((HERE / 'cases.json').read_text())
        config['cases_sha256'] = digest(HERE / 'cases.json')
        passed = True
        # A Skity-enabled host also supports CoreText. Reuse the exact same
        # pair of executables; run backend comparisons serially after all builds.
        for backend in (('macos', 'skity') if args.backend == 'both' else (args.backend,)):
            selected = dict(config,backend=backend,
                            fonts=config['fonts'] if backend == 'skity' else [])
            suffix = '.' + backend if args.backend == 'both' else ''
            (output / ('config'+suffix+'.json')).write_text(json.dumps(selected, indent=2))
            directory = output/'results'/backend if args.backend == 'both' else output/'results'
            report = run(selected, manifest['cases'], directory)
            passed = report['passed'] and passed
        if args.rendering:
            for backend, disabled in COVERAGE['macos']:
                selected = dict(config, backend=backend, mode='render', cache_disabled=disabled,
                                iterations=100, fonts=config['fonts'] if backend == 'skity' else [])
                report = run(selected, manifest['cases'], output/'rendering'/backend/('off' if disabled else 'on'))
                passed = report['passed'] and passed
        return 0 if passed else 1
    finally:
        # Leave binaries/reports as artifacts, remove only this owned checkout.
        subprocess.run(['git', '-C', str(source), 'worktree', 'remove', '--force', str(before)], check=False)


if __name__ == '__main__':
    raise SystemExit(main())
