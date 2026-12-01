"""Temporary PR 203 experiment. Runs only on the diagnostic branch."""
import json
import struct
import subprocess
import sys
import uuid
from pathlib import Path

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
            identifier = namespace + ('.baseline' if name == 'baseline' else '.comparison')
            app = out / (name + '.app')
            archive = ios_app(binary, meta, identifier, app)
            if name == 'baseline':
                subprocess.run(['xcrun','simctl','install',device,str(app)],check=True)
            apps[name] = dict(revision=revision, protocol='jsonl', artifacts=artifacts([archive, meta]),
                              command=[sys.executable, str(HERE/'app_adapter.py'), '--platform', 'ios',
                                       '--device', device, '--package', identifier])
            hashes[name] = section_hash(app/'perf_host')
            apps[name].update(path=str(app), text_hash=hashes[name])
            log(f'{name} native code SHA-256: {hashes[name]}')

        for v, exe in zip(REVISIONS, compiled):
            install(v, exe, REVISIONS[v], metadata[v])
        install('control', compiled[0], BASE, metadata['baseline'])
        assert hashes['control'] == hashes['baseline']
        tree = trees['candidate']
        core = Path('src/ports/shaper/coretext/shaper_core_text.mm')
        header = core.with_suffix('.h')
        original = (tree/core).read_text()
        guard = '#ifdef USE_UIKIT\n  if (UseDefaultFontPool(fd, text_size)) return nullptr;\n#endif'
        def once(text, old, new):
            if text.count(old) != 1:
                raise ValueError('unexpected source: '+old)
            return text.replace(old,new)
        def cold_padding(words):
            # This branch is bypassed by the default font descriptor in every case.
            return once(original, '  const ShapeStyle cache_key(fd, text_size);',
                        '  __asm__ volatile(".rept '+str(words)+'\\n nop\\n .endr");\n'
                        '  const ShapeStyle cache_key(fd, text_size);')
        isolated = once(original,guard,'')
        isolated = once(isolated,'CTFontRef ShaperCoreText::GetOrCreateSafeFont(',
                        '__attribute__((noinline)) CTFontRef ShaperCoreText::GetOrCreateSafeFont(')
        isolated = once(isolated,'  CTFontRef safe_font = GetOrCreateSafeFont(fd, text_size);',
                        guard.replace('return nullptr;', 'return attributes;')+
                        '\n  CTFontRef safe_font = GetOrCreateSafeFont(fd, text_size);')
        variants = {'pad16':cold_padding(16), 'pad48':cold_padding(48), 'isolated':isolated,
                    'reference':once(original,'  auto style = key.style_;','  const auto& style = key.style_;'),
                    'base-coretext':(trees['baseline']/core).read_text()}
        for name, source_text in variants.items():
            (tree/core).write_text(source_text)
            if name == 'base-coretext':
                (tree/header).write_bytes((trees['baseline']/header).read_bytes())
            subprocess.run([str(source/'buildtools/ninja/ninja'), '-C', str(out/'candidate-build'),
                            '-j', '2', 'perf_host'],check=True)
            install(name,out/'candidate-build'/'perf_host',HEAD,metadata['candidate'])
        collect(device, apps, cases, results, log)
    finally:
        subprocess.run(['xcrun','simctl','delete',device], check=False)
        for tree in trees.values():
            cleanup(source,tree)
    return 0
