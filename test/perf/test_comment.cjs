// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {render, newer, publish} = require('../../tools/ci/performance_comment.cjs');
const pr = {number: 42, state: 'open', base: {sha: 'a'.repeat(40), ref: 'main', repo: {full_name: 'lynx-family/lynx-textra'}}, head: {sha: 'b'.repeat(40), repo: {full_name: 'fork/textra'}}};
const run = {id: 100, run_attempt: 2, run_number: 9, event: 'pull_request', conclusion: 'success', repository: pr.base.repo, head_sha: pr.head.sha, head_branch: 'feature', head_repository: {full_name: pr.head.repo.full_name, owner: {login: 'fork'}}};
function metric() {return {baseline_us: 10, candidate_us: 10.2, paired_percent: 2, paired_absolute_us: 0.2, slower_pairs: 5};}
function result(backend, disabled) {
  const row = {case: 'mixed-scripts', text: 'Hello 中文 مرحبا ภาษาไทย', status: 'pass', output_equal: true, missing: 0};
  for (const phase of ['shape', 'cleanup', 'total']) row[phase] = metric();
  return {backend, cache_disabled: disabled, status: 'pass', rounds: 8, iterations: 1000, issues: [], decision_stage: 'initial', confirmation: {attempted: false},
    identity: {device: 'device', os: 'os', arch: 'arm64', backend, fonts: 'fonts', dependencies: 'deps', benchmark: 'bench'}, cases: [row]};
}
function report() {return {schema: 1, platform: 'ios', baseline: pr.base.sha, candidate: pr.head.sha, scope: 'shape', results: [result('ios', true)]};}
function renderPlatform(data, platform, measured = true) {
  return render({[platform]: data}, pr, run, new Set(measured ? [platform] : []));
}
function allReports() {
  return {
    macos: {...report(), platform: 'macos', results: [result('macos', true), result('skity', true)]},
    ios: report(),
    android: {...report(), platform: 'android', results: [result('android', true)]},
  };
}
test('macOS reports only existing CoreText and Skity shape scopes', () => {
  const r = {...report(), platform: 'macos', results: [result('macos', true), result('skity', true)]};
  const body = renderPlatform(r, 'macos');
  assert.match(body, /CoreText \(macos\) · ShapeCache off: PASS/);
  assert.match(body, /Skity \(skity\) · ShapeCache off: PASS/);
  assert.doesNotMatch(body, /Skity-CoreText/);
});
test('shape and cleanup reports retain small slowdowns', () => {
  const body = renderPlatform(report(), 'ios');
  assert.match(body, /CoreText \(ios\) · ShapeCache off: PASS/);
  assert.match(body, /\+2.00%/); assert.match(body, /Hello 中文 مرحبا ภาษาไทย/);
  assert.match(body, /10.00 → 10.20/); assert.match(body, /5\/8/);
  assert.doesNotMatch(body, /Skity-CoreText \(skity_coretext\) · ShapeCache on/);
});
test('unmeasured, stale and malformed artifacts never become pass', () => {
  for (const [r, measured] of [[undefined, true], [report(), false], [{...report(), candidate: 'stale'}, true]]) {
    const body = renderPlatform(r, 'ios', measured);
    assert.match(body, /NOT MEASURED/); assert.doesNotMatch(body, /: PASS/);
  }
  for (const mutate of [r => {r.results[0].cases[0].shape.candidate_us = Infinity;},
    r => {r.results[0].cases[0].missing = 1;}, r => {r.results[0].cases[0].status = 'output_changed';},
    r => {r.results[0].cases.push(r.results[0].cases[0]);}]) {
    const r = report(); mutate(r);
    assert.match(renderPlatform(r, 'ios'), /CoreText \(ios\) · ShapeCache off \| UNAVAILABLE/);
  }
});
test('execution failures and confirmation preserve their status', () => {
  const r = report();r.results[0].status = 'fail';r.results[0].cases[0].status = 'invalid';
  delete r.results[0].cases[0].total;r.results[0].issues = [{reason: 'timeout'}];
  r.results[0].decision_stage = 'confirmation';r.results[0].rounds = 16;
  r.results[0].confirmation = {attempted: true, initial_regressions: ['mixed-scripts']};
  const body = renderPlatform(r, 'ios');
  assert.match(body, /off: FAIL/);assert.match(body, /mixed-scripts \(invalid\)/);assert.match(body, /timeout/);assert.match(body, /Initial suspects: mixed-scripts/);
});
test('artifact text cannot inject markup, mentions or table rows', () => {
  const r = report();r.results[0].cases[0].text = '<img>\n![x](https://x)|`@user\u202e';
  const body = renderPlatform(r, 'ios');
  for (const dangerous of ['<img>', '![x]', '@user', '\u202e']) assert.ok(!body.includes(dangerous));
});
test('sticky comments recognize newer run attempts', () => {
  assert.ok(newer('<!-- performance-run:100:3 -->', run));
  assert.ok(newer('<!-- performance-run:101:1 -->', run));
  assert.ok(!newer('<!-- performance-run:99:1 -->', run));
});
async function fixture(overrides = {}) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'textra-performance-comment-'));
  const reports = overrides.reports || {ios: report()};
  for (const [platform, data] of Object.entries(reports)) {
    const folder = path.join(directory, `performance-report-${platform}`);
    fs.mkdirSync(folder);
    fs.writeFileSync(path.join(folder, 'report.json'), JSON.stringify(data));
  }
  const calls = [];
  const pulls = {list: 'pulls', get: async () => ({data: overrides.current || pr})};
  const issues = {listComments: 'comments', createComment: async p => calls.push(['create', p]), updateComment: async p => calls.push(['update', p])};
  const actions = {listJobsForWorkflowRun: 'jobs'};
  const github = {rest: {pulls, issues, actions}, paginate: async method => {
    if (method === 'pulls') return overrides.prs || [pr];
    if (method === 'jobs') return overrides.jobs || [{name: `${overrides.prefix || ''}iOS (Simulator) / Build & Performance`, status: 'completed', steps: [{name: 'Compare native iOS on one owned simulator', conclusion: overrides.step || 'success'}]}];
    return overrides.comments || [];
  }};
  try {
    await publish({github, context: {repo: {owner: 'lynx-family', repo: 'lynx-textra'}, payload: {workflow_run: {...run, ...overrides.run}}}, core: {info() {}}, directory});
    return calls;
  } finally {fs.rmSync(directory, {recursive: true});}
}
test('fork PR publishes one report including scope and missing platforms', async () => {
  let calls = await fixture();assert.equal(calls.length, 1);
  assert.match(calls[0][1].body, /CoreText \(ios\) · ShapeCache off: PASS/);
  assert.match(calls[0][1].body, /macOS .*UNAVAILABLE/);
  assert.match(calls[0][1].body, /Android .*UNAVAILABLE/);
  assert.doesNotMatch(calls[0][1].body, /ShapeCache on|Layout µs|Draw µs/);
  calls = await fixture({prefix: 'wrong / '});assert.doesNotMatch(calls[0][1].body, /: PASS/);
  calls = await fixture({step: 'skipped'});assert.doesNotMatch(calls[0][1].body, /: PASS/);
  assert.match(calls[0][1].body, /NOT MEASURED/);
});

test('three measured platforms publish one summary with case details', async () => {
  const reports = allReports();
  const jobs = [
    ['macOS / Build, Tests & Performance', 'Compare CoreText and SkShaper using one engine pair'],
    ['iOS (Simulator) / Build & Performance', 'Compare native iOS on one owned simulator'],
    ['Android (Emulator) / Build & Performance', 'Compare native Android on the same emulator'],
  ].map(([name, step]) => ({name, status: 'completed', steps: [{name: step, conclusion: 'success'}]}));
  const calls = await fixture({reports, jobs});
  assert.equal(calls.length, 1);
  const body = calls[0][1].body;
  assert.match(body, /### macOS/);
  assert.match(body, /### iOS \(Simulator\)/);
  assert.match(body, /### Android \(Emulator\)/);
  assert.equal(body.match(/<details>/g).length, 4);
});

test('large reports retain the three-platform summary and full run link', () => {
  const reports = allReports();
  for (const report of Object.values(reports)) {
    for (const entry of report.results) {
      entry.cases = Array.from({length: 100}, (_, i) => ({
        ...entry.cases[0], case: `case-${i}-${'a'.repeat(70)}`, text: '汉'.repeat(80),
      }));
    }
  }
  const body = render(reports, pr, run, new Set(Object.keys(reports)));
  assert.ok(Buffer.byteLength(body) < 60000);
  assert.equal(body.match(/PASS \(100 cases\)/g).length, 4);
  assert.match(body, /Complete case tables are available/);
  assert.match(body, /actions\/runs\/100/);
  assert.doesNotMatch(body, /<details>/);
});

test('prefer the combined bot comment and reuse a legacy comment once', async () => {
  const legacy = {id: 2, user: {login: 'github-actions[bot]'}, body: '<!-- textra-performance-report:ios -->'};
  const combined = {id: 3, user: legacy.user, body: '<!-- textra-performance-report -->'};
  const human = {id: 1, user: {login: 'human'}, body: combined.body};
  let calls = await fixture({comments: [human, legacy]});
  assert.equal(calls.length, 1);
  assert.equal(calls[0][0], 'update');assert.equal(calls[0][1].comment_id, 2);
  assert.match(calls[0][1].body, /^<!-- textra-performance-report -->/);
  calls = await fixture({comments: [human, legacy, combined]});
  assert.equal(calls.length, 1);
  assert.equal(calls[0][1].comment_id, 3);
  assert.equal((await fixture({comments: [{...combined, body: combined.body + '\n<!-- performance-run:100:3 -->'}]})).length, 0);
});

test('stale and closed PRs do not receive a comment', async () => {
  for (const o of [{prs: []}, {current: {...pr, state: 'closed'}}, {current: {...pr, base: {...pr.base, sha: 'new'}}},
    {current: {...pr, head: {...pr.head, sha: 'new'}}}, {run: {conclusion: 'cancelled'}}, {run: {event: 'push'}},
    {run: {repository: {full_name: 'wrong/repo'}}}]) assert.equal((await fixture(o)).length, 0);
});
