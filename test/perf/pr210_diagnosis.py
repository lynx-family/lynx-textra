"""One-run PR 210 experiment for the diagnostic branch only."""
import hashlib
import json
import shutil
import statistics
import struct
import subprocess
import sys
import time
import uuid
from pathlib import Path

from gate import benchmark_digest, classify, run, validate_response
from platform_build import HERE, artifacts, build, checkout, cleanup, execute, write_metadata
from run_platform import ios_app, ios_simulator

BASE = '58241d3ea8e115c908f26843f86704e41ec7ebc2'
PR = 'f3c0785ccb61f3280120e3181009246d1898faf0'
CORE = Path('src/ports/shaper/coretext/shaper_core_text.mm')
BENCH = Path('test/perf/shaping_benchmark.cc')
NAMES = ['main', 'pr', 'lookup', 'loop', 'both', 'main-copy', 'main-probe', 'pr-probe']
CASES = ['Greek', 'Latin-accented', 'Han-basic', 'Han-covered-primary', 'Cyrillic', 'ascii-short']
PHASES = ['attributes', 'encoding', 'attributed_string', 'ct_line', 'extract_release', 'lookup']
ROUNDS = 16


def replace(s, old, new):
    if s.count(old) != 1:
        raise ValueError('unexpected source location: ' + old)
    return s.replace(old, new)


def variants(base, pr, harness):
    lookup = '''  auto base_font = static_cast<CTFontRef>(
      CFDictionaryGetValue(attributes, kCTFontAttributeName));'''
    guarded = '''  auto base_font = HasExplicitFont(fd) ? static_cast<CTFontRef>(
      CFDictionaryGetValue(attributes, kCTFontAttributeName)) : nullptr;'''
    start = pr.index('    if (base_font && !selection.emoji')
    end = pr.index('    // CopyFont already', start)
    loop = replace(pr[:start]+pr[end:], 'base_font ? UnicodeScript::kLatin : context_script', 'context_script')
    versions = {'main': (base, harness), 'pr': (pr, harness),
                'lookup': (replace(pr, lookup, guarded), harness), 'loop': (loop, harness),
                'both': (replace(loop, lookup, guarded), harness)}
    probe_harness = replace(harness, '#include <chrono>', '''#include <chrono>
#include <mach/mach_time.h>
#include <time.h>
extern "C" uint64_t pr210_ticks[6];''')
    probe_harness = replace(probe_harness, '    double shaping = 0,', '''    mach_timebase_info_data_t scale;
    mach_timebase_info(&scale);
    std::fill_n(pr210_ticks, 6, uint64_t{0});
    const auto cpu_start = clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
    double shaping = 0,''')
    probe_harness = replace(probe_harness, '    out.Key("shape");', '''    const auto cpu_end = clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
    out.Key("cpu");
    out.Double((cpu_end - cpu_start) / (iterations * 1000.0));
    out.Key("parts");
    out.StartArray();
    for (const auto ticks : pr210_ticks)
      out.Double(double(ticks) * scale.numer / scale.denom / (iterations * 1000.0));
    out.EndArray();
    out.Key("shape");''')
    for name, code in [('main-probe', base), ('pr-probe', pr)]:
        code = replace(code, '#include <cmath>', '''#include <cmath>
#include <mach/mach_time.h>
extern "C" { uint64_t pr210_ticks[6] = {}; }''')
        # Match the two clock reads for the lookup even on main, which has no lookup here.
        marker = lookup if name == 'pr-probe' else '  if (!UseDefaultFontPool(fd, size)) {'
        if name == 'pr-probe':
            code = replace(code, marker, '  const auto q = mach_absolute_time();\n'+marker+
                           '\n  pr210_ticks[5] += mach_absolute_time() - q;')
        else:
            code = replace(code, marker, '  const auto q = mach_absolute_time();\n'
                            '  pr210_ticks[5] += mach_absolute_time() - q;\n'+marker)
        steps = ['  CFDictionaryRef attributes = GenerateAttributes(key);',
                 '  const EncodedShapeText encoded(key.text_, tmp_buf_, SHAPER_BUFF_SIZE);',
                 '  const auto* u16_char_map = encoded.Map();',
                 '  auto line = CTLineCreateWithAttributedString(cfa);',
                 '  CFArrayRef array_ref = CTLineGetGlyphRuns(line);']
        for i, marker in enumerate(steps):
            code = replace(code, marker, f'  const auto pr210_t{i} = mach_absolute_time();\n'+marker)
        end = '  CFRelease(line);\n}'
        code = replace(code, end, '  CFRelease(line);\n  const auto pr210_t5 = mach_absolute_time();\n'+
                       ''.join(f'  pr210_ticks[{i}] += pr210_t{i+1} - pr210_t{i};\n' for i in range(5))+'}')
        versions[name] = (code, probe_harness)
    return versions


def text_hash(path):
    data = path.read_bytes()
    off = 32
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        cmd, size = struct.unpack_from('<II', data, off)
        if cmd == 25:
            for n in range(struct.unpack_from('<I', data, off+64)[0]):
                name, seg, _, size_bytes, start = struct.unpack_from('<16s16sQQI',data,off+72+80*n)
                if name.rstrip(b'\0') == b'__text' and seg.rstrip(b'\0') == b'__TEXT':
                    return hashlib.sha256(data[start:start+size_bytes]).hexdigest()
        off += size
    raise ValueError('missing Mach-O code section')


def invoke(documents, case, metadata, iterations=100):
    request = dict(schema=1, request_id=uuid.uuid4().hex, case=case, backend='ios',
                   codepoints=list(map(ord,case['text'])), warmup=20, batches=6, iterations=iterations,
                   cache_disabled=True, fonts=[], revision=metadata['revision'], benchmark=metadata['benchmark'])
    response = documents/'response.json'
    response.unlink(missing_ok=True)
    tmp = documents/'request.tmp'
    tmp.write_text(json.dumps(request))
    tmp.replace(documents/'request.json')
    deadline = time.monotonic()+60
    while time.monotonic()<deadline:
        if response.is_file():
            return validate_response(json.loads(response.read_text()), request)
        time.sleep(0.01)
    raise TimeoutError(case['id'])


def diagnose(args):
    source, out = args.source.resolve(), args.output.resolve()
    results = out/'results'
    results.mkdir(parents=True)
    assert args.baseline==BASE
    assert execute(['git','-C',source,'diff','--name-only',BASE,PR])==str(CORE)
    tree = checkout(source, PR, out/'tree')
    device, owned = ios_simulator(None)
    assert owned
    call = lambda *argv: execute(['xcrun','simctl',*argv])
    summary = results/'summary.md'
    def log(msg):
        print(msg, flush=True)
        with summary.open('a') as f:
            print(msg, file=f)
    try:
        call('boot',device)
        call('bootstatus',device,'-b')
        runtimes = json.loads(call('list','devices','--json'))['devices']
        log('iOS runtime '+next(rt for rt,devs in runtimes.items() if any(d['udid']==device for d in devs)))
        log('CPU '+execute(['sysctl','-n','machdep.cpu.brand_string']))
        # The engine differs at CORE only. Use one incremental build directory and save every binary.
        args_gn = dict(is_debug=False, enable_lto=True, dynamic_load_harfbuzz=False, target_os='ios',
                       target_cpu='arm64', use_xcode=True, use_flutter_cxx=True, use_ios_simulator=True,
                       ios_deployment_target='13.0')
        stock_harness=(HERE/'shaping_benchmark.cc').read_text()
        base=execute(['git','-C',source,'show',BASE+':'+str(CORE)])+'\n'
        changes=variants(base,(tree/CORE).read_text(),stock_harness)
        exe=build(source,tree,out/'native-build',args_gn,4)
        binaries={}
        metadata={}
        for name,(engine,bench) in changes.items():
            (tree/CORE).write_text(engine)
            (tree/BENCH).write_text(bench)
            subprocess.run([str(source/'buildtools/ninja/ninja'),'-C',str(out/'native-build'),'-j','4','perf_host'],check=True)
            binaries[name]=out/(name+'-host')
            shutil.copy2(exe,binaries[name])
            rev=BASE if name.startswith('main') else PR
            meta=write_metadata(source,rev,args_gn,out/(name+'.metadata.json'))
            md=json.loads(meta.read_text())
            md['benchmark']=benchmark_digest(tree/'test/perf')
            meta.write_text(json.dumps(md))
            metadata[name]=md
        binaries['main-copy']=binaries['main']
        metadata['main-copy']=metadata['main']
        hashes={name:text_hash(path) for name,path in binaries.items()}
        (results/'hashes.json').write_text(json.dumps(hashes,indent=2))
        log('Machine code SHA-256 '+json.dumps(hashes))
        by_id={c['id']:c for c in json.loads((HERE/'cases.json').read_text())['cases']}
        cases=[by_id[key] for key in CASES]
        namespace='com.lynx.textra.perf.r'+uuid.uuid4().hex[:8]
        responses=[]
        outputs={}
        positions=[0,1,7,2,6,3,5,4]
        for t in range(ROUNDS):
            if t in (0,8):
                block=out/('block'+str(t))
                block.mkdir()
                slots={}
                for i,name in enumerate(NAMES):
                    slot=(i+(4 if t else 0))%8
                    bundle=namespace+'.slot'+str(slot)
                    app=block/(name+'.app')
                    meta=out/(('main' if name=='main-copy' else name)+'.metadata.json')
                    archive=ios_app(binaries[name],meta,bundle,app)
                    call('install',device,app)
                    installed=Path(call('get_app_container',device,bundle,'app'))
                    assert text_hash(installed/'perf_host')==hashes[name]
                    documents=Path(call('get_app_container',device,bundle,'data'))/'Documents'
                    documents.mkdir(exist_ok=True)
                    slots[name]=(bundle,documents,archive,meta)
            ordered_cases=cases[t%len(cases):]+cases[:t%len(cases)]
            for pos in positions:
                name=NAMES[(pos+t)%8]
                bundle,documents,_,_=slots[name]
                call('launch',device,bundle)
                try:
                    invoke(documents,ordered_cases[0],metadata[name],10)
                    for c in ordered_cases:
                        response=invoke(documents,c,metadata[name])
                        assert not response['output']['missing']
                        assert response['output']==outputs.setdefault(c['id'],response['output'])
                        responses.append(dict(round=t,variant=name,case=c['id'],response=response))
                finally:
                    call('terminate',device,bundle)
            (results/'resident-raw.json').write_text(json.dumps(responses))
            log(f'Resident round {t+1}/{ROUNDS} complete')
        # Repeat the normal CI request-before-launch protocol on this same simulator.
        for a,b in [('main','pr'),('main','main-copy')]:
            config=dict(schema=1,platform='ios',backend='ios',aa_control=a=='main' and b=='main-copy',
                        benchmark_sha256=metadata[a]['benchmark'],fonts=[],timeout=65)
            for role,n in [('baseline',a),('candidate',b)]:
                bundle,_,archive,meta=slots[n]
                config[role]=dict(revision=metadata[n]['revision'],protocol='jsonl',artifacts=artifacts([archive,meta]),
                                  command=[sys.executable,str(HERE/'app_adapter.py'),'--platform','ios',
                                           '--device',device,'--package',bundle])
            report=run(config,cases,results/('standard-'+b))
            assert not report['issues'] and all(r['output_equal'] and not r['missing'] for r in report['cases'])
            log('Standard '+b+' '+json.dumps([(r['case'],r['total']['paired_percent'],r['total']['slower_pairs']) for r in report['cases']]))
        data={(r['variant'],r['case'],r['round']):r['response']['batches'] for r in responses}
        def vec(name, case, metric):
            def value(b):
                return b['parts'][PHASES.index(metric)] if metric in PHASES else b[metric]
            return [statistics.median(value(b) for b in data[name,case,t]) for t in range(ROUNDS)]
        for a,b in [('main',n) for n in NAMES[1:6]]+[('pr',n) for n in ('lookup','loop','both')]+[('main-probe','pr-probe')]:
            for case in CASES:
                metrics=['total'] if not b.endswith('probe') else ['total','cpu']+PHASES
                for metric in metrics:
                    before,after=vec(a,case,metric),vec(b,case,metric)
                    if metric=='lookup':
                        log(f'{case} lookup us main {statistics.median(before):.4f} PR {statistics.median(after):.4f}')
                    else:
                        res=classify(before,after,{})
                        log(f"{a} -> {b} {case} {metric}: {res['paired_percent']:+.2f}% {res['paired_absolute_us']:+.3f} us {res['slower_pairs']}/{ROUNDS}")
        return 0
    finally:
        subprocess.run(['xcrun','simctl','delete',device],check=False)
        cleanup(source,tree)
