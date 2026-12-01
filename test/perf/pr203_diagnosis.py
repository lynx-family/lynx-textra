"""Temporary PR 203 experiment. Runs only on the diagnostic branch."""
import json
import statistics
import struct
import subprocess
import sys
import time
import uuid
from pathlib import Path

from gate import benchmark_digest, run
from paired_build import build_pair
from platform_build import HERE, artifacts, build, checkout, cleanup, execute, write_metadata


BASE = '539aa07ee611613897ef9d8e3e35aab424e5f714'
HEAD = '052d26f68c46f297cbace2ab9e568f701ef7f77b'
REVISIONS = {'baseline': BASE, 'candidate': HEAD}
CASES = {'Han', 'Cyrillic', 'Latin-accented', 'ascii-short', 'Latin-Arabic-RTL'}
PHASES = ['attributes', 'utf16', 'attributed_string', 'ct_line', 'glyph_runs',
          'append_result', 'release_coretext']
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


def sample_stock(device, app, case, output):
    """Sample only the benchmark app, during a long, untimed-by-the-gate request."""
    package = app['command'][-1]
    container = Path(execute(['xcrun', 'simctl', 'get_app_container', device, package, 'data']))
    docs = container / 'Documents'
    docs.mkdir(exist_ok=True)
    pid = execute(['xcrun', 'simctl', 'launch', device, package]).split()[-1]
    try:
        time.sleep(0.7)
        token = uuid.uuid4().hex
        request = dict(schema=1, request_id=token, revision=app['revision'], backend='ios',
                       case=case, codepoints=list(map(ord, case['text'])), cache_disabled=True,
                       fonts=[], warmup=20, batches=6, iterations=100000)
        tmp = docs / 'profile-request.tmp'
        tmp.write_text(json.dumps(request))
        tmp.replace(docs / 'request.json')
        time.sleep(0.5)
        profile = subprocess.run(['sample', str(int(pid)), '4', '1', '-file', str(output)],
                                 capture_output=True, text=True, timeout=30)
        print('sample', case['id'], app['revision'][:7], profile.returncode,
              profile.stderr[-240:], flush=True)
        end = time.monotonic() + 100
        while time.monotonic() < end:
            response = docs / 'response.json'
            if response.is_file():
                result = json.loads(response.read_text())
                if result.get('request_id') == token:
                    output.with_suffix('.json').write_text(json.dumps(result))
                    return
            time.sleep(0.15)
        raise RuntimeError('profile request did not finish')
    finally:
        subprocess.run(['xcrun', 'simctl', 'terminate', device, package], capture_output=True)


def phase_report(raw, labels, cases):
    lines = []
    for case in cases:
        entries = {(r['round'], r['version']): r['response']['batches'] for r in raw
                   if r['case'] == case['id']}
        for k in ['shape', *PHASES, 'remaining_shape', 'cleanup']:
            def value(b):
                if b['default_font_calls'] != 100:
                    raise ValueError('default font pool was not used once per iteration')
                if k == 'remaining_shape':
                    return b['shape'] - sum(b[p] for p in PHASES)
                return b[k]
            a, b = [[statistics.median(value(batch) for batch in entries[i, v])
                     for i in range(8)] for v in labels]
            delta = [y - x for x, y in zip(a,b)]
            lines.append(f"| {case['id']} | {k} | {statistics.median(a):.3f} | "
                         f"{statistics.median(b):.3f} | {statistics.median(delta):+.3f} | "
                         f"{sum(d > 0 for d in delta)}/8 |")
    return '\n'.join(lines)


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
    cases = [c for c in json.loads((HERE / 'cases.json').read_text())['cases'] if c['id'] in CASES]
    device, owned = ios_simulator(None)
    assert owned
    trees = {}
    metadata = {}
    apps = {}
    hashes = {}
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
            identifier = 'com.lynx.textra.perf.pr203.' + name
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
        def compare(label, a, b):
            config = dict(schema=1,platform='ios',backend='ios',fonts=[],timeout=60,
                          benchmark_sha256=json.loads(Path(apps[a]['artifacts'][1]['path']).read_text())['benchmark'],
                          aa_control=apps[a]['revision']==apps[b]['revision'],
                          baseline=apps[a],candidate=apps[b])
            dest = results / label
            report = run(config, cases, dest)
            log('## ' + label + '\n\n' + (dest/'summary.md').read_text())
            if report['issues'] or any(row['status'] not in ('pass','regression') for row in report['cases']):
                raise RuntimeError(f'{label}: invalid data or changed output')
            return json.loads((dest/'raw.json').read_text())
        compare('stock-ab', 'baseline', 'candidate')
        compare('stock-aa', 'baseline', 'control')
        # Repeat with both labels and foreground order reversed.
        compare('stock-ba', 'candidate', 'baseline')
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
        raw = compare('timed-ab','baseline-phases','candidate-phases')
        log('## Paired phase deltas in microseconds\n\n'
            '| Case | Phase | Base | PR | Paired PR − base | Slower |\n'
            '|---|---|---:|---:|---:|---:|\n' +
            phase_report(raw, ['baseline','candidate'], cases))
        for i, case in enumerate(c for c in cases if c['id'] in ('Han','Cyrillic')):
            for v in (list(REVISIONS) if i==0 else list(reversed(REVISIONS))):
                sample_stock(device, apps[v], case, results / f"{v}-{case['id']}.sample")
    finally:
        subprocess.run(['xcrun','simctl','delete',device], check=False)
        for tree in trees.values():
            cleanup(source,tree)
    return 0
