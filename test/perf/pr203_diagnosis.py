"""Temporary PR 203 experiment. Runs only on the diagnostic branch."""
import json
import struct
import subprocess
import sys
import uuid
from pathlib import Path

from gate import benchmark_digest
from pr203_resident import collect
from paired_build import build_pair
from platform_build import HERE, artifacts, build, checkout, cleanup, execute, write_metadata


BASE = '539aa07ee611613897ef9d8e3e35aab424e5f714'
HEAD = '052d26f68c46f297cbace2ab9e568f701ef7f77b'
REVISIONS = {'baseline': BASE, 'candidate': HEAD}
ARGS = dict(is_debug=False, enable_lto=True, dynamic_load_harfbuzz=False,
            target_os='ios', target_cpu='arm64', use_xcode=True, use_flutter_cxx=True,
            use_ios_simulator=True, ios_deployment_target='13.0')


def section_hash(binary):
    import hashlib
    data = binary.read_bytes()
    offset = 32
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        command, size = struct.unpack_from('<II', data, offset)
        if command == 25:
            for i in range(struct.unpack_from('<I', data, offset + 64)[0]):
                section, _, _, length, start = struct.unpack_from(
                    '<16s16sQQI', data, offset + 72 + i * 80)
                if section.rstrip(b'\0') == b'__text':
                    return hashlib.sha256(data[start:start + length]).hexdigest()
        offset += size
    raise ValueError('missing Mach-O text section')


def diagnose(args):
    from run_platform import ios_app, ios_simulator
    source = args.source.resolve()
    out = args.output.resolve()
    assert args.baseline == BASE
    results = out / 'results'
    results.mkdir(parents=True)
    summary = results / 'summary.md'
    def log(message):
        print(message, flush=True)
        with summary.open('a') as f:
            f.write(message + '\n\n')
    log('# PR 203 iOS performance diagnosis')
    log('Runner CPU: ' + execute(['sysctl', '-n', 'machdep.cpu.brand_string']))
    cases = json.loads((HERE / 'cases.json').read_text())['cases']
    device, owned = ios_simulator(None)
    assert owned
    trees = {}
    metadata = {}
    apps = {}
    hashes = {}
    namespace = 'com.lynx.textra.perf.r' + uuid.uuid4().hex[:8]
    try:
        subprocess.run(['xcrun', 'simctl', 'boot', device], check=True)
        subprocess.run(['xcrun', 'simctl', 'bootstatus', device, '-b'], check=True, timeout=300)
        for version, rev in REVISIONS.items():
            trees[version] = checkout(source, rev, out / (version + '-source'))
            metadata[version] = write_metadata(source, rev, ARGS, out / (version + '.metadata.json'))

        def stock(version, jobs):
            return build(source, trees[version], out / (version + '-build'), ARGS, jobs)
        compiled = build_pair(stock, list(REVISIONS), args.jobs)
        def install(name, binary, revision, meta):
            identifier = namespace + '.' + name
            app = out / (name + '.app')
            archive = ios_app(binary, meta, identifier, app)
            subprocess.run(['xcrun', 'simctl', 'install', device, str(app)], check=True)
            apps[name] = dict(revision=revision, protocol='jsonl', artifacts=artifacts([archive, meta]),
                              command=[sys.executable, str(HERE/'app_adapter.py'), '--platform', 'ios',
                                       '--device', device, '--package', identifier])
            hashes[name] = section_hash(app/'perf_host')
            log(f'{name} native code SHA-256: {hashes[name]}')

        for v, exe in zip(REVISIONS, compiled):
            install(v, exe, REVISIONS[v], metadata[v])
        install('control', compiled[0], BASE, metadata['baseline'])
        assert hashes['control'] == hashes['baseline']
        def instrument(v, jobs):
            tree = trees[v]
            subprocess.run(['git', '-C', str(tree), 'apply', str(HERE/'pr203-phases.patch')], check=True)
            subprocess.run([str(source/'buildtools/ninja/ninja'), '-C', str(out/(v+'-build')),
                            '-j', str(jobs), 'perf_host'], check=True)
            return out/(v+'-build')/'perf_host'
        instrumented = build_pair(instrument, list(REVISIONS), args.jobs)
        for v, exe in zip(REVISIONS, instrumented):
            m = json.loads(metadata[v].read_text())
            m['benchmark'] = benchmark_digest(trees[v]/'test/perf')
            meta = out/(v+'-phases.metadata.json')
            meta.write_text(json.dumps(m))
            install(v+'-phases', exe, REVISIONS[v], meta)
        collect(device, apps, cases, results, log)
    finally:
        subprocess.run(['xcrun','simctl','delete',device], check=False)
        for tree in trees.values():
            cleanup(source,tree)
    return 0
