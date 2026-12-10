// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
const fs = require('node:fs');
const path = require('node:path');
const COVERAGE = {macos: [['macos', true], ['skity', true]], ios: [['ios', true]], android: [['android', true]]};
const STEPS = {macos: 'Compare CoreText and SkShaper using one engine pair',
  ios: 'Compare native iOS on one owned simulator', android: 'Compare native Android on the same emulator'};
const JOBS = {macos: 'macOS / Build, Tests & Performance', ios: 'iOS (Simulator) / Build & Performance',
  android: 'Android (Emulator) / Build & Performance'};
const LABELS = {macos: 'CoreText', ios: 'CoreText', android: 'Java', skity: 'Skity', skity_coretext: 'Skity-CoreText'};
const PHASES = ['shape', 'cleanup', 'total'];
const MARKER = '<!-- textra-performance-report -->';
const PLATFORM_NAMES = {macos: 'macOS', ios: 'iOS (Simulator)', android: 'Android (Emulator)'};
const escape = value => String(value).replace(/[&<>|`\r\n@\[\]()*!_]/g, ' ')
  .replace(/[\u202a-\u202e\u2066-\u2069]/g, ch => `\\u${ch.charCodeAt(0).toString(16)}`);
const preview = text => escape(Array.from(text).slice(0, 28).join('')) + (Array.from(text).length > 28 ? '…' : '');
const finite = n => typeof n === 'number' && Number.isFinite(n);
function validResult(result, backend, disabled) {
  if (!result || result.backend !== backend || result.cache_disabled !== disabled ||
      !['pass', 'fail'].includes(result.status) || !Array.isArray(result.cases) ||
      !result.cases.length || result.cases.length > 100 || !Array.isArray(result.issues) ||
      !Number.isSafeInteger(result.iterations) || result.iterations < 1 || result.iterations > 1000000 ||
      !Number.isSafeInteger(result.rounds) || result.rounds < 8 || result.rounds > 100 ||
      !['initial', 'confirmation'].includes(result.decision_stage) ||
      !result.identity || ['device', 'os', 'arch', 'backend', 'fonts', 'dependencies', 'benchmark']
        .some(k => typeof result.identity[k] !== 'string' || !result.identity[k] || result.identity[k].length > 512) ||
      result.identity.backend !== backend) return false;
  if (result.confirmation?.attempted && (!Array.isArray(result.confirmation.initial_regressions) ||
      result.confirmation.initial_regressions.some(name => typeof name !== 'string' || name.length > 100))) return false;
  const names = new Set();
  return result.cases.every(row => {
    if (!row || typeof row.case !== 'string' || row.case.length > 100 || names.has(row.case) ||
        typeof row.text !== 'string' || row.text.length > 8192 ||
        !['pass', 'regression', 'invalid', 'output_changed', 'missing_glyphs'].includes(row.status)) return false;
    names.add(row.case);
    if (row.status === 'invalid') return result.status === 'fail';
    const total = row.total;
    if (row.status === 'pass' && total?.paired_percent > 5 && total?.paired_absolute_us > 1 &&
        total?.slower_pairs >= Math.ceil(result.rounds * 7 / 8)) return false;
    return PHASES.every(phase => {
      const p = row[phase];
      return p && ['baseline_us', 'candidate_us', 'paired_percent', 'paired_absolute_us'].every(k => finite(p[k])) &&
        p.baseline_us > 0 && p.candidate_us > 0 && Number.isSafeInteger(p.slower_pairs) &&
        p.slower_pairs >= 0 && p.slower_pairs <= result.rounds;
    }) && (result.status !== 'pass' || (row.status === 'pass' && row.output_equal === true && row.missing === 0));
  }) && (result.status !== 'pass' || result.issues.length === 0);
}
function phase(value) {
  if (!value) return '—';
  return `${value.baseline_us.toFixed(2)} → ${value.candidate_us.toFixed(2)} (${value.paired_percent >= 0 ? '+' : ''}${value.paired_percent.toFixed(2)}%)`;
}
function platformResults(report, platform, pr, measured) {
  const valid = measured && report?.schema === 1 && report.platform === platform &&
    report.baseline === pr.base.sha && report.candidate === pr.head.sha &&
    report.scope === 'shape' && Array.isArray(report.results) && report.results.length === COVERAGE[platform].length;
  return COVERAGE[platform].map(([backend, disabled]) => {
    const matches = valid ? report.results.filter(r => r?.backend === backend && r.cache_disabled === disabled) : [];
    const title = `${LABELS[backend]} (${backend}) · ShapeCache ${disabled ? 'off' : 'on'}`;
    const result = matches.length === 1 && validResult(matches[0], backend, disabled) ? matches[0] : null;
    return {title, result};
  });
}

function summaryRow(platform, title, result) {
  if (!result) return `| ${PLATFORM_NAMES[platform]} | ${title} | UNAVAILABLE / NOT MEASURED | — |`;
  const issues = result.cases.filter(row => row.status !== 'pass');
  const examples = issues.slice(0, 3).map(row => `${escape(row.case)} (${row.status})`);
  if (issues.length > examples.length) examples.push(`+${issues.length - examples.length} more`);
  if (result.issues.length) examples.push(`${result.issues.length} execution/identity issue(s)`);
  return `| ${PLATFORM_NAMES[platform]} | ${title} | ${result.status.toUpperCase()} (${result.cases.length} cases) | ${examples.join(', ') || '—'} |`;
}

function renderDetails(title, result) {
  const schedule = typeof result.request_schedule === 'string' ? escape(result.request_schedule.slice(0, 100)) : 'case-paired';
  const lines = [`<details><summary>${title}: ${result.status.toUpperCase()} (${result.cases.length} cases)</summary>`, '',
    `Device: ${escape(result.identity.device)} · OS: ${escape(result.identity.os)} · arch: ${escape(result.identity.arch)}`,
    `Decision: ${result.decision_stage}; ${result.rounds} paired rounds; ${result.iterations} iterations/batch; schedule: ${schedule}.`,
    result.confirmation?.attempted ? `Initial suspects: ${escape(result.confirmation.initial_regressions?.join(', ') || '—')}; independent confirmation retained in artifacts.` : '', '',
    '| Case / text preview | Shape µs | Cleanup µs | Total µs | Total Δµs | Slower pairs | Result |',
    '|---|---:|---:|---:|---:|---:|---|'];
  for (const row of result.cases) lines.push(`| ${escape(row.case)} / ${preview(row.text)} | ${phase(row.shape)} | ${phase(row.cleanup)} | ${phase(row.total)} | ${row.total ? row.total.paired_absolute_us.toFixed(2) : '—'} | ${row.total ? row.total.slower_pairs : '—'}/${result.rounds} | ${row.status} |`);
  if (result.issues.length) lines.push('', `Execution/identity errors: ${escape(JSON.stringify(result.issues).slice(0, 1000))}`);
  lines.push('', '</details>', '');
  return lines;
}

function render(reports, pr, run, measuredPlatforms) {
  const summary = [MARKER, `<!-- performance-run:${run.id}:${run.run_attempt} -->`,
    '## Performance Report', '',
    `Base: \`${pr.base.sha}\` · Head: \`${pr.head.sha}\``, '',
    'ShapeCache disabled. Timings in µs: base → head (paired change). Negative is faster.',
    'Total directly measures ShapeText plus result release. Layout, draw, startup and IPC are excluded.',
    'Simulator measurements are not physical-device results.', '',
    'Gate: paired total >5%, >1 µs and slower in ≥87.5% of rounds. Phase deltas remain visible even when total passes.', '',
    '| Platform | Backend | Result | Cases to review |',
    '|---|---|---|---|'];
  const details = [];
  for (const platform of Object.keys(COVERAGE)) {
    const results = platformResults(reports[platform], platform, pr, measuredPlatforms.has(platform));
    const available = results.filter(({result}) => result);
    for (const {title, result} of results) summary.push(summaryRow(platform, title, result));
    if (!available.length) continue;
    details.push(`### ${PLATFORM_NAMES[platform]}`, '');
    for (const {title, result} of available) details.push(...renderDetails(title, result));
  }
  const link = `[CI run #${run.run_number} — full reports, texts and raw samples](https://github.com/${pr.base.repo.full_name}/actions/runs/${run.id})`;
  const body = [...summary, '', ...details, link].join('\n');
  if (Buffer.byteLength(body) > 60000) {
    return [...summary, '', 'Complete case tables are available in the CI artifacts.', link].join('\n');
  }
  return body;
}
function newer(body, run) {
  const m = /<!-- performance-run:(\d+):(\d+) -->/.exec(body || '');
  return m && (Number(m[1]) > run.id || (Number(m[1]) === run.id && Number(m[2]) > run.run_attempt));
}
async function publish({github, context, core, directory}) {
  const run = context.payload.workflow_run;
  const fullName = `${context.repo.owner}/${context.repo.repo}`;
  if (run.event !== 'pull_request' || run.conclusion === 'cancelled' ||
      (run.repository?.full_name || context.payload.repository?.full_name) !== fullName) return;
  const owner = run.head_repository?.owner?.login;
  if (!owner || !run.head_branch) return;
  const prs = await github.paginate(github.rest.pulls.list, {...context.repo, state: 'open', head: `${owner}:${run.head_branch}`, per_page: 100});
  const pr = prs.find(p => p.head.sha === run.head_sha && p.head.repo?.full_name === run.head_repository.full_name && p.base.ref === 'main');
  if (!pr) return;
  const jobs = await github.paginate(github.rest.actions.listJobsForWorkflowRun, {...context.repo, run_id: run.id, filter: 'latest', per_page: 100});
  const comments = await github.paginate(github.rest.issues.listComments, {...context.repo, issue_number: pr.number, per_page: 100});
  const botReports = comments.filter(c => c.user?.login === 'github-actions[bot]' &&
    (c.body?.startsWith(MARKER) || Object.keys(COVERAGE).some(p => c.body?.startsWith(`<!-- textra-performance-report:${p} -->`))));
  if (botReports.some(c => newer(c.body, run))) return;
  // Reuse an existing platform comment when rolling out the combined report.
  const previous = botReports.find(c => c.body.startsWith(MARKER)) || botReports.at(-1);
  const reports = {};
  const measuredPlatforms = new Set();
  for (const platform of Object.keys(COVERAGE)) {
    const measured = jobs.some(j => j.name === JOBS[platform] && j.status === 'completed' &&
      j.steps?.some(s => s.name === STEPS[platform] && ['success', 'failure'].includes(s.conclusion)));
    if (!measured) continue;
    measuredPlatforms.add(platform);
    try {
      const file = path.join(directory, `performance-report-${platform}`, 'report.json');
      if (fs.statSync(file).size > 2 * 1024 * 1024) throw new Error('oversized report');
      reports[platform] = JSON.parse(fs.readFileSync(file, 'utf8'));
    } catch { core.info(`${platform}: report unavailable`); }
  }
  const {data: current} = await github.rest.pulls.get({...context.repo, pull_number: pr.number});
  if (current.state !== 'open' || current.head.sha !== pr.head.sha || current.base.sha !== pr.base.sha) return;
  const body = render(reports, pr, run, measuredPlatforms);
  if (previous) await github.rest.issues.updateComment({...context.repo, comment_id: previous.id, body});
  else await github.rest.issues.createComment({...context.repo, issue_number: pr.number, body});
}
module.exports = {render, newer, publish, validResult};
