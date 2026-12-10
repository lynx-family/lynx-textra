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
  for (const phase of ['setup', 'layout', 'draw', 'cleanup', 'total']) row[phase] = metric();
  return {backend, cache_disabled: disabled, status: 'pass', rounds: 8, iterations: 1000, issues: [], decision_stage: 'initial', confirmation: {attempted: false},
    identity: {device: 'device', os: 'os', arch: 'arm64', backend, fonts: 'fonts', dependencies: 'deps', benchmark: 'bench'}, cases: [row]};
}
function report() {return {schema: 1, platform: 'ios', baseline: pr.base.sha, candidate: pr.head.sha, scope: 'cpu-layout-draw', results: [result('ios', true), result('ios', false), result('skity_coretext', true)]};}
test('macOS reports native cache states and Skity without Skity-CoreText', () => {
  const r = {...report(), platform: 'macos', results: [result('macos', true), result('macos', false), result('skity', true)]};
  const body = render(r, 'macos', pr, run, true);
  assert.match(body, /CoreText \(macos\) · ShapeCache off: PASS/);
  assert.match(body, /CoreText \(macos\) · ShapeCache on: PASS/);
  assert.match(body, /Skity \(skity\) · ShapeCache off: PASS/);
  assert.doesNotMatch(body, /Skity-CoreText|NOT MEASURED/);
});
test('all native cache states and backend details retain small slowdowns', () => {
  const body = render(report(), 'ios', pr, run, true);
  assert.match(body, /CoreText \(ios\) · ShapeCache off: PASS/);
  assert.match(body, /CoreText \(ios\) · ShapeCache on: PASS/);
  assert.match(body, /Skity-CoreText \(skity_coretext\) · ShapeCache off: PASS/);
  assert.match(body, /\+2.00%/); assert.match(body, /Hello 中文 مرحبا ภาษาไทย/);
  assert.match(body, /10.00 → 10.20/); assert.match(body, /5\/8/);
  assert.doesNotMatch(body, /Skity-CoreText \(skity_coretext\) · ShapeCache on/);
});
test('unmeasured, stale and malformed artifacts never become pass', () => {
  for (const [r, measured] of [[undefined, true], [report(), false], [{...report(), candidate: 'stale'}, true]]) {
    const body = render(r, 'ios', pr, run, measured);
    assert.match(body, /NOT MEASURED/); assert.doesNotMatch(body, /: PASS/);
  }
  for (const mutate of [r => {r.results[0].cases[0].draw.candidate_us = Infinity;},
    r => {r.results[0].cases[0].missing = 1;}, r => {r.results[0].cases[0].status = 'output_changed';},
    r => {r.results[0].cases.push(r.results[0].cases[0]);}]) {
    const r = report(); mutate(r);
    assert.match(render(r, 'ios', pr, run, true), /CoreText \(ios\) · ShapeCache off: UNAVAILABLE/);
  }
});
test('execution failures and confirmation preserve their status', () => {
  const r = report();r.results[0].status = 'fail';r.results[0].cases[0].status = 'invalid';
  delete r.results[0].cases[0].total;r.results[0].issues = [{reason: 'timeout'}];
  r.results[0].decision_stage = 'confirmation';r.results[0].rounds = 16;
  r.results[0].confirmation = {attempted: true, initial_regressions: ['mixed-scripts']};
  const body = render(r, 'ios', pr, run, true);
  assert.match(body, /off: FAIL/);assert.match(body, /timeout/);assert.match(body, /Initial suspects: mixed-scripts/);
});
test('artifact text cannot inject markup, mentions or table rows', () => {
  const r = report();r.results[0].cases[0].text = '<img>\n![x](https://x)|`@user\u202e';
  const body = render(r, 'ios', pr, run, true);
  for (const dangerous of ['<img>', '![x]', '@user', '\u202e']) assert.ok(!body.includes(dangerous));
});
test('sticky comments recognize newer run attempts', () => {
  assert.ok(newer('<!-- performance-run:100:3 -->', run));
  assert.ok(newer('<!-- performance-run:101:1 -->', run));
  assert.ok(!newer('<!-- performance-run:99:1 -->', run));
});
async function fixture(overrides = {}) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'textra-performance-comment-'));
  fs.mkdirSync(path.join(directory, 'performance-report-ios'));
  fs.writeFileSync(path.join(directory, 'performance-report-ios/report.json'), JSON.stringify(report()));
  const calls = [];
  const pulls = {list: 'pulls', get: async () => ({data: overrides.current || pr})};
  const issues = {listComments: 'comments', createComment: async p => calls.push(['create', p]), updateComment: async p => calls.push(['update', p])};
  const actions = {listJobsForWorkflowRun: 'jobs'};
  const github = {rest: {pulls, issues, actions}, paginate: async method => {
    if (method === 'pulls') return overrides.prs || [pr];
    if (method === 'jobs') return [{name: `${overrides.prefix || ''}Performance / ios / render / ios / off`, status: 'completed', steps: [{name: 'Run paired performance measurement', conclusion: overrides.step || 'success'}]}];
    return overrides.comments || [];
  }};
  try {
    await publish({github, context: {repo: {owner: 'lynx-family', repo: 'lynx-textra'}, payload: {workflow_run: {...run, ...overrides.run}}}, core: {info() {}}, directory});
    return calls;
  } finally {fs.rmSync(directory, {recursive: true});}
}
test('fork PR publishes three sticky reports and checks actual execution', async () => {
  let calls = await fixture();assert.equal(calls.length, 3);
  assert.match(calls[1][1].body, /CoreText \(ios\) · ShapeCache off: PASS/);
  assert.match(calls[1][1].body, /CoreText \(ios\) · ShapeCache on: UNAVAILABLE/);
  calls = await fixture({prefix: 'ios / '});assert.match(calls[1][1].body, /CoreText \(ios\) · ShapeCache off: PASS/);
  calls = await fixture({step: 'skipped'});assert.doesNotMatch(calls[1][1].body, /: PASS/);
  assert.match(calls[1][1].body, /NOT MEASURED/);
});
test('only bot-owned comment is updated, stale/closed runs are ignored', async () => {
  const body = '<!-- textra-performance-report:ios -->';
  let calls = await fixture({comments: [{id: 1, user: {login: 'human'}, body}, {id: 2, user: {login: 'github-actions[bot]'}, body}]});
  assert.equal(calls[1][0], 'update');assert.equal(calls[1][1].comment_id, 2);
  for (const o of [{prs: []}, {current: {...pr, state: 'closed'}}, {current: {...pr, base: {...pr.base, sha: 'new'}}},
    {current: {...pr, head: {...pr.head, sha: 'new'}}}, {run: {conclusion: 'cancelled'}}, {run: {event: 'push'}},
    {run: {repository: {full_name: 'wrong/repo'}}}]) assert.equal((await fixture(o)).length, 0);
});
