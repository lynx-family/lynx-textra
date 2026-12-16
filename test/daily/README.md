# Daily SDK packages and performance

`.github/workflows/daily.yml` runs at **01:00 Asia/Shanghai** (`0 17 * * *` UTC),
and can also be run manually. It has no pull-request trigger and creates no PR
merge gate. PR #213 reports the existing ShapeText CI independently.

## Stage 1: immutable SDK prerelease

Resolve `main` once and use that exact SHA for all four SDK builds. If it matches
the latest complete Daily, skip all builds and create no release. The first Daily
packages current `main`; its measurements establish the first baseline without
comparing the parent commit. The first C API Daily also establishes a baseline
when the previous host measured the removed C++ API.

Upload a GitHub prerelease tagged `v0.0.1-daily.YYYYMMDD.g<12-character SHA>`:

| SDK archive | Payload |
|---|---|
| `sdk-ios.tar.gz` | Static XCFramework, device and simulator, minimum iOS 12 |
| `sdk-android.tar.gz` | Release AAR: armeabi-v7a, arm64-v8a, x86 |
| `sdk-harmony.tar.gz` | Release HAR; packaging only |
| `sdk-macos.tar.gz` | Universal arm64/x86_64 Release dylib |

Android, iOS and Harmony use the same SDK build entry point as prereleases.
Daily keeps the date/SHA GitHub tag and records the `-SNAPSHOT` package version
in `sdk.json` and the Harmony HAR descriptor. macOS builds its universal dylib
in the Daily job.

The macOS build and archive assembly are shared with the regular Release and
prerelease workflows through `tools/ios_tools/package_release_sdk.py`.

All SDK archives contain public headers, license and `sdk.json` identifying the
source. Runtime platforms also upload `performance-<platform>.tar.gz`, containing
an SDK-linked test host, text manifest, font licenses and checksummed metadata.
Hosts use the public Textra C API. The iOS host builds the optional Skity-CoreText
adapter against the installed SDK headers. Android packages the
actual AAR's Java classes and native libraries; iOS links the exact static SDK
slice; macOS copies the dylib byte for byte. `host.json` records those SDK hashes.
The separate harness checkout is pinned to the workflow commit so tooling is
stable even if `main` advances after preparation.

Upload per-platform checksums after their assets, then upload
`daily-manifest.json` **last**, only after all four SDKs and three hosts exist.
An incomplete release never becomes a baseline. Complete platform assets are
restored on retry; immutable existing assets are never replaced by a rebuild.
If a run dies in the middle of an asset upload without its completion marker,
a byte-conflicting retry fails explicitly rather than replacing released bytes.

This workflow has no Maven/Specs/OHPM publishing command or registry credentials.
The ordinary release workflows exclude Daily tags, and the common publication
policy refuses Daily tags even if a Daily prerelease is later promoted to stable.

## Stage 2: compare downloaded packages

After the runtime builds finish, each platform downloads its SDK and archived
host using the complete manifest or its own platform checksum file. All
archive/file/SDK hashes are verified. A missing platform fails its own job
without suppressing reports from the others. Harmony packaging does not block
measurements. Only a complete previous Daily can be used for comparison.
No SDK, engine object or previous source revision is compiled in stage 2.
Use one long serial job per platform, with the two versions alternating each
round on the same runner and the same owned emulator/simulator.

| Platform | Native backend | Native ShapeCache | Self rendering backend | ShapeCache |
|---|---|---|---|---|
| macOS arm64 | CoreText | off, on | Skity | off |
| iOS arm64 simulator | CoreText | off, on | Skity-CoreText | off |
| Android x86 emulator | Java | off, on | Skity | off |

Each job runs **35 texts × 3 scopes = 105 configurations**; all platforms total
**315**. macOS Skity-CoreText is excluded. Harmony has no runtime measurements.
Apple native/CoreText uses the runner's system fonts. Skity uses fixed file fonts,
including the repository's COLRv1 emoji font on macOS and Android.
Comparisons are within a platform only. A changed contract, architecture, renderer or font
set makes the comparison unavailable instead of silently accepting incompatible
measurements. Each host metadata identity is verified on every response.

CPU bitmap rendering is synchronous (384 × 512, font size 16), not GPU/display
frame timing. Each frame reports these directly timed phases:

- **setup**: paragraph creation, style application, text insertion and layout-region creation.
- **layout**: the public layout call, including shaping/cache lookup.
- **draw**: line check and drawing to the CPU bitmap.
- **cleanup**: paragraph/region destruction and context reset.
- **total**: one clock interval spanning all four phases; bitmap clear, process
  startup, font setup, IPC and output signatures are outside that interval.

Use 20 warmup frames, then 6 batches of 100 frames per request, across 8 paired
rounds. Compare paired medians; a total regression needs >5%, >1 microsecond and
at least 7/8 slower pairs. Only timing-only regressions trigger one independent
16-round confirmation over the complete text manifest. Do not pool the two
stages. Geometry/pixel changes, missing/invalid samples, unstable output or
transport timeouts fail explicitly with no timing retry to obtain a pass.
Nonblank pixel and line-geometry signatures are captured outside timing and
checked for repeat stability and baseline equality. These signatures are a
correctness guard, not visual approval or proof of glyph coverage.

Reports include every case's layout/draw/cleanup/total difference (setup is also
in JSON), and retain raw samples as Actions artifacts. Per-platform Markdown/JSON
are uploaded to the current prerelease with run/attempt-specific names, and the
release description links the full run. First-Daily reports show current timing
only. Failed measurements keep the already-built SDK assets available and mark
the Daily run/report as failed; missing jobs are reported as unavailable.

## Text manifest

The exact strings are in [`../perf/cases.json`](../perf/cases.json). The shared
first Daily with the two mixed-mark cases records a new reference because
the previous 33-case package lacks their fonts. Subsequent runs compare
the same 35 texts. The 35-case manifest covers single scripts, mixed scripts, emoji/ZWJ sequences,
combining symbols, RTL and alternate Han-primary fallback:

| Case | Preview |
|---|---|
| `ascii-short` | The quick brown fox jumps over the lazy dog. |
| `ascii-long` | The quick brown fox jumps over the lazy dog. The qui |
| `Han` | 中文字体排版性能测试，中文字体排版性能测试，中文字体排版性能测试，中文字体排版性能测试，中文字体排版性能 |
| `Arabic` | مرحبا بالعالم مرحبا بالعالم مرحبا بالعالم مرحبا بالع |
| `Thai` | ภาษาไทย ภาษาไทย ภาษาไทย ภาษาไทย ภาษาไทย ภาษาไทย ภาษา |
| `Latin-Han` | Hello 中文 Hello 中文 Hello 中文 Hello 中文 Hello 中文 Hello 中 |
| `mixed-scripts` | Hello 中文 مرحبا ภาษาไทย Hello 中文 مرحبا ภาษาไทย Hello  |
| `emoji` | 😀🏳️‍🌈1️⃣😀🏳️‍🌈1️⃣😀🏳️‍🌈1️⃣😀🏳️‍🌈1️⃣ |
| `RTL-emoji-mixed` | A🏳️‍🌈اA🏳️‍🌈اA🏳️‍🌈اA🏳️‍🌈ا |
| `unknown-Tamil` | தமிழ் தமிழ் தமிழ் தமிழ் தமிழ் தமிழ் தமிழ் தமிழ்  |
| `special-marks` | এۣۖิ꧔ |
| `Latin-Han-tight` | Hello中文Hello中文Hello中文Hello中文Hello中文Hello中文Hello中文Hel |
| `Latin-Han-long-runs` | Hello Hello Hello Hello Hello Hello Hello Hello 中文中文 |
| `Han-basic` | 中文字体排版性能测试中文字体排版性能测试中文字体排版性能测试中文字体排版性能测试中文字体排版性能测试中文 |
| `Han-covered-primary` | 中文字体排版性能测试中文字体排版性能测试中文字体排版性能测试中文字体排版性能测试中文字体排版性能测试中文 |
| `Latin-accented` | Café déjà vu naïve Straße résumé Café déjà vu naïve  |
| `Latin-combining` | Café Ångström ñ Café Ångström ñ Café Ångst |
| `Greek` | Ελληνικό κείμενο για δοκιμή Ελληνικό κείμενο για δοκ |
| `Cyrillic` | Проверка русского текста Проверка русского текста Пр |
| `Hebrew` | שלום עולם בדיקת טקסט שלום עולם בדיקת טקסט שלום עולם  |
| `Bengali` | বাংলা ভাষার পরীক্ষা বাংলা ভাষার পরীক্ষা বাংলা ভাষার  |
| `Devanagari` | हिन्दी भाषा का परीक्षण हिन्दी भाषा का परीक्षण हिन्दी |
| `Japanese` | 日本語のテキストとカタカナ、ひらがな。日本語のテキストとカタカナ、ひらがな。日本語のテキストとカタカナ、 |
| `Hangul` | 한국어 텍스트 성능 테스트 한국어 텍스트 성능 테스트 한국어 텍스트 성능 테스트 한국어 텍스트 |
| `Javanese` | ꦧꦱꦗꦮ ꦲꦤꦕꦫꦏ ꦧꦱꦗꦮ ꦲꦤꦕꦫꦏ ꦧꦱꦗꦮ ꦲꦤꦕꦫꦏ ꦧꦱꦗꦮ ꦲꦤꦕꦫꦏ  |
| `Latin-Arabic-RTL` | Hello مرحبا world بالعالم Hello مرحبا world بالعالم  |
| `Arabic-Thai-alternating` | مرحباภาษาไทยمرحباภาษาไทย مرحباภาษาไทยمرحباภาษาไทย مر |
| `Devanagari-Bengali` | हिन्दीবাংলাहिन्दीবাংলা हिन्दीবাংলাहिन्दीবাংলা हिन्दी |
| `Kana-alternating` | ひらがなカタカナひらがなカタカナひらがなカタカナひらがなカタカナひらがなカタカナひらがなカタカナひらがな |
| `Kana-combining` | がガぱパぎギがガぱパぎギがガぱパぎギがガぱパぎギがガぱパぎギが |
| `Japanese-halfwidth` | 日本語ｶﾀｶﾅひらがなガギグ。日本語ｶﾀｶﾅひらがなガギグ。日本語ｶﾀｶﾅひらがなガギグ。日本語ｶﾀｶﾅ |
| `Kana-punctuation` | カタカナ、ひらがな。（カナ）かな！カタカナ、ひらがな。（カナ）かな！カタカナ、ひらがな。（カナ）かな！カ |
| `Japanese-Latin` | 日本語HelloひらがなABCカタカナ123。日本語HelloひらがなABCカタカナ123。日本語Hel |
| `Vai-Lao-Balinese-Han` | ꕥ᭄້兜兜... |
| `Runic-Tibetan-Sundanese-Han` | ᚠ᮫ི兜兜... |

## Local validation

```sh
python3 -m unittest discover -s test/perf -p 'test_daily.py'
python3 -m unittest discover -s test/ios_tools
```

Build one SDK with `test/daily/build_sdk.py`, then use `package.py` to archive its
public-API host. Set `TEXTRA_SOURCE_ROOT` when the pinned SDK source is in a
separate checkout. `compare.py` consumes only downloaded SDK/host archives in
`candidate/` and (when available) `baseline/`, plus the candidate manifest or
platform checksum file and any baseline manifest.
There is intentionally no fallback to source compilation or an older successful
performance result when the published package cannot be tested.
