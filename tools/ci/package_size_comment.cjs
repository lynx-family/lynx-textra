// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
const fs = require('node:fs');
const path = require('node:path');
const MARKER = '<!-- textra-size-report -->';
const PLATFORMS = ['android', 'macos', 'windows'];
const LIMIT = 10 * 1024;
const escape = value => String(value).replace(/[<>|`\r\n]/g, ' ');

function render(reports, pr, run) {
  const lines = [MARKER, `<!-- size-run:${run.id}:${run.run_attempt} -->`,
    '## Package Size Report', '',
    `Base: \`${pr.base.sha}\` · Head: \`${pr.head.sha}\``, '',
    'Advisory: growth greater than 10 KiB (10,240 bytes) per artifact.', '',
    '| Platform / Artifact | Base bytes | Head bytes | Delta bytes | Change | Result |',
    '|---|---:|---:|---:|---:|---|'];
  for (const platform of PLATFORMS) {
    const report = reports[platform];
    const valid = report && report.schema === 1 && report.platform === platform &&
      report.baseline === pr.base.sha && report.candidate === pr.head.sha &&
      ['ok', 'warning'].includes(report.status) && Array.isArray(report.artifacts) &&
      report.artifacts.length > 0 && report.artifacts.length <= 50 &&
      report.artifacts.every(row => typeof row.artifact === 'string' && row.artifact.length <= 200 &&
        [row.baseline?.bytes, row.candidate?.bytes].every(n => Number.isSafeInteger(n) && n >= 0));
    if (!valid) {
      lines.push(`| ${platform} | — | — | — | — | unavailable |`);
      continue;
    }
    for (const row of report.artifacts) {
      const base = row.baseline.bytes, head = row.candidate.bytes, delta = head - base;
      const percent = base ? `${(delta / base * 100).toFixed(2)}%` : 'new';
      lines.push(`| ${platform} / ${escape(row.artifact)} | ${base} | ${head} | ${delta > 0 ? '+' : ''}${delta} | ${percent} | ${delta > LIMIT ? 'WARNING' : 'OK'} |`);
    }
  }
  lines.push('', `[CI run #${run.run_number}](https://github.com/${pr.base.repo.full_name}/actions/runs/${run.id})`);
  return lines.join('\n');
}
function newerComment(body, run) {
  const match = /<!-- size-run:(\d+):(\d+) -->/.exec(body || '');
  return match && (Number(match[1]) > run.id ||
    (Number(match[1]) === run.id && Number(match[2]) > run.run_attempt));
}
async function publish({github, context, core, directory}) {
  const run = context.payload.workflow_run;
  const fullName = `${context.repo.owner}/${context.repo.repo}`;
  if (run.event !== 'pull_request' || (run.repository?.full_name || context.payload.repository?.full_name) !== fullName || run.conclusion === 'cancelled') return;
  const owner = run.head_repository?.owner?.login;
  if (!owner || !run.head_branch) return;
  const prs = await github.paginate(github.rest.pulls.list, {...context.repo, state: 'open', head: `${owner}:${run.head_branch}`, per_page: 100});
  const pr = prs.find(p => p.head.sha === run.head_sha && p.head.repo?.full_name === run.head_repository.full_name && p.base.ref === 'main');
  if (!pr) { core.info('No current open PR matches this run.'); return; }
  const reports = {};
  for (const platform of PLATFORMS) {
    const file = path.join(directory, `package-size-report-${platform}`, 'report.json');
    try {
      if (fs.statSync(file).size > 256 * 1024) throw new Error('oversized report');
      reports[platform] = JSON.parse(fs.readFileSync(file, 'utf8'));
    } catch { core.info(`${platform}: report unavailable`); }
  }
  const comments = await github.paginate(github.rest.issues.listComments, {...context.repo, issue_number: pr.number, per_page: 100});
  const previous = comments.find(c => c.user?.login === 'github-actions[bot]' && c.body?.startsWith(MARKER));
  if (previous && newerComment(previous.body, run)) return;
  // Recheck after downloads/API pagination so a new push cannot publish stale data.
  const {data: current} = await github.rest.pulls.get({...context.repo, pull_number: pr.number});
  if (current.state !== 'open' || current.head.sha !== pr.head.sha || current.base.sha !== pr.base.sha) return;
  const body = render(reports, pr, run);
  if (previous) await github.rest.issues.updateComment({...context.repo, comment_id: previous.id, body});
  else await github.rest.issues.createComment({...context.repo, issue_number: pr.number, body});
}
module.exports = {render, newerComment, publish};
