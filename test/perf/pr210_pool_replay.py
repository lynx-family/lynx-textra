"""Counterbalanced replay using the iOS executables already measured by the gate."""
import hashlib
import json
import os
from pathlib import Path
import plistlib
import random
import shutil
import struct
import subprocess as sp
import sys
import tempfile
import uuid
import zipfile

from app_adapter import ios
from run_platform import ios_simulator

out=Path(sys.argv[1]); out.mkdir(parents=True)
scratch=Path(tempfile.mkdtemp(dir=out.parent))
seed=int(sys.argv[2])
plan=random.Random(seed)
cases={x['id']:x for x in json.loads(Path('test/perf/cases.json').read_text())['cases']}
case_names=['Greek','Cyrillic','Han-basic','Han','Han-covered-primary','Latin-accented','Thai']
roles=['main','stock','pool','replica']
signed={}
def fetch(url, dest):
    token=os.environ['GH_TOKEN']
    sp.run(['/usr/bin/curl','--fail','--silent','--show-error','--location','--retry','3',
            '--header','@-','--output',dest,url],
            input=f'Authorization: Bearer {token}\n'.encode(),check=True)
def text_hash(path):
    b=path.read_bytes()
    off=32
    for _ in range(struct.unpack_from('<I',b,16)[0]):
        cmd,n=struct.unpack_from('<II',b,off)
        if cmd==25:
            for j in range(struct.unpack_from('<I',b,off+64)[0]):
                name,seg,_,length,start=struct.unpack_from('<16s16sQQI',b,off+72+80*j)
                if (name.rstrip(b'\0'),seg.rstrip(b'\0'))==(b'__text',b'__TEXT'):
                    return hashlib.sha256(b[start:start+length]).hexdigest()
        off+=n
    raise ValueError('Missing Mach-O text segment')
api='https://api.github.com/repos/lynx-family/lynx-textra/actions/'
fetch(api+'runs/47743203560/artifacts?per_page=100',scratch/'index')
ids={x['name']:x['id'] for x in json.loads((scratch/'index').read_text())['artifacts']}
sources={'base-pool':{'baseline':'main','candidate':'pool'},
         'original-pool':{'baseline':'stock','candidate':'replica'}}
sources_info={}
for source,mapping in sources.items():
    archive=scratch/(source+'.zip')
    fetch(api+'artifacts/'+str(ids['performance-ios-'+source])+'/zip',archive)
    with zipfile.ZipFile(archive) as z:
        cfg=json.loads(z.read('results/config.json'))
        for role,variant in mapping.items():
            appzip=scratch/(variant+'.zip')
            appzip.write_bytes(z.read(role+'.zip'))
            assert hashlib.sha256(appzip.read_bytes()).hexdigest()==cfg[role]['artifacts'][0]['sha256']
            folder=scratch/variant
            sp.run(['unzip','-qo',appzip,'-d',folder],check=True)
            app=folder/(role+'.app')
            sources_info[variant]=dict(sha=cfg[role]['revision'],text=text_hash(app/'perf_host'),bench=cfg['benchmark_sha256'])
            for idx in range(4):
                dest=folder/('slot'+str(idx)+'.app')
                shutil.copytree(app,dest)
                info=dest/'Info.plist'
                values=plistlib.loads(info.read_bytes())
                values['CFBundleIdentifier']='com.lynx.textra.perf.pool.slot'+str(idx)
                info.write_bytes(plistlib.dumps(values))
                (dest/'perf_host').chmod(0o755)
                sp.run(['codesign','--force','--sign','-',dest],capture_output=True,check=True)
                assert text_hash(dest/'perf_host')==sources_info[variant]['text']
                signed[variant,idx]=(dest,values['CFBundleIdentifier'])
assert sources_info['pool']['text']==sources_info['replica']['text']
sim,owned=ios_simulator(None)
assert owned
def ctl(*a):return sp.check_output(['xcrun','simctl',*a],text=True,timeout=300).strip()
rows=[]; outputs={}
(out/'sources.json').write_text(json.dumps(dict(device=sim,variants=sources_info,seed=seed),indent=2))
try:
    ctl('boot',sim);ctl('bootstatus',sim,'-b')
    slot_order=roles.copy();plan.shuffle(slot_order)
    cases_initial=case_names.copy();plan.shuffle(cases_initial)
    for epoch in range(4):
        # Each revision runs once under each bundle ID over all epochs.
        slots={role:(i+epoch)%4 for i,role in enumerate(slot_order)}
        packages={role:signed[role,idx][1] for role,idx in slots.items()}
        for role,idx in slots.items():
            app,pkg=signed[role,idx]
            if epoch:
                sp.run(['xcrun','simctl','terminate',sim,pkg],check=False,capture_output=True,timeout=30)
            ctl('install',sim,str(app))
        for role in slot_order:ctl('launch',sim,packages[role])
        # Williams design, with independently permuted labels and rows per epoch.
        labels=roles.copy();plan.shuffle(labels)
        order=list(range(4));plan.shuffle(order)
        for j,r in enumerate(order):
            versions=[labels[(v+r)%4] for v in [0,1,3,2]]
            shift=(4*epoch+j)%len(case_names)
            ordered_cases=cases_initial[shift:]+cases_initial[:shift]
            for ci,name in enumerate(ordered_cases):
                item=cases[name]
                for pos,role in enumerate(versions):
                    src=sources_info[role]
                    request=dict(schema=1,backend='ios',revision=src['sha'],request_id=uuid.uuid4().hex,
                                 case=item,codepoints=list(map(ord,item['text'])),fonts=[],benchmark=src['bench'],
                                 warmup=20,batches=6,iterations=1000,cache_disabled=True)
                    res=ios(sim,packages[role],request,80)
                    assert res['revision']==src['sha'] and res['request_id']==request['request_id'] and res['case']==name and res['cache_disabled']
                    assert res['output']==outputs.setdefault(name,res['output']) and len(res['batches'])==6
                    rows.append(dict(epoch=epoch,block=j,position=pos,slot=slots[role],case=name,variant=role,batches=res['batches']))
            (out/'timings.json').write_text(json.dumps(rows))
            print('Completed epoch',epoch+1,'round',j+1,flush=True)
    assert len(rows)==448
finally:
    ctl('delete',sim)
