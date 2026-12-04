"""Crossover within one simulator process, sharing the shaper and font caches."""
import json
import subprocess
import sys
import time
import uuid
from pathlib import Path
from statistics import median

from gate import benchmark_digest, classify, validate_response
from platform_build import HERE, build, checkout, cleanup, execute, write_metadata
from pr210_diagnosis import BASE, PR, CORE, BENCH, CASES, PHASES, variants, replace
from run_platform import ios_app, ios_simulator

MODES = ['main', 'pr', 'lookup', 'loop', 'both', 'main-copy']


def crossover_sources(base, pr, original):
    versions=variants(base, pr, original)
    core, bench=versions['pr-probe']
    tag='CFAttributedStringRef CreateStringWithDefaultFonts('
    start=core.index(tag)
    end=core.index('\n#endif',start)
    sig=core[start:core.index(' {',start)+2]
    declarations=base[base.index('bool UseDefaultFontPool('):base.index('size_t GetDefaultUIFontWeightIndex(')]
    bodies=[]
    for i,m in enumerate(MODES[:-1]):
        x=versions[m][0]
        begin=x.index(tag)
        fn=x[begin:x.index('\n#endif',begin)].strip()
        fn=replace(fn,tag,'__attribute__((noinline)) CFAttributedStringRef PR210String'+str(i)+'(')
        bodies.append(fn)
    dispatch=sig+'\n  switch (pr210_mode) {\n'+''.join(
        f'    case {i}: return PR210String{i}(text, encoded, attributes, fd, size);\n' for i in range(1,5)
    )+'    default: return PR210String0(text, encoded, attributes, fd, size);\n  }\n}\n'
    core=core[:start]+declarations+'\n'.join(bodies)+'\n'+dispatch+core[end:]
    core=replace(core,'uint64_t pr210_ticks[6] = {};','uint64_t pr210_ticks[6] = {}; unsigned pr210_mode = 0;')
    bench=replace(bench,'extern "C" uint64_t pr210_ticks[6];','extern "C" uint64_t pr210_ticks[6];\nextern "C" unsigned pr210_mode;')
    bench=replace(bench,'  auto first = shape();','  pr210_mode = request["slot"].GetUint();\n  auto first = shape();')
    anchor='  out.EndArray();\n  out.EndObject();\n  *response'
    extra='''  out.EndArray();
  out.Key("cross");
  out.StartArray();
  const int rotation = request["rotation"].GetInt();
  const int iters = request["iterations"].GetInt();
  const unsigned offsets[] = {0, 1, 5, 2, 4, 3};
  mach_timebase_info_data_t scale;
  mach_timebase_info(&scale);
  for (int block = 0; block < 6; ++block) {
    for (auto offset : offsets) {
      pr210_mode = (offset + block + rotation) % 6;
      for (int i = 0; i < 8; ++i) { auto warm = shape(); if (!warm) return 5; }
      std::fill_n(pr210_ticks, 6, uint64_t{0});
      const auto cpu0 = clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
      const auto t0 = Clock::now();
      for (int i = 0; i < iters; ++i) {
        auto result = shape();
        if (!result) return 5;
      }
      const auto t1 = Clock::now();
      const auto cpu1 = clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
      out.StartObject();
      out.Key("mode"); out.Uint(pr210_mode);
      out.Key("block"); out.Int(block);
      out.Key("wall"); out.Double(Micros(t0,t1)/iters);
      out.Key("cpu"); out.Double((cpu1-cpu0)/(1000.0*iters));
      out.Key("parts"); out.StartArray();
      for (int i = 0; i < 5; ++i)
        out.Double(double(pr210_ticks[i])*scale.numer/scale.denom/(1000.0*iters));
      out.EndArray(); out.EndObject();
    }
  }
  out.EndArray();
  out.EndObject();
  *response'''
    return core,replace(bench,anchor,extra)


def diagnose(args):
    source,out=args.source.resolve(),args.output.resolve()
    results=out/'results'
    results.mkdir(parents=True)
    assert args.baseline==BASE
    tree=checkout(source,PR,out/'tree')
    device,owned=ios_simulator(None)
    assert owned
    call=lambda *argv:execute(['xcrun','simctl',*argv])
    try:
        call('boot',device)
        call('bootstatus',device,'-b')
        flags=dict(is_debug=False,enable_lto=True,dynamic_load_harfbuzz=False,target_os='ios',target_cpu='arm64',
                   use_xcode=True,use_flutter_cxx=True,use_ios_simulator=True,ios_deployment_target='13.0')
        exe=build(source,tree,out/'native-build',flags,4)
        base=execute(['git','-C',source,'show',BASE+':'+str(CORE)])+'\n'
        core,bench=crossover_sources(base,(tree/CORE).read_text(),(tree/BENCH).read_text())
        (tree/CORE).write_text(core)
        (tree/BENCH).write_text(bench)
        subprocess.run([str(source/'buildtools/ninja/ninja'),'-C',str(out/'native-build'),'-j','4','perf_host'],check=True)
        meta=write_metadata(source,PR,flags,out/'cross.metadata.json')
        md=json.loads(meta.read_text())
        md['benchmark']=benchmark_digest(tree/'test/perf')
        meta.write_text(json.dumps(md))
        bundle='com.lynx.textra.perf.r'+uuid.uuid4().hex[:8]
        ios_app(exe,meta,bundle,out/'cross.app')
        call('install',device,out/'cross.app')
        docs=Path(call('get_app_container',device,bundle,'data'))/'Documents'
        docs.mkdir(exist_ok=True)
        cases={c['id']:c for c in json.loads((HERE/'cases.json').read_text())['cases']}
        rounds=24
        rs=[]
        sig={}
        for t in range(rounds):
            if t%6==0:
                if t:call('terminate',device,bundle)
                call('launch',device,bundle)
            for i in range(len(CASES)):
                c=cases[CASES[(t+i)%len(CASES)]]
                req=dict(schema=1,request_id=uuid.uuid4().hex,case=c,backend='ios',codepoints=list(map(ord,c['text'])),
                         warmup=20,batches=6,iterations=100,cache_disabled=True,fonts=[],revision=PR,
                         benchmark=md['benchmark'],slot=t%6,rotation=t%6)
                reply=docs/'response.json'
                reply.unlink(missing_ok=True)
                tmp=docs/'cross.tmp'
                tmp.write_text(json.dumps(req))
                tmp.replace(docs/'request.json')
                until=time.monotonic()+45
                while not reply.is_file():
                    if time.monotonic()>until:raise TimeoutError(c['id'])
                    time.sleep(.01)
                response=validate_response(json.loads(reply.read_text()),req)
                assert response['output']==sig.setdefault(c['id'],response['output']) and not response['output']['missing']
                assert len(response['cross'])==36
                rs.append(dict(round=t,case=c['id'],response=response))
            (results/'cross-raw.json').write_text(json.dumps(rs))
            print('Same-host round',t+1,'of',rounds,flush=True)
        lines=['# One-host randomized-block comparison',f'{rounds} paired rounds, shared engine state, 100 calls per block.']
        for c in CASES:
            for j,m in enumerate(MODES[1:],1):
                for metric in ['wall','cpu']+PHASES[:5]:
                    pair=[[],[]]
                    for rec in rs:
                        if rec['case']!=c:continue
                        for dest,n in zip(pair,[0,j]):
                            samples=[x for x in rec['response']['cross'] if x['mode']==n]
                            dest.append(median(x[metric] if metric in ('wall','cpu') else x['parts'][PHASES.index(metric)] for x in samples))
                    r=classify(*pair,{})
                    lines.append(f"{c} main vs {m} {metric} {r['paired_percent']:+.2f}% {r['paired_absolute_us']:+.4f} us {r['slower_pairs']}/{rounds}")
        (results/'summary.md').write_text('\n'.join(lines)+'\n')
        print('\n'.join(lines),flush=True)
        return 0
    finally:
        subprocess.run(['xcrun','simctl','delete',device],check=False)
        cleanup(source,tree)
