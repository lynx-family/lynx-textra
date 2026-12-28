# iOS first text frame

Build the same harness against two Textra checkouts on an Apple Silicon Mac.
Run with an arm64 iOS simulator booted. Both trees need their GN build tools
and dependencies. Use a dedicated output directory for each engine.

```sh
harness="$PWD/test/perf/ios_first_frame"
(cd "$MAIN_CHECKOUT" && bash "$harness/build.sh" /tmp/textra-main)
bash "$harness/build.sh" /tmp/textra-candidate
python3 "$harness/run.py" /tmp/textra-main /tmp/textra-candidate > /tmp/first.txt
python3 "$harness/run.py" /tmp/textra-main /tmp/textra-candidate --cold > /tmp/cold.txt
```

Each sample starts a fresh simulator process with one engine. Use `--cold` to
measure the first layout and draw without calling preload or rendering a seed.
System caches can persist across process launches.

In the default mode, the harness calls
`textra_text_layout_preload(TEXTRA_RENDERING_BACKEND_IOS)`. The optimized
backend resolves nine system font weights and four fallbacks per weight
synchronously. Older builds may defer this work until layout. Both engines
then lay out and draw the same fixed multilingual seed in regular 16 pt on
the measurement thread. The harness destroys the seed engine, clears the
shared Textra shape cache and resets the bitmap before measuring the target.
No app startup hook is installed.

The target uses a fresh Textra iOS backend with an empty, enabled shape cache,
or TextKit 1 with a new text storage, layout manager and zero-padding container.
Only text and direction come from cases.json. No custom primary font is loaded.
Each engine keeps its default wrapping behavior. Textra uses overflow wrap
anywhere and TextKit uses word wrapping, so line counts can differ.
Rendering uses a preallocated 384 × 512 point RGB bitmap at 1×.

Raw rows contain engine, warmup, case ID, init, setup, layout, draw, first_layout,
total, line count, line geometry hash and pixel hash. Times are microseconds.
The summary reports each metric's median separately. Compare first_layout
through completed layout, including initialization and setup. TextKit may
do layout while assigning attributed text. Total is measured through the
first CGContext flush, including first_layout. It excludes warmup, target
cleanup, process launch, JSON input, bitmap creation and signature checks.
Compare Textra geometry and pixels against the baseline. TextKit can differ
in line breaking and font choice, and has no geometry hash.
