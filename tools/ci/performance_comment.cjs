// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License, Version 2.0.
const fs = require('node:fs');
const path = require('node:path');
const COVERAGE = {
  macos: [['macos', true], ['macos', false], ['skity', true]],
  ios: [['ios', true], ['ios', false], ['skity_coretext', true]],
  android: [['android', true], ['android', false], ['skity', true]],
};
const MEASUREMENT_STEP = 'Run paired performance measurement';
const LABELS = {macos: 'CoreText', ios: 'CoreText', android: 'Java', skity: 'Skity', skity_coretext: 'Skity-CoreText'};
const PHASES = ['setup', 'layout', 'draw', 'cleanup', 'total'];
const marker = platform => `<!-- textra-performance-report:${platform} -->`;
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
    if (typeof row.case !== 'string' || row.case.length > 100 || names.has(row.case) ||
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
function render(report, platform, pr, run, measured) {
  const lines = [marker(platform), `<!-- performance-run:${run.id}:${run.run_attempt} -->`,
    `## Performance Report — ${platform}`, '',
    `Base: \`${pr.base.sha}\` · Head: \`${pr.head.sha}\``, '',
    'Synchronous CPU bitmap (384×512). Timings in µs: base → head (paired change). Negative is faster.',
    'Total directly measures paragraph setup + layout + draw + cleanup. Bitmap clearing, engine/canvas setup, correctness checks and IPC are excluded.',
    'Cache means ShapeCache; cache-on covers native renderers only. Simulator measurements are not physical-device results.', '',
    'Gate: paired total >5%, >1 µs and slower in ≥87.5% of rounds. Phase deltas remain visible even when total passes.', ''];
  const valid = measured && report?.schema === 1 && report.platform === platform &&
    report.baseline === pr.base.sha && report.candidate === pr.head.sha &&
    report.scope === 'cpu-layout-draw' && Array.isArray(report.results) && report.results.length === COVERAGE[platform].length;
  for (const [backend, disabled] of COVERAGE[platform]) {
    const matches = valid ? report.results.filter(r => r.backend === backend && r.cache_disabled === disabled) : [];
    const attested = measured === true || (measured instanceof Set && measured.has(`${backend}/${disabled ? 'off' : 'on'}`));
    const result = attested && matches.length === 1 ? matches[0] : null;
    const title = `${LABELS[backend]} (${backend}) · ShapeCache ${disabled ? 'off' : 'on'}`;
    if (!validResult(result, backend, disabled)) { lines.push(`**${title}: UNAVAILABLE / NOT MEASURED**`, ''); continue; }
    lines.push(`<details><summary>${title}: ${result.status.toUpperCase()} (${result.cases.length} cases)</summary>`, '',
      `Device: ${escape(result.identity.device)} · OS: ${escape(result.identity.os)} · arch: ${escape(result.identity.arch)}`,
      `Decision: ${result.decision_stage}; ${result.rounds} paired rounds; ${result.iterations} iterations/batch; schedule: ${escape(result.request_schedule || 'case-paired')}.`,
      result.confirmation?.attempted ? `Initial suspects: ${escape(result.confirmation.initial_regressions?.join(', ') || '—')}; independent confirmation retained in artifacts.` : '', '',
      '| Case / text preview | Layout µs | Draw µs | Cleanup µs | Total µs | Total Δµs | Slower pairs | Result |',
      '|---|---:|---:|---:|---:|---:|---:|---|');
    for (const row of result.cases) lines.push(`| ${escape(row.case)} / ${preview(row.text)} | ${phase(row.layout)} | ${phase(row.draw)} | ${phase(row.cleanup)} | ${phase(row.total)} | ${row.total ? row.total.paired_absolute_us.toFixed(2) : '—'} | ${row.total ? row.total.slower_pairs : '—'}/${result.rounds} | ${row.status} |`);
    lines.push('', 'Setup is included in total; its separate metrics and full text are in the artifact.');
    if (result.issues.length) lines.push(`Execution/identity errors: ${escape(JSON.stringify(result.issues).slice(0, 1000))}`);
    lines.push('', '</details>', '');
  }
  lines.push(`[CI run #${run.run_number} — full reports and texts](https://github.com/${pr.base.repo.full_name}/actions/runs/${run.id})`);
  const body = lines.join('\n');
  // Never send a truncated table or silently hide cases to fit GitHub's limit.
  if (body.length > 60000) return [marker(platform), `<!-- performance-run:${run.id}:${run.run_attempt} -->`,
    `## Performance Report — ${platform}`, `Report exceeds comment size limit. [Full report](https://github.com/${pr.base.repo.full_name}/actions/runs/${run.id}).`].join('\n');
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
  for (const platform of Object.keys(COVERAGE)) {
    let report;
    try {
      const file = path.join(directory, `performance-report-${platform}`, 'report.json');
      if (fs.statSync(file).size > 2 * 1024 * 1024) throw new Error('oversized report');
      report = JSON.parse(fs.readFileSync(file, 'utf8'));
    } catch { core.info(`${platform}: report unavailable`); }
    const measured = new Set(COVERAGE[platform].filter(([backend, disabled]) =>
      jobs.some(j => (j.name === `Performance / ${platform} / render / ${backend} / ${disabled ? 'off' : 'on'}` ||
        j.name.endsWith(` / Performance / ${platform} / render / ${backend} / ${disabled ? 'off' : 'on'}`)) &&
        j.status === 'completed' && j.steps?.some(s => s.name === MEASUREMENT_STEP &&
          ['success', 'failure'].includes(s.conclusion))))
      .map(([backend, disabled]) => `${backend}/${disabled ? 'off' : 'on'}`));
    const previous = comments.find(c => c.user?.login === 'github-actions[bot]' && c.body?.startsWith(marker(platform)));
    if (previous && newer(previous.body, run)) continue;
    const {data: current} = await github.rest.pulls.get({...context.repo, pull_number: pr.number});
    if (current.state !== 'open' || current.head.sha !== pr.head.sha || current.base.sha !== pr.base.sha) return;
    const body = render(report, platform, pr, run, measured);
    if (previous) await github.rest.issues.updateComment({...context.repo, comment_id: previous.id, body});
    else await github.rest.issues.createComment({...context.repo, issue_number: pr.number, body});
  }
}
module.exports = {render, newer, publish, validResult};
