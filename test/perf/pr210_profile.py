"""Replay the two unmodified apps from PR 210 attempt 7 on one owned simulator."""
import hashlib
import json
from pathlib import Path
import plistlib
import re
import subprocess as sp
import sys
import time
import uuid

from app_adapter import ios
from run_platform import ios_simulator

artifact, output = map(Path, sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
cfg = json.loads((artifact/'results/config.json').read_text())
cases = {c['id']: c for c in json.loads(Path('test/perf/cases.json').read_text())['cases']}
device, owned = ios_simulator(None)
assert owned

def sim(*args):
    return sp.check_output(['xcrun','simctl',*args],text=True,timeout=300).strip()

roles = ('baseline', 'candidate')
packages, directories, timings, signatures = {}, {}, [], {}
def probe(role, case, mode, lap):
    item = cases[case]
    request = dict(schema=1,request_id=uuid.uuid4().hex,case=item,codepoints=list(map(ord,item['text'])),
                   backend='ios',warmup=20,batches=6,iterations={'short':100,'long':6000,'profile':55000}[mode],
                   cache_disabled=True,fonts=[],revision=cfg[role]['revision'],benchmark=cfg['benchmark_sha256'])
    package = packages[role]
    if mode != 'profile':
        response = ios(device,package,request,120)
    else:
        # Profile only this installed benchmark app while it shapes this request.
        directory = directories[role]
        target = directory/'response.json'
        target.unlink(missing_ok=True)
        temp = directory/'request.tmp'
        temp.write_text(json.dumps(request))
        temp.replace(directory/'request.json')
        launch = sim('launch',device,package)
        pid = re.fullmatch(re.escape(package)+r': (\d+)',launch).group(1)
        time.sleep(.35)
        label=f'{case}-{role}-{lap}'
        start=time.monotonic()
        sample=sp.run(['/usr/bin/sample',pid,'2','1','-f',str(output/(label+'.txt'))],
                      capture_output=True,text=True,timeout=45)
        (output/(label+'.log')).write_text(sample.stderr+'\n'+sample.stdout)
        deadline=start+100
        while not target.exists() and time.monotonic()<deadline:
            time.sleep(.02)
        response=json.loads(target.read_text())
        print(label,'sample rc',sample.returncode,flush=True)
    assert response['request_id']==request['request_id'] and response['revision']==request['revision']
    assert response['output']==signatures.setdefault(case,response['output'])
    timings.append(dict(role=role,case=case,mode=mode,lap=lap,batches=response['batches']))
    (output/'timings.json').write_text(json.dumps(timings))

try:
    sim('boot',device)
    sim('bootstatus',device,'-b')
    for role in roles:
        archive=artifact/(role+'.zip')
        assert hashlib.sha256(archive.read_bytes()).hexdigest()==cfg[role]['artifacts'][0]['sha256']
        sp.run(['unzip','-qo',archive,'-d',output],check=True)
        app=output/(role+'.app')
        ex=app/'perf_host'
        ex.chmod(0o755)
        packages[role]=plistlib.loads((app/'Info.plist').read_bytes())['CFBundleIdentifier']
        sim('install',device,str(app))
        directories[role]=Path(sim('get_app_container',device,packages[role],'data'))/'Documents'
        directories[role].mkdir(exist_ok=True)
    # The official workflow builds both engines between boot and first launch.
    # These archives are already built. Finish SpringBoard's first launch before timing.
    for role in roles:
        print('Ready',sim('launch',device,packages[role]),flush=True)
    for lap in range(8):
        for case in ('Greek','Cyrillic','Han-basic'):
            for role in (roles if lap%2==0 else roles[::-1]):
                probe(role,case,'short',lap)
    for lap in range(4):
        for case in ('Greek','Cyrillic','Han-basic'):
            for role in (roles if lap%2==0 else roles[::-1]):
                probe(role,case,'long',lap)
    for lap in range(2):
        for case in ('Greek','Cyrillic','Han-basic'):
            for role in (roles if lap%2==0 else roles[::-1]):
                probe(role,case,'profile',lap)
finally:
    sim('delete',device)
