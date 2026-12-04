"""Run the complete original corpus with controlled iOS request delivery."""
import json
import statistics
import subprocess
import time
import uuid
from pathlib import Path

from app_adapter import call
from gate import classify, validate_response
from paired_build import build_pair
from platform_build import HERE, build, checkout, cleanup, execute, write_metadata
from pr210_diagnosis import BASE, PR, invoke, text_hash
from run_platform import ios_app, ios_simulator

ARMS = ['standard', 'after-launch', 'same-main', 'resident']
EXPECTED = {'base': '49200b848f75616c149e4a002ea36a4f9c1bed90bba810b0d97a41f87021a786',
            'pr': '143703dda85d8b5e3224e21a54de963ce58c40b0a8ffbd461532847d91cfba8c'}


def switching(device, bundle, request, after):
    directory=Path(call(['xcrun','simctl','get_app_container',device,bundle,'data'],text=True).strip())/'Documents'
    directory.mkdir(exist_ok=True)
    reply=directory/'response.json'
    reply.unlink(missing_ok=True)
    tmp=directory/('request-'+uuid.uuid4().hex+'.tmp')
    tmp.write_text(json.dumps(request))
    if not after:
        tmp.replace(directory/'request.json')
    call(['xcrun','simctl','launch',device,bundle],text=True,timeout=30)
    returned=time.time_ns()
    ready=reply.is_file()
    if after:
        tmp.replace(directory/'request.json')
    until=time.monotonic()+60
    while time.monotonic()<until:
        if reply.is_file():
            r=validate_response(json.loads(reply.read_text()),request)
            return r,dict(ready_at_launch_return=ready,reply_minus_return_ms=(reply.stat().st_mtime_ns-returned)/1e6)
        time.sleep(.01)
    raise TimeoutError(request['case']['id'])


def diagnose(args):
    source,out=args.source.resolve(),args.output.resolve()
    result=out/'results'
    result.mkdir(parents=True)
    assert args.baseline==BASE
    trees={}
    device,owned=ios_simulator(None)
    assert owned
    sim=lambda *argv:execute(['xcrun','simctl',*argv])
    lines=[]
    def log(msg):
        lines.append(msg)
        (result/'summary.md').write_text('\n'.join(lines)+'\n')
        print(msg,flush=True)
    try:
        sim('boot',device)
        sim('bootstatus',device,'-b')
        devices=json.loads(sim('list','devices','--json'))['devices']
        runtime=next(k for k,ds in devices.items() if any(d['udid']==device for d in ds))
        log('Runtime '+runtime+' on '+execute(['sysctl','-n','machdep.cpu.brand_string']))
        flags=dict(is_debug=False,enable_lto=True,dynamic_load_harfbuzz=False,target_os='ios',target_cpu='arm64',
                   use_xcode=True,use_flutter_cxx=True,use_ios_simulator=True,ios_deployment_target='13.0')
        revisions={'base':BASE,'pr':PR}
        for name,rev in revisions.items():
            trees[name]=checkout(source,rev,out/(name+'-source'))
        def compile_one(name,jobs):
            return build(source,trees[name],out/(name+'-build'),flags,jobs)
        binaries=dict(zip(revisions,build_pair(compile_one,list(revisions))))
        for name,exe in binaries.items():
            assert text_hash(exe)==EXPECTED[name]
        log('Stock baseline and PR instruction sections match the original CI binaries.')
        meta={n:write_metadata(source,rev,flags,out/(n+'.metadata.json')) for n,rev in revisions.items()}
        records={a:[] for a in ARMS}
        events=[]
        glyphs={}
        cases=json.loads((HERE/'cases.json').read_text())['cases']
        assert len(cases)==33
        namespace='com.lynx.textra.perf.r'+uuid.uuid4().hex[:8]
        for a in ARMS:(result/a).mkdir()
        for t in range(8):
            if t==0:
                apps={}
                for i,n in enumerate(['base','pr','copy']):
                    engine='base' if n=='copy' else n
                    slot=i
                    bundle=namespace+'.slot'+str(slot)
                    app=out/(n+str(t)+'.app')
                    ios_app(binaries[engine],meta[engine],bundle,app)
                    sim('install',device,app)
                    installed=Path(sim('get_app_container',device,bundle,'app'))
                    assert text_hash(installed/'perf_host')==EXPECTED[engine]
                    assert json.loads((installed/'metadata.json').read_text())==json.loads(meta[engine].read_text())
                    directory=Path(sim('get_app_container',device,bundle,'data'))/'Documents'
                    directory.mkdir(exist_ok=True)
                    apps[n]=(bundle,directory,json.loads(meta[engine].read_text()))
            ordered=cases[t:]+cases[:t]
            for offset in [0,1,3,2]:
                arm=ARMS[(offset+t)%4]
                hosts=['base', 'copy' if arm=='same-main' else 'pr']
                pair=hosts if t%2==0 else hosts[::-1]
                folder=result/arm
                def save(n,c,r):
                    assert not r['output']['missing'] and r['output']==glyphs.setdefault(c['id'],r['output'])
                    r['identity']['device']='ios-simulator:'+device
                    r['identity']['os']=runtime
                    records[arm].append(dict(round=t,version='baseline' if n=='base' else 'candidate',case=c['id'],response=r))
                    (folder/'raw.json').write_text(json.dumps(records[arm],indent=2))
                    (folder/'issues.json').write_text('[]')
                if arm=='resident':
                    for n in pair:
                        bundle,directory,md=apps[n]
                        sim('launch',device,bundle)
                        invoke(directory,ordered[0],md,10)
                        for c in ordered:
                            save(n,c,invoke(directory,c,md))
                        sim('terminate',device,bundle)
                else:
                    for c in ordered:
                        for n in pair:
                            bundle,_,md=apps[n]
                            req=dict(schema=1,request_id=uuid.uuid4().hex,case=c,codepoints=list(map(ord,c['text'])),
                                     backend='ios',warmup=20,batches=6,iterations=100,cache_disabled=True,
                                     fonts=[],revision=md['revision'],benchmark=md['benchmark'])
                            r,event=switching(device,bundle,req,arm=='after-launch')
                            events.append(dict(round=t,arm=arm,engine=n,case=c['id'],bundle=bundle,**event))
                            save(n,c,r)
                    for n in hosts: sim('terminate',device,apps[n][0])
                (result/'delivery.json').write_text(json.dumps(events))
                log(f'{arm} round {t+1}/8 complete')
        for a,rs in records.items():
            data={(r['case'],r['round'],r['version']):r['response']['batches'] for r in rs}
            summary={}
            for case in cases:
                key=case['id']
                x,y=[[statistics.median(b['total'] for b in data[key,i,v]) for i in range(8)]
                     for v in ('baseline','candidate')]
                summary[key]=classify(x,y,{})
            (result/a/'totals.json').write_text(json.dumps(summary,indent=2))
            log(a+' regressions '+str([k for k,r in summary.items() if r['regression']]))
            log(a+' Greek '+json.dumps(summary['Greek']))
        return 0
    finally:
        subprocess.run(['xcrun','simctl','delete',device],check=False)
        for tree in trees.values():cleanup(source,tree)
