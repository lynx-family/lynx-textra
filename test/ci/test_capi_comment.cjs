// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
const {test} = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const {publish, render} = require('../../tools/ci/capi_comment.cjs');

const report = {base: 'a'.repeat(40), head: 'b'.repeat(40), changes: [
  ['textra_set', 'int (int)', 'int (float)'], ['textra_old', 'void (void)', null],
]};
const run = {event: 'pull_request', id: 10, run_attempt: 1, head_sha: report.head,
  head_branch: 'feature', head_repository: {owner: {login: 'dev'}, full_name: 'dev/textra'}};

test('shows removed and changed APIs and rejects stale or malformed input', () => {
  const body = render(report, run, 'org/textra');
  assert.match(body, /textra_set.*int \(int\).*int \(float\)/);
  assert.match(body, /textra_old.*Removed/);
  assert.match(render({...report, incomplete: true, changes: []}, run), /Comparison incomplete/);
  assert.throws(() => render({...report, head: report.base}, run));
  assert.throws(() => render({...report, changes: ['bad']}, run));
  assert.doesNotMatch(render({...report, changes: [['@everyone', '<img>', null]]}, run), /@everyone|<img>/);
});

test('requires review for a major version change', () => {
  const changes = [['TEXTRA_ABI_VERSION_MAJOR', '1u', '2u']];
  const body = render({...report, changes}, run, 'org/textra');
  assert.match(body, /Callback ABI review required/);
  assert.match(body, /TEXTRA_ABI_VERSION_MAJOR.*1u.*2u/);
  assert.doesNotMatch(render(report, run, 'org/textra'), /Callback ABI review required/);
});

test('silent on clean PRs, updates one bot comment after fix, ignores stale runs', async t => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), 'capi-'));
  t.after(() => fs.rmSync(directory, {recursive: true}));
  const folder = path.join(directory, 'capi-report-1');
  fs.mkdirSync(folder);
  const pr = {number: 2, state: 'open', commits: 1, base: {ref: 'main'},
    head: {sha: run.head_sha, repo: run.head_repository}};
  const comments = [];
  const context = {repo: {owner: 'org', repo: 'textra'}, payload: {workflow_run: run}};
  const github = {
    paginate: fn => fn(),
    rest: {
      pulls: {list: () => [pr], get: () => ({data: pr})},
      issues: {
        listComments: () => comments,
        createComment: ({body}) => comments.push({id: 1, user: {login: 'github-actions[bot]'}, body}),
        updateComment: ({body}) => { comments[0].body = body; },
      },
    },
  };
  async function send(changes, minor_update) {
    fs.writeFileSync(path.join(folder, 'capi.json'), JSON.stringify({...report, changes, minor_update}));
    await publish({github, context, directory});
  }
  await send([]);
  assert.equal(comments.length, 0);
  await send([], [1, 0, 1]);
  assert.match(comments[0].body, /minor update.*1\.0 → 1\.1/);
  assert.doesNotMatch(comments[0].body, /incompatible changes/);
  await assert.rejects(send([], [1, 1, '@everyone']));
  await send(report.changes);
  assert.match(comments[0].body, /Removed/);
  await send([]);
  assert.equal(comments.length, 1);
  assert.match(comments[0].body, /No breaking/);
  pr.head.sha = 'c'.repeat(40);
  await send(report.changes);
  assert.match(comments[0].body, /No breaking/);
});
