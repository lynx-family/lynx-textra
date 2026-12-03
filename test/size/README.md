# Advisory package size comparison

Every PR handled by `ci.yml` runs this after performance measurement in the
Android, macOS and Windows jobs. It shares the already downloaded dependencies;
it does not run on a device. Baseline and candidate are exact PR base/head SHAs.
CI builds the candidate Release artifacts once before consuming them in ordinary
validation. Android Release demos use that exact all-ABI AAR through
`-PtextraReleaseAar`; the Skity Debug demo still builds its Debug dependency.
macOS runs the host C API tests alongside the measured Release library in the
same GN output, sharing core object files. Both macOS architectures are built.
Windows links the measured DLL as its normal Release core check.
The later size step rehashes this same-job candidate output and only compiles
the baseline. Its manifest checks revision, platform, builder contract and CI
run/attempt/job identity. Missing or altered output is unavailable, never a
silent fallback rebuild. Standalone invocations without `--candidate-build`
still build both revisions concurrently with a shared job budget.
Android also bounds CMake's Ninja compile/link pools and Gradle workers.

The check warns when `candidate - baseline > 10,240 bytes` (10 KiB), with no
percentage threshold. Equal size, reductions and exactly 10 KiB do not warn.
Growth warnings return success. The build/report/upload steps use
`continue-on-error`, so unavailable measurements also do not fail ordinary CI.
Such errors are explicitly reported as unavailable, never as a size pass.
Shared candidate builds and tests still fail normally; comparison remains advisory.

| Platform | Artifacts measured |
|---|---|
| Android | Actual Release AAR compressed file bytes and each uncompressed `jni/<abi>/*.so`; requires arm64-v8a, armeabi-v7a and x86 Textra libraries |
| macOS | Release `liblynxtextra.dylib`, separately for arm64 and x64, stripped with `xcrun strip -S -x` |
| Windows | Release x64 `lynxtextra.dll`, without PDB/debug files or benchmark code |

Windows currently has no published SDK DLL target. A measurement-only adapter
links `src:capi` and the bidi implementation, using a `.def` generated from each
revision's own public C API declarations. It retains the complete C API instead
of depending on which functions a demo/benchmark calls. This is a native-library
size measurement, not the size of a Windows installer or released SDK package.
The same adapter is supplied to both revisions; production source is unchanged.

Android builds the existing release packaging configuration with JDK 11 and
the repository's pinned SDK/NDK configuration. External dependencies included
in the AAR are reported too. Neither the emulator ABI nor `libperf_host.so`
defines the package size. macOS and Windows measure library file bytes, without
ZIP compression, external Skity libraries or fonts. Different platforms and
architectures have independent thresholds, not a summed cross-platform budget.
macOS uses the bundled libc++ configuration, matching the paired performance
build and preserving the repository's deployment target on newer Apple SDKs.
As in the performance builder, narrow historical compiler diagnostics remain
warnings in both native builds; these flags do not change code generation and
are recorded with the GN arguments. Candidate host core compilation keeps strict
diagnostics; compatibility exceptions apply to third-party dependencies.

Dependency-changing comparisons reject unequal `DEPS`/`.gn` instead of silently
building the baseline with the wrong dependency set. Configurations, report
JSON, Markdown summary and final libraries/AARs are retained for 14 days.

```sh
python3 test/size/run.py --platform macos \
  --baseline FULL_BASE_SHA --candidate FULL_HEAD_SHA \
  --output /tmp/textra-size-macos
python3 -m unittest discover -s test/size -p 'test_*.py'
```

## Pull request bot report

`Package Size Report` listens for completed `Lynx Textra CI` pull-request runs.
The three jobs upload small `package-size-report-{platform}` JSON artifacts in
addition to the existing diagnostic binaries. A default-branch script validates
and aggregates those files, recomputes deltas and the 10 KiB advisory threshold,
and updates one `github-actions[bot]` comment marked `textra-size-report`.
Missing, invalid or failed platform results are shown as **unavailable**; a
failed CI run can still publish available measurements. Cancelled and superseded
heads are skipped, as are older runs/attempts than the existing comment.

Only the publisher receives `actions: read` and `pull-requests: write`. It resolves
the open PR from trusted run metadata and checks its current head/base, never
executes artifact contents, and uses the default-branch implementation with
checkout credentials disabled. No PAT or separate bot service is needed.
The workflow must first be merged into the default branch before GitHub can
trigger it. After merge, validate a fork PR, a new push, a rerun, and a partial
platform failure. iOS package sizes are not currently measured by this harness.

Publisher protocol tests: `node --test test/size/test_comment.cjs`.


## Shared candidate build

```sh
python3 test/size/run.py --platform macos --prepare-candidate \
  --candidate FULL_HEAD_SHA --output /tmp/textra-release-macos
python3 test/size/run.py --platform macos \
  --baseline FULL_BASE_SHA --candidate FULL_HEAD_SHA \
  --candidate-build /tmp/textra-release-macos --output /tmp/textra-size-macos
```

This handoff intentionally accepts only same-job output. It does not introduce
cross-run baseline caching: baseline builds still use the exact base SHA and
shared dependency checks. Debug, CMake renderer tests and performance harness
builds remain separate where their configuration or linked targets differ.
