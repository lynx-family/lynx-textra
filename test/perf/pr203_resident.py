"""Direct the stock benchmark hosts through their document-based request protocol."""
import collections
import json
import statistics
import subprocess
import time
import uuid
from pathlib import Path

from gate import classify, validate_response
from platform_build import execute


def invoke(directory, case, revision, benchmark, iterations):
    request = dict(schema=1, request_id=uuid.uuid4().hex, case=case,
                   codepoints=list(map(ord, case['text'])), backend='ios',
                   warmup=20, batches=6, iterations=iterations, cache_disabled=True,
                   fonts=[], revision=revision, benchmark=benchmark)
    temporary = directory/'request.tmp'
    output = directory/'response.json'
    output.unlink(missing_ok=True)
    temporary.write_text(json.dumps(request))
    temporary.replace(directory/'request.json')
    deadline = time.monotonic() + 60
    while time.monotonic() < deadline:
        if output.is_file():
            return validate_response(json.loads(output.read_text()), request)
        time.sleep(0.01)
    raise TimeoutError(case['id'])


def collect(device, apps, cases, output, log):
    from pr203_diagnosis import section_hash
    modes = {'stock': 'candidate', 'same-base': 'control', 'pad16': 'pad16',
             'pad48': 'pad48', 'isolated': 'isolated', 'reference': 'reference',
             'base-coretext': 'base-coretext', 'stock-repeat': 'candidate'}
    state = json.loads(execute(['xcrun','simctl','list','devices','--json']))['devices']
    runtime = next(k for k,devices in state.items() if any(d['udid']==device for d in devices))
    log('Simulator runtime: ' + runtime)
    records = collections.defaultdict(list)
    identities = {}
    signatures = {}
    first_order = (0,1,7,2,6,3,5,4)
    for trial in range(8):
        rotated = cases[trial % len(cases):] + cases[:trial % len(cases)]
        for index in [(i+trial)%8 for i in first_order]:
            mode = list(modes)[index]
            a,b,iterations = 'baseline',modes[mode],100
            comparison = apps[b]
            execute(['xcrun','simctl','install',device,comparison['path']])
            bundle = comparison['command'][-1]
            installed = Path(execute(['xcrun','simctl','get_app_container',device,bundle,'app']))
            if section_hash(installed/'perf_host') != comparison['text_hash']:
                raise RuntimeError('installed machine code mismatch: '+mode)
            pair = [('baseline',a),('candidate',b)]
            for role, name in pair if trial%2==0 else reversed(pair):
                app = apps[name]
                bundle = app['command'][-1]
                benchmark = json.loads(Path(app['artifacts'][1]['path']).read_text())['benchmark']
                documents = Path(execute(['xcrun','simctl','get_app_container',device,bundle,'data']))/'Documents'
                documents.mkdir(exist_ok=True)
                execute(['xcrun','simctl','launch',device,bundle])
                try:
                    # The first complete request is a round-trip readiness check and is discarded.
                    invoke(documents, rotated[0], app['revision'], benchmark, 10)
                    for case in rotated:
                        response = invoke(documents, case, app['revision'], benchmark, iterations)
                        if response['output']['missing'] or response['output'] != signatures.setdefault(case['id'], response['output']):
                            raise ValueError('glyph output mismatch for '+case['id'])
                        ident = response['identity']
                        if ident != identities.setdefault(mode, ident):
                            raise ValueError('identity changed in '+mode)
                        records[mode].append(dict(round=trial, version=role, case=case['id'], response=response))
                finally:
                    subprocess.run(['xcrun','simctl','terminate',device,bundle],check=True)
            dest=output/mode
            dest.mkdir(exist_ok=True)
            (dest/'raw.json').write_text(json.dumps(records[mode]))
            print(f'{mode} completed pair {trial+1}/8',flush=True)
    for mode,rs in records.items():
        lines=['| Case | Base µs | Comparison µs | Paired change | Delta µs | Slower | Status |',
               '|---|---:|---:|---:|---:|---:|---|']
        rows=[]
        data={(r['case'],r['round'],r['version']):r['response']['batches'] for r in rs}
        for case in cases:
            c=case['id']
            def stats(phase):
                vectors=[[statistics.median(x[phase] for x in data[c,i,ver])
                          for i in range(8)] for ver in ('baseline','candidate')]
                return classify(*vectors,{})
            row=dict(case=c, output_equal=True, missing=0)
            for phase in ['shape','cleanup','total']:
                row[phase]=stats(phase)
            t=row['total'];row['status']='regression' if t['regression'] else 'pass'
            rows.append(row)
            lines.append('| {} | {:.3f} | {:.3f} | {:+.2f}% | {:+.3f} | {}/8 | {} |'.format(
                c,t['baseline_us'],t['candidate_us'],t['paired_percent'],t['paired_absolute_us'],
                t['slower_pairs'],row['status']))
        (output/mode/'report.json').write_text(json.dumps(dict(cases=rows,issues=[],identity=identities[mode])))
        log('## '+mode+'\n\n'+'\n'.join(lines))
