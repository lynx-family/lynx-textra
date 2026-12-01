"""Temporary PR 203 experiment. Runs only on the diagnostic branch."""
import json
import struct
import subprocess
import sys
import uuid
from pathlib import Path

from gate import run_rounds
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
        conditions = ['original-ab', 'original-aa', 'settled-ab', 'long-ab']
        experiments = []
        for name in conditions:
            def config_for(app):
                entry = dict(apps[app])
                entry['command'] = [*entry['command'], '--record-delivery']
                if name == 'settled-ab':
                    entry['command'] = [*entry['command'], '--after-launch']
                return entry
            aa = name == 'original-aa'
            config = dict(schema=1, platform='ios', backend='ios', fonts=[], timeout=60,
                          benchmark_sha256=json.loads(metadata['baseline'].read_text())['benchmark'],
                          aa_control=aa, baseline=config_for('baseline'),
                          candidate=config_for('control' if aa else 'candidate'))
            if name == 'long-ab':
                config['iterations'] = 1200
            experiments.append(run_rounds(config, cases, results/name))
        # Each condition gets all 33 cases in gate order on every original round.
        # Each occupies each position twice, with its immediate predecessors balanced.
        orders = [(0,1,3,2), (1,2,0,3), (2,3,1,0), (3,0,2,1)]
        for trial in range(8):
            for index in orders[trial % 4]:
                print(f"Round {trial+1}, {conditions[index]}", flush=True)
                result = next(experiments[index])
                assert result is None
        for name, experiment in zip(conditions, experiments):
            report = next(experiment)
            log('## ' + name + '\n\n' + (results/name/'summary.md').read_text())
            if report['issues'] or any(r['status'] not in ('pass','regression') for r in report['cases']):
                raise RuntimeError(f'{name}: invalid data or inconsistent output')
    finally:
        subprocess.run(['xcrun','simctl','delete',device], check=False)
        for tree in trees.values():
            cleanup(source,tree)
    return 0
