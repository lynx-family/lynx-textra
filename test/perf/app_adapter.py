#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Serial JSON-lines transport to owned iOS-simulator/Android benchmark apps."""
import argparse
import json
import os
import queue
import shlex
import subprocess
import sys
import threading
import time
import uuid
from pathlib import Path


def call(argv, **kwargs):
    kwargs.setdefault('timeout', 10)
    if 'input' not in kwargs:
        kwargs.setdefault('stdin', subprocess.DEVNULL)
    return subprocess.run(argv, check=True, capture_output=True, **kwargs).stdout


def android(adb, device, package, request, timeout):
    prefix = [adb, '-s', device]
    def shell(argv, **kwargs):
        return call(prefix+['shell', shlex.join(argv)], **kwargs)
    shell(['am', 'start', '-W', '-n', package+'/com.lynx.textra.perf.PerfActivity'])
    shell(['run-as', package, 'rm', '-f', 'files/response.json'])
    shell(['run-as', package, 'sh', '-c', 'cat > files/request.tmp'],
          input=json.dumps(request).encode())
    shell(['run-as', package, 'mv', 'files/request.tmp', 'files/request.json'])
    deadline = time.monotonic()+timeout
    while time.monotonic() < deadline:
        # shell v2 preserves the remote exit code and separates stderr. exec-out
        # reports missing-file diagnostics on stdout with a successful exit code.
        result = subprocess.run(prefix+['shell', '-T', shlex.join(
                                    ['run-as', package, 'cat', 'files/response.json'])],
                                capture_output=True, timeout=5, stdin=subprocess.DEVNULL)
        if result.returncode == 0 and result.stdout.strip():
            response = json.loads(result.stdout)
            if response.get('request_id') == request['request_id']:
                return response
            if 'error' in response:
                raise RuntimeError(str(response))
        time.sleep(0.01)
    raise TimeoutError('Android benchmark did not respond')


def ios(device, package, request, timeout, state=None):
    state = {} if state is None else state
    if 'directory' not in state:
        container = Path(call(['xcrun','simctl','get_app_container',device,package,'data'], text=True).strip())
        state['directory'] = container/'Documents'
    directory = state['directory']
    directory.mkdir(exist_ok=True)
    output = directory/'response.json'
    output.unlink(missing_ok=True)
    temporary = directory/('request-'+uuid.uuid4().hex+'.tmp')
    temporary.write_text(json.dumps(request))
    temporary.replace(directory/'request.json')
    # SpringBoard's first launch after simulator boot can exceed the generic
    # command limit. Startup is outside measured shaping and response polling;
    # keep it bounded without retrying a request that may already be running.
    # Both versions alternate in the foreground. Keep this launch even when
    # the process is running so the peer's background suspension cannot stall it.
    call(['xcrun','simctl','launch',device,package], text=True, timeout=30)
    deadline = time.monotonic()+timeout
    while time.monotonic() < deadline:
        if output.exists():
            response = json.loads(output.read_text())
            if response.get('request_id') == request['request_id']:
                return response
            if 'error' in response:
                raise RuntimeError(str(response))
        time.sleep(0.01)
    raise TimeoutError('iOS benchmark did not respond')


def ios_batch(device, package, requests, timeout, state):
    if 'directory' not in state:
        root = call(['xcrun','simctl','get_app_container',device,package,'data'], text=True).strip()
        state['directory'] = Path(root)/'Documents'
    directory = state['directory']
    directory.mkdir(exist_ok=True)
    output = directory/'response.jsonl'
    output.unlink(missing_ok=True)
    temporary = directory/('request-'+uuid.uuid4().hex+'.tmp')
    temporary.write_text(json.dumps(dict(requests=requests)))
    temporary.replace(directory/'request.json')
    call(['xcrun','simctl','launch',device,package], text=True, timeout=30)
    offset = 0
    for request in requests:
        deadline = time.monotonic()+timeout
        while time.monotonic() < deadline:
            if output.exists():
                with output.open() as stream:
                    stream.seek(offset)
                    line = stream.readline()
                    if line.endswith('\n'):
                        offset = stream.tell()
                        response = json.loads(line)
                        if response.get('request_id') != request['request_id']:
                            raise ValueError('out-of-order iOS batch response')
                        yield response
                        break
            time.sleep(0.01)
        else:
            raise TimeoutError('iOS batch case did not respond: '+request['case']['id'])


def android_batch(adb, device, package, requests, timeout):
    prefix = [adb, '-s', device]
    def shell(argv, **kwargs):
        return call(prefix+['shell', shlex.join(argv)], **kwargs)
    shell(['am','start','-W','-n',package+'/com.lynx.textra.perf.PerfActivity'])
    shell(['run-as',package,'sh','-c',': > files/response.jsonl'])
    shell(['run-as',package,'sh','-c','cat > files/request.tmp'],
          input=json.dumps(dict(requests=requests)).encode())
    shell(['run-as',package,'mv','files/request.tmp','files/request.json'])
    # One live shell per batch replaces repeated adb start/run-as/cat calls.
    process = subprocess.Popen(prefix+['shell','-T',shlex.join(
        ['run-as',package,'tail','-n','+1','-f','files/response.jsonl'])],
        stdout=subprocess.PIPE, stderr=sys.stderr, stdin=subprocess.DEVNULL,
        text=True, bufsize=1)
    lines = queue.Queue()
    def read():
        for line in process.stdout:
            lines.put(line)
        lines.put(None)
    reader = threading.Thread(target=read, daemon=True)
    reader.start()
    try:
        for request in requests:
            try:
                line = lines.get(timeout=timeout)
            except queue.Empty:
                raise TimeoutError('Android batch case did not respond: '+request['case']['id'])
            if line is None:
                raise RuntimeError('Android batch stream exited '+str(process.poll()))
            response = json.loads(line)
            if response.get('request_id') != request['request_id']:
                raise ValueError('out-of-order Android batch response')
            yield response
    finally:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
        reader.join(timeout=1)
        process.stdout.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--platform', choices=['android','ios'], required=True)
    parser.add_argument('--device', required=True)
    parser.add_argument('--package', required=True)
    parser.add_argument('--adb', default='adb')
    parser.add_argument('--timeout', type=float, default=20)
    args = parser.parse_args()
    if args.platform == 'android':
        fingerprint = call([args.adb,'-s',args.device,'shell','getprop','ro.build.fingerprint'], text=True).strip()
    else:
        devices = json.loads(call(['xcrun','simctl','list','devices','--json'], text=True))['devices']
        fingerprint = next(runtime for runtime, entries in devices.items()
                           if any(d['udid']==args.device for d in entries))
    state = {}
    try:
        for line in sys.stdin:
            request = json.loads(line)
            if 'requests' in request:
                requests = request['requests']
                if not isinstance(requests, list) or not 1 <= len(requests) <= 100:
                    raise ValueError('invalid batch request count')
                responses = (android_batch(args.adb,args.device,args.package,requests,args.timeout)
                             if args.platform == 'android' else
                             ios_batch(args.device,args.package,requests,args.timeout,state))
                for response in responses:
                    if 'identity' in response:
                        response['identity']['device'] = args.platform+'-simulator:'+args.device
                        response['identity']['os'] = fingerprint
                    print(json.dumps(response), flush=True)
                continue
            response = (android(args.adb,args.device,args.package,request,args.timeout)
                        if args.platform=='android' else
                        ios(args.device,args.package,request,args.timeout,state))
            response['identity']['device'] = args.platform+'-simulator:'+args.device
            response['identity']['os'] = fingerprint
            print(json.dumps(response), flush=True)
    finally:
        if args.platform == 'android':
            subprocess.run([args.adb,'-s',args.device,'shell','am','force-stop',args.package],
                           capture_output=True, timeout=10, check=False, stdin=subprocess.DEVNULL)
        else:
            subprocess.run(['xcrun','simctl','terminate',args.device,args.package],
                           capture_output=True, timeout=10, check=False, stdin=subprocess.DEVNULL)


if __name__ == '__main__':
    raise SystemExit(main())
