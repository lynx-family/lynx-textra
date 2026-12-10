#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Shared owned-checkout/GN build support for the platform benchmark hosts."""
import hashlib
import json
import os
import shutil
import shlex
import subprocess
from pathlib import Path

from gate import benchmark_digest, digest
from paired_build import verify_shared_dependencies

HERE = Path(__file__).resolve().parent
SHARED = ('build', 'buildtools', 'third_party', 'tools_shared')


def execute(args, **kwargs):
    return subprocess.check_output([str(x) for x in args], text=True, **kwargs).strip()


def checkout(source, revision, destination):
    subprocess.run(['git', '-C', str(source), 'worktree', 'add', '--detach',
                    str(destination), revision], env={**os.environ, 'GIT_LFS_SKIP_SMUDGE': '1'}, check=True)
    verify_shared_dependencies(destination, source)
    for name in SHARED:
        link, target = destination/name, source/name
        if link.exists():
            raise ValueError('dependency directory is tracked: ' + name)
        if os.name == 'nt':
            subprocess.run(['cmd', '/c', 'mklink', '/J', str(link), str(target)], check=True)
        else:
            link.symlink_to(target, target_is_directory=True)
    return destination


def cleanup(source, tree):
    if os.name == 'nt':
        for name in SHARED:
            link = tree/name
            if link.exists():
                os.rmdir(link)  # Remove the owned junction, not its target.
    subprocess.run(['git', '-C', str(source), 'worktree', 'remove', '--force', str(tree)], check=False)


def overlay(tree):
    destination = tree/'test/perf'
    if destination.resolve() != HERE:
        destination.mkdir(parents=True, exist_ok=True)
        for name in ['BUILD.gn', 'shaping_benchmark.cc', 'shaping_benchmark.h', 'rendering_benchmark.cc', 'rendering_benchmark.h']:
            shutil.copy2(HERE/name, destination/name)
        shutil.copytree(HERE/'hosts', destination/'hosts', dirs_exist_ok=True)


def deduplicate_android_icu(text):
    # Historical GN targets compile the identical dynamic ICU wrapper into
    # both JavaShaper and SkShaper. Keep Java's object when linking the combined
    # benchmark host; do not alter engine sources or permit arbitrary duplicates.
    java = 'obj/src/textlayout/utils/javashaper.icu_wrapper.o'
    skshaper = 'obj/src/textlayout/utils/skshaper.icu_wrapper.o'
    return text.replace(skshaper, '') if java in text and skshaper in text else text


def build(source, tree, output, arguments, jobs):
    overlay(tree)
    root_build = tree/'BUILD.gn'
    root_build.write_text(root_build.read_text() +
        '\ngroup("textra_performance") { deps = [ "//test/perf:perf_host" ] }\n')
    suffix = '.exe' if os.name == 'nt' else ''
    gn = source/('buildtools/gn/gn' + suffix)
    ninja = source/('buildtools/ninja/ninja' + suffix)
    flags = ' '.join(k+'='+json.dumps(v) for k,v in arguments.items())
    subprocess.run([str(gn), 'gen', str(output), '--root='+str(tree), '--args='+flags], check=True)
    # Probe the target compiler: older Android NDKs do not know the newer
    # HarfBuzz memory-call diagnostic. This generated-build-only compatibility
    # adjustment is identical for both revisions and never changes codegen.
    commands = execute([ninja, '-C', output, '-t', 'commands', 'perf_host']).splitlines()
    compiler = shlex.split(next(line for line in commands if ' -c ' in line))[0]
    memory_flag = '-Wno-error=nontrivial-memcall'
    probe = subprocess.run([compiler, '-Werror', memory_flag, '-fsyntax-only', '-x', 'c++', '-'],
                           input='', text=True, capture_output=True, cwd=output)
    # Keep historical integer-narrowing diagnostics without turning the timing
    # job into another warnings gate. Apply identically to both owned builds.
    for path in (output/'obj').rglob('*.ninja'):
        text = path.read_text()
        if probe.returncode:
            text = text.replace(memory_flag, '')
        text = '\n'.join(line+' -Wno-error=shorten-64-to-32'
                         if line.startswith('cflags_cc = ') else line
                         for line in text.split('\n'))
        path.write_text(text)
    combined_icu = False
    target = output/'obj/test/perf/perf_host.ninja'
    if arguments.get('target_os') == 'android':
        original = target.read_text()
        normalized = deduplicate_android_icu(original)
        combined_icu = normalized != original
        target.write_text(normalized)
    invocation = [str(ninja), '-C', str(output), '-j', str(jobs), 'perf_host']
    subprocess.run(invocation, check=True)
    (output/'perf-build.json').write_text(json.dumps(dict(source=str(tree), args=arguments,
        harness=benchmark_digest(HERE), command=invocation,
        removed_unsupported_warning=memory_flag if probe.returncode else None,
        deduplicated_android_icu=combined_icu), indent=2))
    return output/('perf_host.exe' if os.name == 'nt' else 'perf_host')


def write_metadata(source, revision, arguments, destination, extra=None, fonts=()):
    dependencies = dict(deps=digest(source/'DEPS'), args=arguments,
                        builder=digest(HERE/'platform_build.py'), extra=extra or {})
    for name in ['build', 'third_party/harfbuzz', 'third_party/libcxx', 'third_party/rapidjson']:
        dependencies[name] = execute(['git', '-C', source/name, 'rev-parse', 'HEAD'])
    data = dict(revision=revision, benchmark=benchmark_digest(HERE),
        dependencies=hashlib.sha256(json.dumps(dependencies, sort_keys=True).encode()).hexdigest(),
        fonts=hashlib.sha256(json.dumps([digest(f) for f in fonts]).encode()).hexdigest())
    destination.write_text(json.dumps(data, indent=2))
    return destination


def artifacts(paths):
    return [dict(path=str(Path(f).resolve()), sha256=digest(f)) for f in paths]
