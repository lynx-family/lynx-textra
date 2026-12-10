#!/usr/bin/env python3
# Copyright 2026 The Lynx Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
"""Run paired, cache-disabled shaping cases through local or device adapters."""
import argparse
import hashlib
import json
import math
import os
import queue
import re
import signal
import shutil
import statistics
import subprocess
import threading
import time
import uuid
from pathlib import Path

PLATFORMS = {'android', 'ios', 'macos', 'harmony', 'windows'}
IDENTITY = ('device', 'os', 'arch', 'backend', 'fonts', 'dependencies', 'benchmark')


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def benchmark_digest(directory):
    return hashlib.sha256(''.join(digest(Path(directory) / name) for name in
                          ['shaping_benchmark.cc', 'shaping_benchmark.h',
                           'rendering_benchmark.cc', 'rendering_benchmark.h']).encode()).hexdigest()


def validate_config(config):
    if config.get('schema') != 1 or config.get('platform') not in PLATFORMS:
        raise ValueError('unsupported configuration schema/platform')
    for version in ('baseline', 'candidate'):
        item = config[version]
        if not re.fullmatch(r'[0-9a-f]{40}', item['revision']):
            raise ValueError('pin full commit SHAs')
        if not isinstance(item.get('command'), list) or not item['command'] or not all(isinstance(x, str) and x for x in item['command']):
            raise ValueError('command must be an argv array, never a shell string')
        if item.get('protocol', 'oneshot') not in {'oneshot', 'jsonl'}:
            raise ValueError('unknown adapter protocol')
        if not item.get('artifacts'):
            raise ValueError('declare measured executable/app artifacts')
        for artifact in item['artifacts']:
            if digest(artifact['path']) != artifact['sha256']:
                raise ValueError('artifact checksum mismatch: ' + artifact['path'])
    if config['baseline']['revision'] == config['candidate']['revision'] and not config.get('aa_control'):
        raise ValueError('same revision requires explicit aa_control')
    if config.get('backend') not in {'skity', 'skity_coretext', 'macos', 'ios', 'android', 'harmony'}:
        raise ValueError('unsupported shaping backend')
    if config.get('mode', 'shape') not in {'shape', 'render'}:
        raise ValueError('invalid benchmark mode')
    if type(config.get('batch_requests', False)) is not bool:
        raise ValueError('invalid batch request policy')
    if config.get('batch_requests') and any(
            config[v].get('protocol') != 'jsonl' for v in ('baseline', 'candidate')):
        raise ValueError('batch requests require persistent hosts')
    if type(config.get('cache_disabled', True)) is not bool:
        raise ValueError('invalid cache policy')
    if not config.get('cache_disabled', True) and (config.get('mode') != 'render' or config['backend'] not in {'macos', 'ios', 'android'}):
        raise ValueError('cache-on coverage is limited to native rendering')
    for key, default, minimum in [('rounds', 8, 8), ('batches', 6, 3),
                                   ('iterations', 1000, 1), ('warmup', 20, 1)]:
        value = config.get(key, default)
        if type(value) is not int or value < minimum:
            raise ValueError('invalid sampling option: ' + key)
    for key, default in [('relative', 0.05), ('absolute_us', 1.0)]:
        value = config.get('policy', {}).get(key, default)
        if type(value) not in (float, int) or not math.isfinite(value) or value < 0:
            raise ValueError('invalid regression threshold')
    timeout = config.get('timeout', 30)
    if type(timeout) not in (float, int) or not math.isfinite(timeout) or timeout <= 0:
        raise ValueError('invalid timeout')
    if type(config.get('confirm_regressions', True)) is not bool:
        raise ValueError('confirm_regressions must be a boolean')
    confirmation = config.get('confirmation_rounds', max(16, config.get('rounds', 8)))
    if type(confirmation) is not int or confirmation < max(16, config.get('rounds', 8)):
        raise ValueError('confirmation_rounds must be at least 16 and not below initial rounds')
    if 'aa_control' in config and type(config['aa_control']) is not bool:
        raise ValueError('aa_control must be a boolean')


def validate_response(response, request):
    if not isinstance(response, dict):
        raise ValueError('benchmark response must be an object')
    if response.get('error'):
        raise ValueError('native benchmark error: ' + str(response['error']) + ' (code=' + str(response.get('code')) + ')')
    if response.get('revision') != request['revision']:
        raise ValueError('wrong engine revision')
    if response.get('schema') != 1 or response.get('request_id') != request['request_id']:
        raise ValueError('stale or incompatible benchmark response')
    if response.get('case') != request['case']['id'] or response.get('cache_disabled') is not request.get('cache_disabled', True):
        raise ValueError('case/cache policy mismatch')
    identity = response['identity']
    if request.get('benchmark') and identity.get('benchmark') != request['benchmark']:
        raise ValueError('wrong benchmark source')
    if not all(isinstance(identity.get(k), str) and identity[k] for k in IDENTITY):
        raise ValueError('incomplete device/backend/font/dependency identity')
    if identity['backend'] != request['backend']:
        raise ValueError('unexpected shaping backend')
    for key in ('glyphs', 'missing'):
        value = response['output'][key]
        if isinstance(value, bool) or not isinstance(value, int) or value < 0:
            raise ValueError('invalid output counts')
    if not isinstance(response['output'].get('signature'), str) or not response['output']['signature']:
        raise ValueError('missing output signature')
    batches = response['batches']
    if len(batches) != request['batches']:
        raise ValueError('incomplete timing batches')
    phases = ('setup', 'layout', 'draw', 'cleanup', 'total') if request.get('mode') == 'render' else ('shape', 'cleanup', 'total')
    if request.get('mode') == 'render' and response.get('mode') != 'render':
        raise ValueError('rendering benchmark was not executed')
    for batch in batches:
        for phase in phases:
            value = batch[phase]
            if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value) or value <= 0:
                raise ValueError('non-positive/non-finite timing')
        if not math.isclose(sum(batch[phase] for phase in phases if phase != 'total'), batch['total'], rel_tol=0.001, abs_tol=0.001):
            raise ValueError('timing phases do not span directly measured total')
    return response


def invoke(command, request, timeout):
    # A device adapter can spawn children. Kill the whole local process group on
    # timeout so an old benchmark cannot contaminate later paired measurements.
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, text=True,
                          start_new_session=os.name != 'nt') as process:
        try:
            stdout, stderr = process.communicate(json.dumps(request), timeout=timeout)
        except BaseException:
            if os.name == 'nt':
                subprocess.run(['taskkill', '/F', '/T', '/PID', str(process.pid)],
                               capture_output=True, check=False)
            else:
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
            process.communicate()
            raise
        return subprocess.CompletedProcess(command, process.returncode, stdout, stderr)


class JsonLinesAdapter:
    """One serial engine process per round; restart after a failed request."""
    def __init__(self, command, stderr_path):
        self.command = command
        self.stderr = stderr_path.open('a')
        self.process = None

    def close(self, force=False):
        if self.process is not None:
            if not force and self.process.poll() is None:
                # EOF lets app launchers stop their native process in finally.
                try:
                    self.process.stdin.close()
                    self.process.wait(timeout=10)
                except (OSError, subprocess.TimeoutExpired):
                    pass
            if self.process.poll() is None:
                if os.name == 'nt':
                    subprocess.run(['taskkill', '/F', '/T', '/PID', str(self.process.pid)],
                                   capture_output=True, check=False)
                else:
                    try:
                        os.killpg(self.process.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
            self.process.wait()
            self.reader.join(timeout=1)
            if not self.process.stdin.closed:
                self.process.stdin.close()
            self.process.stdout.close()
            self.process = None

    def invoke(self, request, timeout):
        if self.process is None:
            self.responses = queue.Queue()
            self.process = subprocess.Popen(self.command, stdin=subprocess.PIPE,
                stdout=subprocess.PIPE, stderr=self.stderr, text=True, bufsize=1,
                start_new_session=os.name != 'nt')
            responses, stdout = self.responses, self.process.stdout
            def read():
                for line in stdout:
                    responses.put(line)
                responses.put(None)
            self.reader = threading.Thread(target=read, daemon=True)
            self.reader.start()
        try:
            self.process.stdin.write(json.dumps(request) + '\n')
            self.process.stdin.flush()
            line = self.responses.get(timeout=timeout)
            if line is None:
                code = self.process.wait()
                raise ValueError('persistent adapter exited ' + str(code))
            return subprocess.CompletedProcess(self.command, 0, line, '')
        except queue.Empty:
            self.close(force=True)
            raise subprocess.TimeoutExpired(self.command, timeout)
        except BaseException:
            self.close(force=True)
            raise

    def invoke_many(self, requests, timeout):
        if not requests:
            return
        yield self.invoke(dict(requests=requests), timeout)
        for _ in requests[1:]:
            try:
                line = self.responses.get(timeout=timeout)
                if line is None:
                    raise ValueError('persistent batch adapter exited ' + str(self.process.wait()))
            except queue.Empty:
                self.close(force=True)
                raise subprocess.TimeoutExpired(self.command, timeout)
            except BaseException:
                self.close(force=True)
                raise
            yield subprocess.CompletedProcess(self.command, 0, line, '')


def round_samples(config, cases, trial, adapters, unavailable, failed_hosts):
    rotated = cases[trial % len(cases):] + cases[:trial % len(cases)]
    versions = ['baseline', 'candidate'] if trial % 2 == 0 else ['candidate', 'baseline']
    def request(case, version):
        return dict(schema=1, request_id=uuid.uuid4().hex, case=case,
                    codepoints=list(map(ord, case['text'])), backend=config['backend'],
                    warmup=config.get('warmup', 20), batches=config.get('batches', 6),
                    iterations=config.get('iterations', 1000),
                    cache_disabled=config.get('cache_disabled', True),
                    mode=config.get('mode', 'shape'), fonts=config.get('fonts', []),
                    revision=config[version]['revision'], benchmark=config.get('benchmark_sha256'))
    if config.get('batch_requests'):
        for version in versions:
            selected = [case for case in rotated if version not in failed_hosts
                        and (version, case['id']) not in unavailable]
            requests = [request(case, version) for case in selected]
            if not requests:
                continue
            stream = adapters[version].invoke_many(requests, config.get('timeout', 30))
            for case, item in zip(selected, requests):
                if version in failed_hosts:
                    break
                yield version, case, item, lambda: next(stream)
    else:
        for case in rotated:
            for version in versions:
                if version in failed_hosts or (version, case['id']) in unavailable:
                    continue
                item = request(case, version)
                callback = (lambda: adapters[version].invoke(item, config.get('timeout', 30))) \
                    if version in adapters else \
                    (lambda: invoke(config[version]['command'], item, config.get('timeout', 30)))
                yield version, case, item, callback


def classify(before, after, policy):
    ratios = [(b / a - 1) for a, b in zip(before, after)]
    ratio = statistics.median(ratios)
    absolute = statistics.median(b - a for a, b in zip(before, after))
    slower = sum(x > 0 for x in ratios)
    regression = (ratio > policy.get('relative', 0.05)
                  and absolute > policy.get('absolute_us', 1.0)
                  and slower >= math.ceil(len(ratios) * 7 / 8))
    return dict(baseline_us=statistics.median(before), candidate_us=statistics.median(after),
                paired_percent=ratio * 100, paired_absolute_us=absolute,
                slower_pairs=slower, regression=regression)


def _run_once(config, cases, output):
    validate_config(config)
    output.mkdir(parents=True, exist_ok=False)
    (output / 'config.json').write_text(json.dumps(config, indent=2))
    records, issues, reference = [], [], {}
    unavailable = set()
    failed_hosts = set()
    rounds = config.get('rounds', 8)
    expected_identity = None
    print(f"benchmark {config.get('mode', 'shape')} {config['backend']} "
          f"cache={'off' if config.get('cache_disabled', True) else 'on'}: "
          f'{len(cases)} cases, {rounds} paired rounds', flush=True)
    for trial in range(rounds):
        round_started = time.monotonic()
        adapters = {v: JsonLinesAdapter(config[v]['command'], output / f'{trial}-{v}.host.stderr')
                    for v in ('baseline', 'candidate')
                    if config[v].get('protocol') == 'jsonl' and v not in failed_hosts}
        try:
            for version, case, request, sample in round_samples(
                    config, cases, trial, adapters, unavailable, failed_hosts):
                label = f'{trial}-{version}-{case["id"]}'
                try:
                    started = time.monotonic()
                    try:
                        result = sample()
                    except (subprocess.TimeoutExpired, OSError, ValueError):
                        # A dead/unresponsive persistent host must not be
                        # relaunched for every remaining text and timeout.
                        # All skipped samples remain invalid and fail the gate.
                        if version in adapters:
                            failed_hosts.add(version)
                        raise
                    elapsed = time.monotonic() - started
                    (output / (label + '.stdout')).write_text(result.stdout)
                    (output / (label + '.stderr')).write_text(result.stderr)
                    if result.returncode:
                        if version in adapters:
                            failed_hosts.add(version)
                        raise ValueError('adapter exited ' + str(result.returncode))
                    response = validate_response(json.loads(result.stdout), request)
                    identity = {k: response['identity'][k] for k in IDENTITY}
                    if expected_identity is None:
                        expected_identity = identity
                    if identity != expected_identity:
                        raise ValueError('device/OS/backend/fonts/dependencies changed during paired run')
                    key = (version, case['id'])
                    if key in reference and response['output'] != reference[key]:
                        raise ValueError('unstable glyph/cluster/advance output')
                    reference[key] = response['output']
                    record = dict(round=trial, version=version, case=case['id'],
                                  adapter_wall_seconds=elapsed, response=response)
                    records.append(record)
                    # Preserve each response on interruption without
                    # serializing the growing history after every request.
                    with (output / 'samples.jsonl').open('a') as journal:
                        journal.write(json.dumps(record) + '\n')
                except (subprocess.TimeoutExpired, ValueError, KeyError, OSError, TypeError, AttributeError) as error:
                    unavailable.add((version, case['id']))
                    issues.append(dict(round=trial, version=version, case=case['id'], reason=str(error),
                                       scope='host' if version in failed_hosts else 'case'))
                    (output / 'issues.json').write_text(json.dumps(issues, indent=2))
        finally:
            for adapter in adapters.values():
                adapter.close()
                adapter.stderr.close()
            (output / 'raw.json').write_text(json.dumps(records, indent=2))
            (output / 'issues.json').write_text(json.dumps(issues, indent=2))
        print(f'paired round {trial + 1}/{rounds}: '
              f'{time.monotonic() - round_started:.2f}s', flush=True)
    summary = []
    for case in cases:
        name = case['id']
        row = dict(case=name, text=case['text'], rtl=case['rtl'], status='invalid')
        selected = [r for r in records if r['case'] == name]
        if len(selected) == rounds * 2:
            before = reference['baseline', name]
            after = reference['candidate', name]
            row['output_equal'] = before == after
            row['missing'] = after['missing']
            for phase in (('setup', 'layout', 'draw', 'cleanup', 'total') if config.get('mode') == 'render' else ('shape', 'cleanup', 'total')):
                values = {v: [statistics.median(b[phase] for b in next(
                    r['response']['batches'] for r in selected if r['round'] == t and r['version'] == v))
                    for t in range(rounds)] for v in ('baseline', 'candidate')}
                row[phase] = classify(values['baseline'], values['candidate'], config.get('policy', {}))
            row['status'] = ('output_changed' if before != after else 'missing_glyphs' if after['missing']
                             else 'regression' if row['total']['regression'] else 'pass')
        summary.append(row)
    try:
        validate_config(config)
    except ValueError as error:
        issues.append(dict(reason='inputs changed during run: ' + str(error)))
    report = dict(schema=1, platform=config['platform'], backend=config['backend'],
                  baseline=config['baseline']['revision'], candidate=config['candidate']['revision'],
                  mode=config.get('mode', 'shape'), cache_disabled=config.get('cache_disabled', True),
                  rounds=rounds, iterations=config.get('iterations', 1000), identity=expected_identity,
                  request_schedule='round-batch' if config.get('batch_requests') else 'case-paired',
                  passed=not issues and all(x['status'] == 'pass' for x in summary), cases=summary, issues=issues,
                  outputs={v: {c['id']: reference.get((v, c['id'])) for c in cases}
                           for v in ('baseline', 'candidate')})
    (output / 'report.json').write_text(json.dumps(report, indent=2))
    lines = [f"Performance gate: {'PASS' if report['passed'] else 'FAIL'} ({config['platform']}, {config['backend']})",
             '', 'Baseline: ' + config['baseline']['revision'],
             'Candidate: ' + config['candidate']['revision'], '',
             ('ShapeCache ' + ('disabled' if config.get('cache_disabled', True) else 'enabled') +
              '; total = directly measured ' + ('paragraph setup + layout + CPU draw + cleanup.' if config.get('mode') == 'render' else 'ShapeText plus result release.')),
             'Shape and cleanup phase results are retained separately in report.json.', '',
             '| Case | Baseline us | Candidate us | Paired change | Slower pairs | Status |',
             '|---|---:|---:|---:|---:|---|']
    for row in summary:
        total = row.get('total', {})
        number = lambda key: f"{total[key]:.3f}" if key in total else '-'
        lines.append('| {} | {} | {} | {} | {} | {} |'.format(
            row['case'], number('baseline_us'), number('candidate_us'),
            number('paired_percent') + '%', total.get('slower_pairs', '-'), row['status']))
    if issues:
        lines += ['', 'Execution/identity/input errors (see issues.json):']
        lines += ['- ' + json.dumps(issue, ensure_ascii=False) for issue in issues]
    (output / 'summary.md').write_text('\n'.join(lines) + '\n')
    return report


def run(config, cases, output):
    """Confirm timing-only failures once, without retrying correctness failures."""
    config = dict(config)
    config.setdefault('iterations', 1000)
    config.setdefault('confirmation_rounds', max(16, config.get('rounds', 8)))
    validate_config(config)
    output.mkdir(parents=True, exist_ok=False)
    initial = _run_once(config, cases, output / 'initial')
    report, selected = initial, 'initial'
    suspects = [row['case'] for row in initial['cases'] if row['status'] == 'regression']
    timing_only = (suspects and not initial['issues'] and
                   all(row['status'] in ('pass', 'regression') for row in initial['cases']))
    confirm = bool(timing_only and config.get('confirm_regressions', True) and
                   not config.get('aa_control', False))
    if confirm:
        print('Initial timing regression; running independent confirmation on the full manifest', flush=True)
        confirmation = dict(config, rounds=config['confirmation_rounds'])
        try:
            report = _run_once(confirmation, cases, output / 'confirmation')
            selected = 'confirmation'
            if report['identity'] != initial['identity']:
                report['issues'].append(dict(reason='identity changed between initial and confirmation'))
            if report['outputs'] != initial['outputs']:
                report['issues'].append(dict(reason='output changed between initial and confirmation'))
            if report['issues']:
                report['passed'] = False
        except (ValueError, OSError) as error:
            report = dict(initial, passed=False, issues=initial['issues'] +
                          [dict(reason='confirmation invalid: ' + str(error))])
    # Keep per-request data for both stages; root files describe the selected
    # stage for existing artifact consumers. Never pool initial and confirmation.
    for name in ('config.json', 'raw.json', 'issues.json', 'summary.md'):
        shutil.copy2(output / selected / name, output / name)
    report = dict(report, decision_stage=selected,
                  confirmation=dict(attempted=confirm, completed=selected == 'confirmation',
                                    rounds=config['confirmation_rounds'],
                                    initial_regressions=suspects),
                  initial_cases=initial['cases'])
    (output / 'report.json').write_text(json.dumps(report, indent=2))
    (output / 'issues.json').write_text(json.dumps(report['issues'], indent=2))
    summary = (output / 'summary.md').read_text()
    summary = summary.replace('Performance gate: PASS', 'Performance gate: FAIL') if not report['passed'] else summary
    summary += ('\nDecision stage: ' + selected + '. Initial timings are retained in initial/.\n' +
                'Iterations per batch: ' + str(config['iterations']) + '.\n')
    if confirm:
        summary += ('Initial timing-only regressions: ' + ', '.join(suspects) +
                    '. Independent confirmation: ' + str(config['confirmation_rounds']) +
                    ' rounds; see confirmation/. No samples were pooled.\n')
    if report['issues']:
        summary += '\nDecision issues: ' + json.dumps(report['issues'], ensure_ascii=False) + '\n'
    (output / 'summary.md').write_text(summary)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--config', type=Path, required=True)
    parser.add_argument('--cases', type=Path, default=Path(__file__).with_name('cases.json'))
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    config = json.loads(args.config.read_text())
    manifest = json.loads(args.cases.read_text())
    cases = manifest['cases']
    ids = [x['id'] for x in cases]
    if manifest.get('schema') != 1 or not ids or len(set(ids)) != len(ids) or not all(re.fullmatch(r'[A-Za-z0-9_-]+', x) for x in ids):
        parser.error('invalid workload manifest')
    config['cases_sha256'] = digest(args.cases)
    config['benchmark_sha256'] = benchmark_digest(Path(__file__).parent)
    report = run(config, cases, args.output)
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
