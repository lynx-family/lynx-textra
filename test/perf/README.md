# Paired shaping performance gate

This measures `ShapeText`, result cleanup, and their directly timed total. It
never enables ShapeCache or includes build, font loading, IPC, layout or draw
cost in the timings. The same 33 workloads cover Latin, combining marks, Han,
Arabic, Hebrew, Thai, Indic scripts, Japanese, Korean, Emoji and script mixing.

## Gate contract

- Build the PR base SHA and head SHA separately, using the **same current
  benchmark source/header and workload manifest**. A base revision does not need
  to contain `test/perf`. Require full 40-character revision IDs.
- Run both on one device with identical OS, architecture, backend, font data,
  toolchain and dependency versions. Record executable/metadata/shared-library/
  fixed-font SHA-256 checksums; verify artifacts again after measurement.
- Eight serial paired rounds alternate baseline/candidate launch order and rotate
  workload order. Defaults: 20 warmups, 6 batches of 1000 calls per response.
  Process setup is outside the timing; each response uses a fresh font
  collection/shaper over retained font objects in one process per version/round. This is warm-font, cache-disabled shaping, not cold startup.
- Report separate shape/cleanup/total medians. Gate on the median **paired total
  change** only: greater than 5%, greater than 1 microsecond absolute, and slower
  in at least 7/8 pairs. Independent phase medians are never added together.
- Changed glyphs, font assignment, cluster maps, advances or positions; missing
  glyphs; stale responses; wrong revisions; changing identity; adapter failures;
  and timeouts fail the gate separately from a timing regression. Correctness
  improvements require review too; there are no automatic output exemptions.
- A failed case/version is not retried every round. A persistent host exit or
  transport timeout stops remaining samples for that version in the comparison;
  skipped cases remain invalid and fail the gate. The host is not relaunched for
  every remaining text. Timeouts terminate its local adapter process group.
  Device adapters must also stop outstanding device work before returning on
  error; otherwise subsequent measurements are invalid.

`results/report.json`, `summary.md`, raw responses, stderr and input/configuration
checksums are retained. Build errors fail the job before performance reporting.
A missing device/toolchain is **not** a passing performance result.

Responses are appended to `samples.jsonl` as they arrive, while `raw.json` is
checkpointed once per paired round. This preserves interrupted-run evidence
without rewriting the growing history after every request. Each raw record also
includes `adapter_wall_seconds`, outside the native timers, to help distinguish
transport/control overhead from engine work. Stage names and round wall times
are printed in CI logs. Sampling order, counts and regression policy are unchanged.

iOS adapters cache the installed app's container directory per host session.
They still foreground the selected app for every request: baseline and candidate
alternate, and a backgrounded UIKit host may otherwise be suspended.

## Timing-only confirmation

The default initial sample is 8 paired rounds, 20 warmups and 6 batches of
1000 iterations (previously 100). The 5% and 1 microsecond thresholds are
unchanged. Only an initial **timing-only** regression starts one independent
16-round confirmation over the entire original workload manifest. The same
87.5% consistency requirement means at least 14/16 slower pairs in confirmation.
Both stages use the same artifacts, device, backend, fonts and sampling settings;
only the round count changes. Samples are never pooled, and no repeated
confirmation-until-pass loop is allowed. Any timing regression in confirmation
fails, including a different case than the initial suspect.

Correctness, missing glyphs, identity, execution and timeout failures are not
retried or forgiven. Identity and output signatures are also checked across
stages, so both versions changing equally between stages cannot hide a failure.
A/A controls retain their initial result without confirmation, so calibration
noise remains visible. `confirm_regressions: false` disables confirmation for
explicit diagnostic runs; `confirmation_rounds` must be at least 16 and not
smaller than the initial round count.

Raw stage data lives in `initial/` and, when attempted, `confirmation/`.
Root `report.json`, `raw.json`, `config.json`, `issues.json` and `summary.md`
describe the decision stage for existing artifact consumers. The final report
also retains initial per-case metrics; the summary names initial suspects even
if confirmation passes. Confirmation can increase CI duration on suspect PRs,
but ordinary passing comparisons still run only eight rounds.

## macOS automatic CQ

`.github/workflows/ci.yml` runs on PRs and builds the exact PR base and
head in separate GN output directories. It uses existing macOS runner labels,
Release `-Oz`, system libc++ (matching the released Skity C++ ABI), and bundled HarfBuzz. The base checkout is a
short-lived owned worktree; engine headers come from the matching checkout.
Fetched dependencies are shared and all engine/toolchain `DEPS` inputs and `.gn`
must match. Skity source entries are excluded because both engines explicitly
use one host renderer SDK; other dependency changes fail the comparison.

One macOS job runs native CoreText and Skity/SkShaper serially using the same
pair of benchmark executables. The benchmark is linked with Skity once per
revision and selects the backend per request. The macOS job reuses the shared
released Skity framework used by the demo and unit tests and uses `fonts.macos.json` for both engines. System-font files must
exist on the runner; their file checksums are recorded, with no silent font
substitution. Downloaded/generated dependencies are not committed. macOS host
architecture is detected instead of hard-coding arm64. The macOS job installs
native CMake 3.31.6 in an isolated environment, since the repository's Intel
CMake can otherwise select the wrong target and libpng processor sources on
Apple Silicon. The selected framework slice matches the host architecture.
For historical revisions,
the timing builder keeps integer-narrowing/nontrivial-memory-call warnings as
warnings in both generated builds if supported by that compiler. It changes no
engine source or optimization flag; the exact compatibility flags are recorded
in each `.build.json`. Existing build/static CQ still enforces compiler warnings.

```sh
python3 test/perf/run_macos.py \
  --baseline FULL_BASE_SHA --candidate FULL_HEAD_SHA \
  --backend macos --output /tmp/textra-performance
```

For the released Skity SDK, also pass `--backend skity --skity-framework
third_party/skity_release/apple/skity.xcframework/macos-arm64_x86_64
--fonts test/perf/fonts.macos.json`. The same fixed SDK and system libc++ are used
for both engines; core/toolchain dependency pins must match. An explicit `--harfbuzz-library` can select
a fixed dynamic library for local toolchain validation; its hash and changed GN
arguments are recorded for both builds. Automatic CQ uses bundled HarfBuzz.

Historical validation of PR #195 against its pre-Script base reports Japanese
and Indic mixed-script timing regressions, an RTL Emoji output repair, and a
baseline timeout on mixed marks. These are useful negative controls: the strict
gate reports them without output exemptions or wider thresholds. New PRs compare
against their own current base, which already includes merged changes. A/A
controls can calibrate a runner via `aa_control: true` and matching revisions;
they must not be mistaken for a PR comparison.

## Platform CQ configuration

Android, macOS and Windows also run an advisory [package size comparison](../size/README.md)
in ordinary build CI on PRs. Growth above 10 KiB warns without failing
CI; unavailable size comparisons are reported separately. Performance runs in
a separate workflow and runner; compiler work does not share its measurement runner.

The workflow reuses Lynx develop's existing runner labels and platform setup:

| Platform | Runner | Execution |
|---|---|---|
| macOS | `lynx-darwin-15.6.1-medium` | CoreText and Skity paired gates |
| iOS | `lynx-darwin-15.6.1-medium` | Two native test apps on one owned simulator |
| Android | `lynx-ubuntu-22.04-physical-medium` | Native Java/JNI host on the runner's AVD |
| Windows | `lynx-windows-2022-large` | Release core compilation and advisory package size; performance temporarily disabled |
| Harmony | `lynx-custom-container` | Two benchmark NAPI libraries built in the Lynx SDK image; no runtime result |

Build checks and performance gates share one job per platform, including one
checkout and dependency/toolchain setup. macOS Debug remains separate from
Release, but the Release library and C API tests reuse one GN directory. The
Metal demo and CPU/golden tests share a Metal-enabled CMake tree. Android demos
build the emulator ABI via `-PabiList=...` under JDK 11, without a retained
Gradle daemon. SDK tools and benchmark packaging use JDK 17. iOS demos use
`iphonesimulator` on the
runner's host architecture. Linux Skia and LVGL configurations remain separate.

Both revisions are checked out serially, then compiled concurrently in isolated
output directories. `--jobs` specifies the **total** Ninja budget (default:
available CPUs, capped at eight), divided between the two builds. A single-job
budget falls back to serial compilation. Even if one build fails, both compiler
workers are joined before cleanup. Packaging, deployment, functional tests and
performance sampling do not overlap with these compilers. The performance workflow exports each platform pair once as a checksummed
portable artifact. Backend/cache measurements use separate runners, reusing
that exact pair without recompilation. A/B measurements are serial on the same
device within each job; different jobs can run concurrently.

macOS `--backend both` writes `config.macos.json`, `config.skity.json`, and
`results/{macos,skity}/`, all referencing one baseline/candidate executable pair.
Single-backend CLI invocations retain `config.json` and `results/`.

PRs that touch only demos still run build checks; performance runs for engine,
backend, benchmark, dependency or workflow changes. The independent
`Lynx Textra Performance` workflow runs without waiting for demos, image
comparisons or package-size checks. Manual dispatch accepts the baseline SHA.

These are fixed workflow jobs: no `TEXTRA_PERF_RUNNERS` or
`TEXTRA_PERF_BUILDERS` repository variables or externally installed builders are
required. `run_platform.py` and the test hosts under `hosts/` are repository-owned.
PR jobs build the exact PR base/head; manual dispatch accepts a full baseline SHA
using the selected workflow ref as the candidate.

`run_platform.py` makes two owned worktrees. It overlays the same benchmark and
host into each and adds an owned root GN group to make the new test target
reachable. Engine sources are unchanged. Both versions use one dependency tree
and matching engine/toolchain `DEPS` inputs and `.gn`; source revision, harness, GN options, host code and
measured artifacts are recorded. Worktrees and owned runtime processes are
cleaned up even on failure.

### iOS

The runner must have Xcode and an available iPhone simulator runtime, as in
Lynx's iOS test jobs. The driver discovers an available runtime/device type and
creates its own simulator; no UDID or production signing credential is required.
Two ad-hoc-signed test apps with run-specific bundle IDs are installed on the same simulator and removed during cleanup. Their Scene
lifecycle supports current iOS runtimes. Requests and responses use app-sandbox
JSON files; transport/activation time is excluded from timing. `--device UDID`
can use an existing simulator for local verification; such a simulator is not
deleted. This is simulator performance, not physical-iPhone performance.
The iOS launch command has a separate 30-second control timeout for the first
SpringBoard launch after boot. Response polling and the outer gate keep their
existing timeouts; launch failures are not retried or exempted.

### Android

The existing Lynx physical Linux *host* runner supplies Android SDK/AVD support;
its `physical` label does not mean a phone device pool. The workflow installs
SDK 35 build tools and NDK 21.1, starts one AVD on an unused owned port, and waits
for `sys.boot_completed`. Both APKs execute on that exact serial; an unrelated
adb device cannot satisfy the boot check. The owned emulator is stopped in an
`always()` cleanup step.

A small framework-only Activity initializes the real Textra Java/JNI runtime
and invokes the same C++ benchmark. Packaging uses SDK `aapt`, `d8`, `zipalign`
and `apksigner`, with an ephemeral test keystore and run-specific application IDs, instead of a second Gradle
project. SDK/NDK/Java classes come from the matching source revision. The native-only Android and Harmony test hosts disable the unused SkShaper
port in both builds (recorded in GN arguments). Android avoids duplicate ICU
wrapper objects in historical GN source sets; the Harmony host explicitly links
the static system-ICU wrapper needed by ArkGraphics. No Appium
server or external builder installation is needed. Android's existing JavaShaper
exposes UTF-16 text units and widths rather than actual font glyph IDs. Its output
signature therefore verifies those units, maps and metrics; a zero missing count
is not proof of Android system-font coverage. `glyph_semantics` records this
scope explicitly.

### Windows

Windows performance checks are temporarily disabled until Skity publishes a
binary SDK. CI does not fetch or compile Skity sources. The Windows job retains
a blocking GN/Ninja x64 Release core compile check (`src:capi`) and the existing
non-blocking package-size comparison. The latter links both revisions' C API
DLLs without a renderer dependency.

The runner supplies VS 2022 BuildTools and the Windows SDK. The workflow exports
the installation paths and uses Python 3.11 with UTF-8 mode for the pinned GN
scripts. Git LFS 3.7.1 and native Windows Habitat 0.3.151 are downloaded with fixed
SHA-256 checksums. The `windows-ci` profile omits the unused legacy CMake download
and contains no Skity source dependency. The manual Windows benchmark code is
retained for future binary SDK integration; it is not invoked by CI.

### Harmony

Use the same pinned `ubuntu24.04-harmony` SDK container as Lynx develop. Both
revisions build the same benchmark NAPI host (`run(request, metadata)`). The job
is explicitly named **build (no runtime measurement)** and emits
`build-only.json` with `performance_measured: false`. It does not claim to be a
Harmony runtime performance gate: Lynx's referenced public CI has no Harmony
device deployment/execution pool. That pool is still needed for measured data.

Local platform invocation:

```sh
python3 test/perf/run_platform.py --platform ios \
  --baseline FULL_BASE_SHA --candidate FULL_HEAD_SHA \
  --output /tmp/textra-ios-performance
```

Use `--platform android` with a booted AVD, `--platform windows` on the Windows
runner, or `--platform harmony` inside the Harmony SDK container. Local iOS and
Android execution can specify `--device` explicitly. A missing SDK, runtime,
font or device fails the job rather than producing a passing performance result.

For an already prepared platform pair:

```sh
python3 test/perf/gate.py --config /path/pair.json --output /path/new-results
```

Configuration example (all paths should be absolute):

```json
{
  "schema": 1,
  "platform": "ios",
  "backend": "ios",
  "baseline": {
    "revision": "1111111111111111111111111111111111111111",
    "command": ["/opt/textra-perf/launch-ios", "--app", "BASE_APP"],
    "artifacts": [{"path": "/path/base-app.zip", "sha256": "ACTUAL_SHA256"}]
  },
  "candidate": {
    "revision": "2222222222222222222222222222222222222222",
    "command": ["/opt/textra-perf/launch-ios", "--app", "HEAD_APP"],
    "artifacts": [{"path": "/path/head-app.zip", "sha256": "ACTUAL_SHA256"}]
  }
}
```

The default adapter protocol consumes one request on stdin and returns exactly
one JSON response on stdout. `protocol: "jsonl"` retains one process per
version/round, sending and receiving one JSON object per line, serially. Use the
executable's `--server` option for this mode. A timed-out host is killed and
restarted for the next case, while that failed case/version is not retried. Native executables take a metadata JSON file as their only argument:
`revision`, `dependencies` (fingerprint of actual shared dependencies/toolchain),
and `benchmark` (`gate.benchmark_digest(harness)` of the current source/header).
Skity metadata also includes `fonts`, the SHA-256 of the ordered font-content
checksum list. Builders must verify the deployed device font bytes against that
list; the macOS builder checks the exact local font artifacts before/after
sampling. macOS device identity is a boot-session fingerprint, unaffected by
hostname/DNS changes.
Those fields are returned from the deployed build metadata, not copied from the
request. Runtime `device`, `os`, `arch`, `backend`, `fonts`, `dependencies` and
`benchmark` identity must match across every response.

Requests include request ID, exact UTF-32 codepoints, case ID/direction/primary
policy, backend, warmups, batches, iterations and mandatory disabled cache.
Responses contain that request ID/case, actual engine revision, runtime identity,
output glyph/missing counts and signature, and shape/cleanup/total microseconds
for each batch. See `shaping_benchmark.cc` and `gate.validate_response` for the
executable protocol. Transport/launch overhead never enters batch timing.

## Validation

```sh
python3 -m unittest discover -s test/perf -p 'test_*.py'
```

Synthetic regression, persistent-host restart, noisy-round, small absolute-change, output-change,
missing-glyph, identity-drift, stale-revision, checksum and timeout scenarios
exercise the gate's decisions. Real platform results must be reported separately
from these synthetic detector tests.

## CPU layout/draw coverage and PR bot

The existing cache-disabled shaping gate remains enabled. `--rendering` adds a
separate CPU bitmap benchmark on the **same pair of executables**. Native and
Skity measurements run in separate jobs; each job compares the two versions
on the same device after both builds finish. No compiler or second benchmark
runs on that measurement runner. Rendering uses
8 paired rounds, 20 warmups and 6 batches of 100 iterations; independent
confirmation uses 16 rounds. The existing shorter shaping-only benchmark keeps
1,000 iterations per batch. Rendering reports record their own iteration count.

| Platform | ShapeCache off | ShapeCache on |
|---|---|---|
| macOS | CoreText, Skity | CoreText |
| iOS Simulator | CoreText, Skity-CoreText | CoreText |
| Android Emulator | Java, Skity | Java |

Each rendering request creates one engine, canvas and drawer outside timing.
Each iteration clears its 384×512 CPU bitmap outside timing, then measures
paragraph/region setup, layout, synchronous draw, and paragraph/region cleanup
plus context reset. Total spans those phases directly; phase medians are never
added to synthesize a total. This is warm-font steady-state rendering, including
paragraph allocation, rather than application frame time, GPU submission or
cold startup. Native cache-on requests warm the ShapeCache before sampling;
Skity and Skity-CoreText are measured only with ShapeCache disabled.

Outside timing, each response validates the shaping signature, laid-out line
geometry and rendered bitmap, including nonblank pixels. Changed output,
execution errors and timeouts fail independently of timing. The rendering gate
uses the same total-time thresholds and independent confirmation policy as the
shaping gate. Separate setup/layout/draw/cleanup/total paired metrics remain in
`rendering/<backend>/<off|on>/report.json`, including original text and both
initial/confirmation evidence. The current manifest is used unchanged by both
revisions and by all backends.

Apple uses the same released Skity XCFramework as the demos. Android uses the
checksummed AAR in `hab.ci/skity.json`, packages its ABI library and fixed font
bytes into both test APKs, and resolves canonical font filenames inside each
app sandbox. The simulator CoreText backends use system fonts. Android builds
record removal of an unsupported old-NDK warning flag and, for historical GN
snapshots, removal of the second identical dynamic ICU wrapper object from the
combined Java/SkShaper link. These adjustments are symmetric and never edit
engine sources or suppress other duplicate symbols.

`report.py` exports small `performance-report-{macos,ios,android}` data artifacts.
`.github/workflows/performance-report.yml` runs trusted default-branch code with
PR comment permission after CI completes. It updates one sticky bot comment per
platform, with folded backend/cache tables showing every text preview, baseline
and candidate phase time, paired percent/absolute total change, slower-pair
count and correctness/regression status. Small slowdowns remain visible even
when they do not meet the gate threshold. Full texts and raw data stay in the
linked CI artifacts. A missing, skipped, stale, malformed or oversized report
is never shown as passing; the publisher also checks whether the measurement
step actually executed. It verifies current PR base/head and run attempt before
updating, supports fork PRs, and never executes artifact code. Timing gates do
not depend on successful bot publication.

The `workflow_run` publisher must exist on the default branch before GitHub can
run it. Before merge, renderer and publisher tests can run locally, but they do
not prove a live bot comment was published with repository permissions.

## Independent build and measurement jobs

`performance.yml` has three build jobs and thirteen measurement scopes: four
cache-off shape scopes and nine layout/draw scopes in the table above. One
portable baseline/current pair per platform is reused by every scope. Archives
record file checksums, full source revisions, architecture, current case digest
and benchmark digest; a mismatch fails before sampling. macOS Skity load paths
are relocated with the bundle. Only font LFS assets are fetched for build jobs;
an unresolved LFS pointer is rejected before packaging.

Mobile hosts accept one request envelope per version and round, then stream one
response per text. With 33 cases and eight paired rounds this reduces foreground
commands from 528 to 16. The native timed operation, warmups, batches, iterations,
thresholds and independent confirmation are unchanged. Each case retains its
request ID, identity and output checks and its own timeout. Missing responses
fail the scope. Cases rotate each round, both versions receive the same order,
and the version order alternates. This changes mobile scheduling from per-case
A/B interleaving to whole-round A/B interleaving; A/A calibration must check
noise before interpreting new timing deltas. macOS retains per-case pairing.

Small `performance-shard-*` artifacts contain final reports; `performance-evidence-*`
retain raw samples, request/response logs and independent confirmation. Build
artifacts retain the exact measured binaries/apps. Aggregation never treats a
missing scope as a pass. The PR bot additionally checks the specific completed
backend/cache job and measurement step against GitHub's job API, so one measured
backend cannot validate a skipped sibling.

## Runner and color-font compatibility

Apple jobs use the runner's existing Python (3.9 or newer), avoiding the
privileged framework/symlink installation performed by setup-python on these
self-hosted machines. Linux jobs explicitly provision Python; the protocol
job also provisions Node.js for report tests.

Android Skity uses the pinned CBDT/CBLC Noto Color Emoji in
`fonts.android-emoji.lock.json`. The released Skity SDK produces unstable
COLRv1 emoji bitmap pixels on Android even when shaping and line geometry are
stable. The benchmark retains the emoji/RTL-emoji texts and exact pixel
comparison using the compatible color font; it does not validate COLRv1
rendering. This is a benchmark font change, not a production renderer fix.
Shaping, geometry and pixel signatures are recorded separately alongside the
combined signature to distinguish these failures. Historical results using
the previous font must not be compared directly to this benchmark version.
