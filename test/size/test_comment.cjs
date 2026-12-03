// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {render, newerComment, publish} = require('../../tools/ci/package_size_comment.cjs');
const pr = {number: 42, state: 'open', base: {sha: 'a'.repeat(40), ref: 'main', repo: {full_name: 'lynx-family/lynx-textra'}}, head: {sha: 'b'.repeat(40), repo: {full_name: 'contributor/lynx-textra'}}};
const run = {id: 100, run_attempt: 2, run_number: 9, event: 'pull_request', conclusion: 'failure', repository: pr.base.repo, head_sha: pr.head.sha, head_branch: 'feature', head_repository: {full_name: pr.head.repo.full_name, owner: {login: 'contributor'}}};
function report(delta = 10240) { return {schema: 1, platform: 'android', baseline: pr.base.sha, candidate: pr.head.sha, status: 'ok', artifacts: [{artifact: 'release.aar', baseline: {bytes: 100}, candidate: {bytes: 100 + delta}, delta: 0, warning: false}]}; }
test('recomputes thresholds from bytes, including exact boundary and reduction', () => {
  assert.match(render({android: report()}, pr, run), /10240.*OK/);
  assert.match(render({android: report(10241)}, pr, run), /10241.*WARNING/);
  assert.match(render({android: report(-50)}, pr, run), /-50.*OK/);
});
test('missing, failed, mismatched and malformed reports are unavailable', () => {
  for (const android of [undefined, {...report(), status: 'error'}, {...report(), candidate: 'old'}, {...report(), artifacts: []}, {...report(), artifacts: [{baseline: {bytes: -1}}]}]) {
    const body = render({android}, pr, run);
    assert.match(body, /android.*unavailable/);
    assert.match(body, /macos.*unavailable/);
  }
});
test('artifact text is escaped and run link is trusted', () => {
  const data = report(); data.artifacts[0].artifact = '<x>|`\n';
  const body = render({android: data}, pr, run);
  assert.ok(!body.includes('<x>')); assert.ok(body.includes('/actions/runs/100'));
});
test('newer run and retry cannot be overwritten', () => {
  assert.ok(newerComment('<!-- size-run:101:1 -->', run));
  assert.ok(newerComment('<!-- size-run:100:3 -->', run));
  assert.ok(!newerComment('<!-- size-run:100:1 -->', run));
});
async function fixture(overrides = {}) {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'textra-comment-'));
  if (overrides.report) {
    fs.mkdirSync(path.join(directory, 'package-size-report-android'));
    fs.writeFileSync(path.join(directory, 'package-size-report-android', 'report.json'), JSON.stringify(overrides.report));
  }
  const calls = [];
  const comments = overrides.comments || [];
  const pulls = {list: 'pulls', get: async () => ({data: overrides.current || pr})};
  const issues = {listComments: 'comments', createComment: async p => calls.push(['create', p]), updateComment: async p => calls.push(['update', p])};
  const github = {rest: {pulls, issues}, paginate: async (method, params) => {
    if (method === 'pulls') { assert.equal(params.head, 'contributor:feature'); return overrides.prs || [pr]; }
    return comments;
  }};
  try {
    await publish({github, context: {repo: {owner: 'lynx-family', repo: 'lynx-textra'}, payload: {workflow_run: {...run, ...overrides.run}}}, core: {info() {}}, directory});
    return calls;
  } finally {fs.rmSync(directory, {recursive: true});}
}
test('fork PR and failed CI publish partial/unavailable report', async () => {
  const calls = await fixture(); assert.equal(calls.length, 1);
  assert.equal(calls[0][1].issue_number, 42); assert.match(calls[0][1].body, /unavailable/);
});
test('only bot-owned sticky comments are updated', async () => {
  const marker = '<!-- textra-size-report -->';
  const calls = await fixture({comments: [{id: 1, user: {login: 'contributor'}, body: marker}, {id: 2, user: {login: 'github-actions[bot]'}, body: marker}]});
  assert.equal(calls[0][0], 'update'); assert.equal(calls[0][1].comment_id, 2);
});
test('stale head, closed PR, cancellation, wrong repository and old retry skip', async () => {
  for (const overrides of [{prs: []}, {current: {...pr, state: 'closed'}}, {current: {...pr, head: {...pr.head, sha: 'new'}}}, {run: {conclusion: 'cancelled'}}, {run: {repository: {full_name: 'other/repo'}}}, {run: {event: 'push'}}, {comments: [{user: {login: 'github-actions[bot]'}, body: '<!-- textra-size-report -->\n<!-- size-run:100:3 -->'}]}]) {
    assert.equal((await fixture(overrides)).length, 0);
  }
});

test('reads platform report artifact and preserves other missing platforms', async () => {
  const calls = await fixture({report: report(10241)});
  assert.match(calls[0][1].body, /android \/ release.aar.*WARNING/);
  assert.match(calls[0][1].body, /windows.*unavailable/);
});
