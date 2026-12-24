// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
const fs = require('node:fs');
const path = require('node:path');
const marker = '<!-- textra-capi-report -->';

function render(report, run, repo) {
  const {changes, base, head, minor_update: update} = report;
  if (update != null && (!Array.isArray(update) || update.length !== 3 ||
      !update.every(v => Number.isInteger(v) && v >= 0 && v <= 65535) ||
      !update[0] || update[1] >= update[2])) {
    throw new Error('Invalid ABI minor update');
  }
  if (head !== run.head_sha || !/^[a-f0-9]{40}$/.test(base) ||
      !Array.isArray(changes) || !changes.every(row =>
        Array.isArray(row) && row.length === 3 && typeof row[0] === 'string' &&
        typeof row[1] === 'string' && (row[2] === null || typeof row[2] === 'string'))) {
    throw new Error('Invalid C API comparison');
  }
  const url = `https://github.com/${repo}/actions/runs/${run.id}`;
  const lines = [marker, `<!-- capi-run:${run.id}:${run.run_attempt} -->`,
    '## C API compatibility', '', `Comparing \`${base}\` → \`${head}\``, ''];
  if (report.incomplete) {
    lines.push('**Comparison incomplete.** Check the public headers and Clang diagnostics in the logs.');
  } else if (changes.length) {
    if (changes.some(([name]) => /^TEXTRA_ABI_VERSION(_MAJOR|_MINOR)?$/.test(name))) {
      lines.push('**Callback ABI review required.** Confirm compatibility with existing ' +
        'clients or document the migration plan before merging.', '');
    }
    lines.push(`**${changes.length} incompatible changes detected**`, '',
      '| API | Before | After |', '|---|---|---|');
    const cell = s => s === null ? '**Removed**' :
      '\`' + s.replace(/[<>|`@\x00-\x1f]/g, ' ').slice(0, 300) + '\`';
    for (const row of changes.slice(0, 40)) {
      lines.push('| ' + row.map(cell).join(' | ') + ' |');
    }
    if (changes.length > 40) lines.push('', 'Showing the first 40 changes.');
  } else if (update) {
    const [major, before, after] = update;
    lines.push(`**Callback ABI minor update** ${major}.${before} → ${major}.${after}`, '',
      'The new engine accepts older same-major callback tables. Older engines reject ' +
      'newer tables. Check the minimum engine version for clients using new features.');
  } else {
    lines.push('No breaking C API changes detected in this revision.');
  }
  lines.push('', `[Full comparison and logs](${url})`);
  return lines.join('\n');
}

async function publish({github, context, directory}) {
  const run = context.payload.workflow_run;
  const owner = run.head_repository?.owner?.login;
  if (!owner || !run.head_branch || run.event !== 'pull_request') return;
  const file = path.join(directory, `capi-report-${run.run_attempt}`, 'capi.json');
  if (!fs.existsSync(file)) return; // The commit count check may have failed first.
  if (fs.statSync(file).size > 1024 * 1024) throw new Error('Oversized C API report');
  const report = JSON.parse(fs.readFileSync(file, 'utf8'));
  const body = render(report, run, `${context.repo.owner}/${context.repo.repo}`);
  const {pulls, issues} = github.rest;
  const prs = await github.paginate(pulls.list, {...context.repo,
    state: 'open', base: 'main', head: `${owner}:${run.head_branch}`, per_page: 100});
  const pr = prs.find(p => p.head.sha === run.head_sha &&
    p.head.repo?.full_name === run.head_repository.full_name);
  if (!pr) return;
  const target = {...context.repo, issue_number: pr.number};
  const comments = await github.paginate(issues.listComments, {...target, per_page: 100});
  const previous = comments.find(c => c.user.login === 'github-actions[bot]' &&
    c.body?.startsWith(marker));
  if (!previous && !report.incomplete && !report.changes.length && !report.minor_update) return;
  const last = /<!-- capi-run:(\d+):(\d+) -->/.exec(previous?.body);
  if (last && (+last[1] > run.id || (+last[1] === run.id && +last[2] > run.run_attempt))) return;
  const {data: current} = await pulls.get({...context.repo, pull_number: pr.number});
  if (current.state !== 'open' || current.head.sha !== run.head_sha ||
      current.base.ref !== 'main' || current.commits !== 1) return;
  if (previous) await issues.updateComment({...context.repo, comment_id: previous.id, body});
  else await issues.createComment({...target, body});
}

module.exports = {publish, render};
