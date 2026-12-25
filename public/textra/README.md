# Rendering backend contract

C and C++ share the numeric identifiers in `textra/textra_types.h`.
`RenderingBackend` selects the shaping pipeline and identifies the expected
font/canvas compatibility contract. The private C platform factories construct built-in native instances or per-instance callback
adapters. Zero in construction options selects the compiled native default;
explicit backend enum values remain concrete platform identifiers.

| C constant suffix / C++ value | Canvas / font adapters | Shaping implementation |
| --- | --- | --- |
| `ANDROID` / `kAndroid` | Java | JavaShaper |
| `IOS` / `kIOS` | CoreGraphics / CoreText | ShaperCoreText |
| `MACOS` / `kMacOS` | CoreGraphics / CoreText | ShaperCoreText |
| `OHOS` / `kOHOS` | ArkGraphics | ShaperArkGraphics |
| `LVGL` / `kLVGL` | LVGL | LVGLShaper |
| `SKIA` / `kSkia` | Skia | ShaperSkShaper / HarfBuzz |
| `SKITY` / `kSkity` | Skity | ShaperSkShaper / HarfBuzz |
| `IOS_SELF_RENDERING` / `kIOSSelfRendering` | CoreGraphics / CoreText | ShaperCoreTextSelfRendering |
| `MACOS_SELF_RENDERING` / `kMacOSSelfRendering` | CoreGraphics / CoreText | ShaperCoreTextSelfRendering |
| `SKITY_CORETEXT` / `kSkityCoreText` | Skity / SkityFontManagerCoreText | ShaperCoreTextSelfRendering |

C constants have the prefix `TEXTRA_RENDERING_BACKEND_`. All values are explicit
32-bit integers. C++ enum values reference those same definitions. Other C enum-like
types use the corresponding C++ enum's width and numeric values (typically
`uint8_t`). They remain C11-compatible integer typedefs with explicit constants;
the implementation checks every shared value and width at compile time.
Published widths and numbers must not be changed or reused.

Set `backend` explicitly for self-rendering. Native construction and layout
options may use zero to select the compiled native platform. The four font
sources must match the layout backend, including the native/self-rendering
variants. Creation and layout report detected backend mismatches through
`TEXTRA_STATUS_BACKEND_MISMATCH`; an unavailable combination returns
`TEXTRA_STATUS_UNSUPPORTED`. During drawing, both C and C++ callers are
responsible for supplying a canvas compatible with all font and layout resources.
`Canvas`, `FontManager` and `Typeface` are C++ aliases of the C records
`textra_canvas_t`, `textra_font_manager_t` and `textra_typeface_t`. They have no
C++ implementation object or forwarding methods. Typeface/manager ownership
uses C ref/unref; C++ shared pointers only release those C references. Metrics
and font-data caches are implemented in C. Matched typefaces retain their manager
so callback userdata remains alive after the layout owner is released.
LayoutDrawer and font matching call the C callback tables directly. The old
`i_canvas_helper.h`, `i_font_manager.h` and `i_typeface_helper.h` are removed.

The private C `IsRenderingBackendAvailable` function checks compiled capabilities;
`TextLayout::Preload` additionally checks runtime shaping dependencies. Skia and
Skity do not silently switch to CoreText or platform shaping if HarfBuzz is
unavailable. Shaping cache entries are separated by rendering backend.

## Self-rendering selection (ABI 1.0)

`textra_get_self_rendering_backend(preferred)` selects a host-drawn shaping backend. Pass `SKIA` or `SKITY` to prefer
SkShaper when compiled, with CoreText self-rendering as the fallback. Other
inputs and builds with neither implementation return `INVALID`. This query
checks compiled capabilities, not runtime HarfBuzz availability. Hosts supply
compatible drawing/font adapters, including CoreText font access for the
fallback, and use the returned backend consistently across layout and adapters.
Explicit backend factories do not apply this selection automatically.

## Internal platform factories

`src/ports/platform_helper.c` implements backend selection and native resource
factories using C records and C reference ownership. Platform SDK bridges in
`src/ports/native/{ios,mac,java,ark_graphics,lvgl}` expose C-linkage entrypoints;
their SDK implementation remains private. Internal C++ callers adopt the returned
C references using the existing resource owners. `TextLayout::Create` handles
construction of the internal C++ layout object separately.

Public callers use the C API and the separate Skia/Skity SDK adapters. Canvas
records remain caller-owned; `textra_native_canvas_callbacks_initialize` fills
native callbacks without allocating an engine canvas handle. The private
`CreatePlatformCanvas` convenience used by legacy demos allocates a record that
must be released through `DestroyPlatformCanvas`.

Skity/Skia helpers expose free factories such as `CreateSkityCanvas` and
`CreateSkityFontManager`; callers no longer subclass backend helpers. Skity
factories use the C callbacks in `platform/skity_common` directly. Existing
C++ Canvas/Typeface inputs cross only the SDK-provided temporary native-handle
bridge; its canvas wrapper borrows the original canvas and must be destroyed
before that canvas. Explicit C FontManager handles remain borrowed. CoreText
factory signatures are retained with TODOs and return null until the required
CTFontRef export is available.
Explicit unavailable platforms return null. Options overloads accept the same
pure C callback records used by the C API.

C API initialization uses a single set of owner operations:

- `textra_text_layout_create` takes up to four `textra_font_manager_options_t` records.
- `textra_font_descriptor_set_typeface` takes `textra_typeface_options_t`.
- `textra_layout_drawer_create` borrows a caller-owned `textra_canvas_t` through `canvas`.

For font records, null callback tables select the built-in native implementation.
For canvas records, initialize the native callbacks explicitly before creating a drawer.
Set backend to zero for the compiled platform or a concrete native backend.
For SKIA, SKITY or SKITY_CORETEXT, set the explicit backend and supply the
matching callback tables and opaque objects. Unsupported combinations return
`TEXTRA_STATUS_UNSUPPORTED`. There is no provider registration or type registry.
Provider state is released by its callback table's `destroy` function; drawing
targets keep their documented borrowed or retained ownership.

Native layouts can omit all font sources; the engine installs a default native
manager. Callback rendering backends require an explicit default manager.
Optional sources are searched dynamic > asset > test > default. All sources use
the layout backend; manager records have no backend or flags. Default family and
fallback policy are configured on the layout, which also exposes font-cache
clearing. No FontCollection handle is public.
Skia/Skity SDK headers and libraries remain host dependencies.

Android initialization calls `textra_android_runtime_initialize(env)` from an
application JNI context. This delegates to the original TTText initialization.
Its canvas adapter binds the existing JavaCanvasHelper drawing buffer to the
supplied target and replays through the original Java decoder. No second Java
font manager or C-only drawing protocol is needed.

Native canvas input is Android Canvas jobject (retained), CGContextRef (borrowed)
or OH_Drawing_Canvas* / LVGL lv_layer_t* (borrowed). CoreText retains imported CTFontRef; Android
registers imported android.graphics.Typeface jobject with the original manager.
OHOS preserves the original borrowed OH_Drawing_Font contract: keep that font
alive until all dependent styles, layouts and caches have been released.

ABI 1.0 uses layout font-source options rather than public collection handles.
Backend numbers and callback table layouts are unchanged.
All public C headers compile as C11 without platform SDK dependencies.

```c
textra_font_manager_options_t manager = {0};
manager.struct_size = sizeof(manager);
textra_text_layout_options_t layout_options = {0};
layout_options.struct_size = sizeof(layout_options);
layout_options.default_font_manager = &manager;
textra_text_layout_t* layout = NULL;
textra_status_t status = textra_text_layout_create(&layout_options, &layout);
/* Check status before use. */
textra_canvas_t canvas = {0};
canvas.struct_size = sizeof(canvas);
canvas.native_canvas = cg_context;
status = textra_native_canvas_callbacks_initialize(&canvas);
/* Check status before creating the drawer. */
textra_layout_drawer_options_t options = {0};
options.struct_size = sizeof(options);
options.canvas = &canvas;
textra_layout_drawer_t* drawer = NULL;
status = textra_layout_drawer_create(&options, &drawer);
/* Check status before use. CGContext remains borrowed until drawer destruction. */
textra_layout_drawer_destroy(drawer);
if (canvas.callbacks->destroy)
  canvas.callbacks->destroy(canvas.native_canvas);
textra_text_layout_destroy(layout);
```

## OpenType font features (ABI 1.0)

`textra_font_descriptor_set_font_features` replaces the descriptor's feature
list with a deep copy. A feature contains exactly four printable ASCII tag
bytes and an `int32_t` value; tags are not NUL-terminated. Order, duplicate tags
and signed values remain ordered in the C descriptor's `features` array.
The frozen eight-byte element layout will not be extended in place.

```c
textra_font_feature_t features[] = {
    {{'l', 'i', 'g', 'a'}, 0},
    {{'c', 'v', '0', '1'}, 2},
};
textra_font_descriptor_set_font_features(descriptor, features, 2);
textra_style_set_font_descriptor(style, descriptor);

uint32_t count = 0;
textra_font_descriptor_get_font_feature_count(descriptor, &count);
textra_font_feature_t feature;
textra_font_descriptor_get_font_feature(descriptor, 0, &feature);

/* Restore defaults; apply the descriptor again to update an existing style. */
textra_font_descriptor_set_font_features(descriptor, NULL, 0);
textra_style_set_font_descriptor(style, descriptor);
```

Check each returned status in application code. Invalid tags or NULL with a
nonzero count leave the descriptor unchanged; an invalid read index returns
`OUT_OF_RANGE` without writing the output. Clones and styles retain independent
copies. Setting a style snapshots the descriptor, so later descriptor edits do
not mutate existing paragraphs or layout results.

Settings use the same font matching and shaping cache keys as C++. Actual tag
support depends on the selected backend and font. CoreText, Android Java and
OHOS forward settings through their native paths; the current HarfBuzz and LVGL
paths do not consume this list, matching their C++ behavior. Unsupported tags
are not emulated by the C wrapper.

## Paragraph style queries

Both APIs query layout attributes from the appended run and paint attributes
from the current style ranges, including edits and save/restore. Run ranges are
half-open. An explicit empty shadow list clears inherited shadows in both APIs.
Restoring an empty style stack is a no-op; the C API returns OK and preserves
the existing layout state. C API style getters still return owned copies.

## Cached continuation positions

After successful general layout, `textra_text_context_save_position` returns an
owned, immutable position. It preserves the exact continuation state, including
control runs that have no character offset. The token borrows its paragraph and
engine, and is independent of the context and region. Callers keep the paragraph
and engine alive and the paragraph unchanged whenever reusing the token.
Single-line layout does not support continuation positions.

`textra_text_context_restore_position` restores into the original context or
another context with identical features. Restoring binds that context to the
saved paragraph and engine, resets its layout bottom to zero, and leaves the
cached position unchanged. Call `textra_text_context_set_layout_bottom` after
restoring to override the bottom. Layout appends to its destination region;
use a new or cleared region to replace output. Existing regions remain valid.

```c
textra_layout_position_t* position = NULL;
/* Check each status before proceeding. */
textra_text_context_save_position(context, &position);
textra_text_context_restore_position(context, position);
textra_text_layout_layout(layout, paragraph, region, context, &flow);
/* The same position can be restored again for another layout attempt. */
textra_layout_position_destroy(position);
```

Paragraph edits are not versioned or locked by regions, contexts or positions.
The caller discards affected results and continuation state before changing a
paragraph. Restoring checks the current engine/features binding and layout
validity; a mismatch returns `INVALID_STATE` without changing the destination
context. Returning to a compatible binding permits reuse of an unchanged
paragraph's cached position. The token itself may be destroyed independently
and does not extend the lifetime of its borrowed paragraph or engine.

Resetting a context clears its borrowed continuation references, leaving
external positions and layout results intact. Features may change after reset;
old results do not read the context's current features. Layout/draw callbacks
must not reenter layout, mutate its inputs or save/restore positions.

## ABI and ownership

All callback tables use `TEXTRA_ABI_VERSION`, packed as `(major << 16) | minor`.
The current ABI is **1.0**. The engine reports its version through
`textra_get_abi_version_major/minor`. Set the table version using the caller's
headers. A missing or zero version is invalid. A different major or a newer
minor is unsupported. For example, a 1.1 engine accepts 1.0 callbacks, but a
1.0 engine rejects 1.1 callbacks. This rule applies to callback tables only.
New symbols still require a library that exports them.

Within a major, append only optional fields beyond the previous published
size. Supply all required callbacks. Only complete fields within `struct_size`
are available. Missing optional callbacks use their documented defaults.
Font-manager/typeface tables are copied and can be stack-local. Canvas tables
are borrowed and must outlive every drawer. Individual canvas slots can be NULL
(no-op). Sized glyph operations live in the Typeface table's nested
`font_callbacks`. Its optional `em_height` defaults to font metrics. Providers
without a distinct native font may omit `create_font` and must leave the sized
font destroy callback NULL.
Append optional callback fields without changing published field signatures.
Drawing views, array elements and construction options are frozen records; use
new record types/functions for incompatible extensions.

On successful layout creation, one reference per configured manager is adopted;
on failure none are adopted, even if another slot was already initialized. Reusing
an owned manager across layouts or slots requires separately acquired references.
Configuration records and callback tables may be released after creation, but
userdata and callback code must outlive every dependent result/cache.
On successful construction, the adapter owns the opaque object and calls its
destroy callback exactly once after its final reference is released.
Reference increments are internal for owned font, style and callback resources.
Paragraphs retain copied style/typeface/delegate resources but borrow their
shaping engine. Regions own their lines and borrow contributing paragraphs and
engines; contexts and position tokens also borrow those objects. The caller keeps
them alive and unchanged while querying/drawing results or using continuation
state. Clear/destroy regions and reset/destroy contexts before releasing their
paragraphs; destroy shaped paragraphs before their engines. Cached position
tokens do not keep either object alive and must not be reused after either is
destroyed. `textra_text_line_get_paragraph` explicitly returns an owned reference
to a still-live contributing paragraph; release that reference normally.
No public retain functions are declared or exported. Each returned owned handle
is released once by its caller. Failure leaves the object with the caller.
A matching callback returns one owned native face, or NULL for no match. The
face is released through the copied Typeface
destroy callback. Font bytes and native font outputs are borrowed until the
face is destroyed; Canvas paint/path/text/array inputs are call-borrowed.
Inline-object drawing uses `textra_run_callbacks_t.draw`; Canvas does not expose
separate run-delegate or background-delegate callbacks.

Userdata is borrowed. The host must keep it and the callback module alive for
all dependent objects, including fonts used by layout results or retained in
shaping caches. Clear caches when releasing the final host resources. There is no
implicit global userdata ownership or unregister-time cleanup. Mutable native
instances require external synchronization. Callbacks are synchronous and must
not throw C++ exceptions.

The host supplies callback tables and uses LayoutDrawer to render. Engine font
matching and glyph/advance/bounds queries call the C tables directly. C resource
functions handle ref/unref, native-token import/export, bounded table reads, and
cached metrics/data access; there is no intermediate C++ provider object. Font
metrics/em-height and data caches, font style and engine-assigned IDs retain
their existing behavior. Callback failures are not translated into a separate
C error channel. Platform factory initialization failures return their status.
Existing unsupported platform methods remain unsupported.

Callback rendering backends require a compatible `default_font_manager` in the
layout options; optional sources are never silently promoted to the default.
Native layouts construct their default manager through the private C platform factory. Callers
provide valid construction options and compatible callback objects/SDK builds.

## Private host rendering adapters

`public/textra/platform/` contains private SDK adapter headers for explicit
host use. These are packaged as private headers, not exported core C ABI headers. The separate Skity+CoreText directory supports both iOS and macOS;
LVGL uses its original C++ implementations inside the engine. There are no duplicate native-platform C
canvas/font/typeface implementations. The core does not link Skia or Skity.

Host `*_callbacks_initialize` adapters fill callback records without creating
private engine resource objects. Skity uses C11 header-only implementations; Skia is header-only for C++17
hosts and requires the Skia C++ SDK. No adapter source or implementation macro
is required. Exported core C ABI headers do not include these SDK adapters. CMake/GN targets and direct-source
integration are described in the [host build guide](/public/textra/platform/README.md).
Returned tables have static lifetime. Before successful owner
initialization, the host owns the native wrapper and releases it on failure.
The standalone self-render demo borrows its records and clears shaped-font
caches before releasing the native objects.

SKITY_CORETEXT uses the built-in CoreText self-render shaper. The pinned Skity
alpha.7 SDK lacks typeface-to-CTFontRef export, so its full font bridge returns
`TEXTRA_STATUS_UNSUPPORTED`; canvas callbacks remain available. Ordinary SKIA/SKITY use HarfBuzz and
require the font data, glyph and metrics callbacks needed by that shaper.
SDK dependencies and required graphics libraries belong to the host.

Skity Canvas initializers (`textra_skity_canvas_callbacks_initialize` and the
`textra_skity_coretext_` variant) update one options record in
place. Set `struct_size` and `native_canvas` to the borrowed `skity_canvas`;
the initializer fills its fixed backend and callback table, preserves userdata
and the native pointer, and allocates no wrapper. Canvas destruction is a no-op;
the host keeps the native Canvas alive until all drawers using it are destroyed.
All platform initializers now take one mutable options record. Set struct_size,
the native input and optional userdata; the function fills its fixed backend
and callback tables. Failure leaves the input unchanged. Initializers that own
state or references reject a non-null callbacks field to prevent initializing
an owned record twice. FontManager inputs also require typeface_callbacks=NULL.

Skia Canvas also borrows the original pointer without a wrapper. Skia FontManager
uses a direct SkFontMgr reference (ref at initialization, unref at destruction).
Skity managers and typefaces retain their state objects. Successful initialization writes the owned reference into native_*;
Font records are adopted once into their engine owner; release them if adoption
fails. Canvas records remain caller-owned: destroy all borrowing drawers first,
then invoke the canvas provider's destroy callback if present. The core C create
functions and their ABI are unchanged. Recompile host adapters for the new
single-argument initializer signatures.

```cpp
textra_canvas_t canvas{};
canvas.struct_size = sizeof(canvas);
canvas.native_canvas = native_canvas;
auto status = textra_skity_canvas_callbacks_initialize(&canvas);
```

## Built-in LVGL backend

Compile LVGL shaping/native adaptation with `enable_lvglshaper=true` (enabled
by default on the LVGL target). Its default backend is LVGL; C++ uses the three
private C factories and C uses the existing owner initialization calls
with backend=0. Initialize canvas callbacks explicitly using
`textra_native_canvas_callbacks_initialize`. Pass a borrowed lv_layer_t* as native_canvas
and a borrowed lv_font_t* as native_font. Fonts must outlive all dependent
styles/layouts and shaped-font caches. Native font descriptors keep an internal
Typeface token; do not reinterpret lv_font_t* as a private engine resource pointer.

The original LVGL C++ drawing/font behavior is retained, including existing
unsupported methods. Default font selection follows the host LVGL build's
Montserrat/CJK/default-font configuration. Native font import wraps the given
font without copying or taking ownership. The repository's duplicate LVGL C
callback example is removed; custom complete callback pipelines remain supported. A custom LVGL pipeline
must supply matching Canvas/FontManager/Typeface callbacks together; do not mix
its callback resources with the built-in native instances.

The host supplies LVGL, its font resources and the same lv_conf.h to both the
engine and application. The native C++ implementation requires LV_USE_MATRIX=1,
LV_USE_FLOAT=1 and LV_USE_VECTOR_GRAPHIC=1. The host initializes LVGL, begins and
finishes the canvas layer and dispatches its draw tasks. Engine factory/adaptor
destruction does not destroy the LVGL layer or font, or shut down LVGL.

LVGL follows the existing backend build organization: `lvgl_public` supplies
its backend macro and conventional third_party include root; `native_platform`
compiles the adapter only when LVGL is enabled. The host build supplies the
matching LVGL configuration and SDK linkage through its normal target settings.
`demos/lvgl` uses `target_link_libraries(lynxtextra PUBLIC lvgl)`. No additional
LVGL SDK/configuration arguments are introduced in declare_args. The LVGL vector
feature requires one of its supported renderers; the repository LVGL demo
enables ThorVG. These settings do not compile another LVGL runtime.

iOS and macOS share `skity_coretext/textra_skity_coretext_backend.h/.cc` and the
`textra_skity_coretext_*_callbacks_initialize` entry points. The optional host
target is `textra_capi_skity_coretext`, with no source-level platform macros.
This adapter has its own callbacks and resource wrappers; it does not link the
ordinary Skity adapter. SDK conversion/initialization remains host-compiled and
is not linked into Textra. Owner initialization uses the public options APIs; legacy internal
handle-binding/getter APIs and platform-specific test construction shims have
been removed. Internal references adopt newly created resources directly.

## Host foreground paint (ABI 1.0)

Create a `textra_host_paint_t` for a copied/retained host paint and attach it
with `textra_style_set_foreground_paint`. Styles, clones, paragraph defaults,
appended runs and saved/range styles keep the resource alive. Destroying the
caller reference does not invalidate those references. The resource is stored
in C; retaining it does not allocate another handle. `NULL` clears an inherited
paint; unsetting `FOREGROUND_PAINT` removes that override. Range resources may
remain alive until paragraph destruction. The optional destroy callback runs
once after the last reference is released; absent a callback the object is
borrowed. The paint and callback module must remain immutable/alive as required
by their users.

A custom canvas adapter calls `textra_paint_get_host_object` with the
current callback's opaque `const textra_paint_t*`. The returned object is borrowed for that call;
Textra does not interpret its SDK type. Use it with the resolved text size/skew
through the ordinary paint getters so native shaders, filters and fill/stroke
ordering stay under host control. Font family, shadows and gradients have
read-only borrowed getters; drawing does not allocate a separate paint view. Native canvases cannot interpret host paint and report UNSUPPORTED.
This does not add or change Unicode or Skity CoreText font adapters.

Pure paint range edits, including colors, gradients and opaque paints, and
style restoration preserve metrics, word/grapheme queries, existing regions
and cached continuation positions. Content or layout-attribute changes still
invalidate layout; shape-affecting range edits remain unsupported.


## Nested host content and alignment (ABI 1.0)

`textra_layout_region_get_delegate_position` returns the first visible
occurrence of a run delegate, including a generated ellipsis. Its coordinates
match the draw callback. The query examines that region's visible pieces;
measuring an unused ellipsis or laying the same delegate out in another region
does not make it visible here. `NOT_FOUND` clears the output point.

`textra_layout_region_align_lines` reapplies paragraph alignment against a
caller-selected available width. It does not reflow or alter the region's
measured content dimensions. Call it between operations, for example after
laying out unwrapped content before clipping it to the host width.
`textra_text_line_set_horizontal_alignment` adjusts one line independently,
including a Markdown paragraph's last-line override, while retaining paragraph
configuration and measured region extents.

`textra_layout_drawer_draw_region_at` draws a whole region at a host offset,
saving/restoring canvas state without modifying layout coordinates.

A run delegate draw callback may draw an already laid out child region using
`textra_canvas_draw_region` and the exact borrowed callback canvas. This
explicit operation saves/restores the canvas transform and shares the outer
error state. Ordinary drawer reentry is still `BUSY`; layout and participating
resource mutation remain forbidden. Cycles and nesting beyond 64 regions are
rejected. Keep every child region, paragraph, font and engine alive throughout
the outer draw. Propagate a failed nested-call status from the delegate.

During that callback, `textra_canvas_get_native_context` exposes the resolved
backend and the canvas provider object for host image or view drawing. The
provider object and the canvas record are borrowed for the active
callback only. Access outside the callback returns `INVALID_STATE` and clears
the outputs. An optional `delegate_userdata` field appended to canvas options
provides an independent host context, available through
`textra_canvas_get_delegate_userdata` with the same callback-only lifetime.
Set this field to null when unused. This keeps host inline drawing separate
from the canvas provider object.

A custom canvas can also use a compiled native backend with its built-in font
manager. Drawing callbacks always receive the font provider's opaque object,
borrowed for the draw call. Pair compatible canvas and font providers; the
canvas callback selects the font size using the paint view. SDK font handles
are exposed separately for platform shaping. There is no alternate legacy
drawing-token contract.

Resolved radial gradients accept zero radii, preserving native handling of
degenerate CSS gradients; negative and non-finite radii remain invalid.

Run-delegate storage, validation and reference management are implemented in C.
`textra_run_delegate_t` is opaque; its cached metrics, placement and reference
count are private. Hosts supply `textra_run_callbacks_t` and manage the handle
through create/ref/destroy.
Core runs and ellipsis styles hold the C resource and use its callbacks/metrics
directly. Existing C++ host providers are converted to callback resources at
C++ API entry points; no C++ delegate object is embedded in the C handle.

General layout refreshes run-delegate measurement callbacks before computing
run metrics. This preserves placeholders measured by the host after paragraph
construction and on subsequent layouts. Discard affected regions and cached
continuation positions before changing geometry. Measurement failures fail the
layout, invalidate paragraph results and require resetting the context.

## Borrowed canvas records

`textra_canvas_t` is a caller-owned C callback record. The drawer borrows the
exact record and does not release the canvas, callback table, or native target.
Initialize native callbacks explicitly with
`textra_native_canvas_callbacks_initialize(&canvas)` or use the Skia/Skity
header-only initializers. Keep the record and callback table alive until all
borrowing drawers are destroyed. The caller then invokes the platform
`callbacks->destroy(native_canvas)` callback when provided.

The canvas primitive facade used by regression tests lives under `test/capi`
and is not installed or exported. Engine drawing calls the C callback table
without an intermediate C++ Canvas object.

A region's optional `max_lines` cap applies only during its layout and does not
change the paragraph's persisted style. Zero leaves its configured cap alone.
`textra_layout_region_apply_ellipsis` can truncate a completed visible line
when later host blocks are hidden. It changes visible line geometry and grows
the measured region extent if needed, preserving paragraph content/style.


## Backend paint ownership (ABI 1.0)

The engine passes resolved paint properties to each synchronous drawing
callback. Views, strings, gradients and arrays are borrowed for the callback.
The platform callback creates its SDK paint from those properties (or the
borrowed host paint override), draws, and releases its own SDK resources before
returning. The engine does not cache native paint objects or manage their
lifecycle. Nested drawing uses independent local SDK paints.

Callback tables and userdata stay caller-owned. Callbacks return their status
through the existing C API error handling and must not throw. Callers serialize
access to the native canvas.


## Paint defaults

`textra_paint_create` supplies the engine defaults. Canvas paint creation uses
those same defaults without invoking provider callbacks or allocating an SDK
paint. SDK paints are created, updated and destroyed within each synchronous
drawing invocation. Style setters override the engine paint before drawing.

SDK overrides use retained host paint handles. Set them with
`textra_host_paint_create` and `textra_style_set_foreground_paint` or
`textra_paint_set_host_paint`. Skia payloads are `SkPaint` objects; Skity payloads
are `skity_paint` handles. Drawing callbacks resolve the host override before
ordinary paint attributes, while applying the text-size/cap synchronization
appropriate to that backend. SDK resources remain inside platform callbacks.

The old SkiaPainter/SkityPainter subclasses and separate C++ gradient converters
are removed. Gradient conversion uses the implementation in each C API platform
adapter. Android, CoreGraphics (iOS/macOS), Harmony and LVGL continue to use the
same engine paint defaults.

## Paint values (ABI 1.0)

`textra_paint_t` is exclusively owned: create it with `textra_paint_create` or
`textra_canvas_create_paint`, and release it with `textra_paint_destroy`. There
are no Paint ref/unref operations. Canvas drawing borrows the value, and Style
does not acquire a new paint dependency. Paint storage and attribute APIs are
implemented in C, without a C++ Painter object inside the handle.

Both factories use engine defaults. The canvas factory validates the canvas
without invoking provider callbacks. Creation errors leave the output null.
Native paints are released at the end of each
synchronous callback scope; a caller may destroy the engine paint value later.
Keep the canvas alive while using its drawing operations, and never destroy or
mutate an active paint from a callback.

The paint API exposes fill/stroke colors, stroke width/miter/cap/join, text
size/skew/family, bold/italic/underline, resolved gradients, shadows and optional
opaque host paint. Strings and shadow arrays are copied. Gradients and host
resources retain their immutable payloads after the caller destroys the input
handles. Get-gradient/get-host-paint calls return owned handles. Copy-family
uses byte lengths without a trailing NUL, matching other C string-copy APIs.

```c
textra_paint_t* paint = NULL;
textra_status_t status = textra_canvas_create_paint(canvas, &paint);
if (status == TEXTRA_STATUS_OK) {
  status = textra_paint_set_fill_color(paint, 0xff123456u);
  /* Use the paint synchronously; its owner performs cleanup. */
  textra_paint_destroy(paint);
}
```


## Font instances

Backend callbacks and engine queries share `textra_font_metrics_t` and
`textra_font_em_height_t`. Style and paint share `textra_text_shadow_t` with
ARGB colors. Gradients use `textra_resolved_gradient_t` throughout; borrowed
paint gradients retain their existing lifetime rules.

`textra_font_t` in `textra_font.h` retains one Typeface at a fixed text size.
Create an instance with `textra_font_create`, retain it with `textra_font_ref`,
and release it with `textra_font_unref`. The last reference releases the native
font before releasing its Typeface. Typeface, Font and FontManager are opaque
handles; reference counts, callback storage and caches are private to Textra.
Use `textra_font_create_with_properties` for subpixel and horizontal scale
settings. Fake bold and italic belong to Paint, through
`textra_paint_set_fake_bold` and `textra_paint_set_fake_italic`. Use `textra_font_manager_get_font_from_native` to
resolve a provider-native font token at a requested size through
the manager's bounded cache. Only native tokens are accepted by this entry
point; existing-typeface matching and full-property font lookup are internal
engine operations. Read properties
through `textra_font_get_typeface`, `textra_font_get_size`,
`textra_font_get_subpixel` and `textra_font_get_scale_x`. The typeface returned
by the getter is borrowed for the font lifetime. Cache keys are private.
`textra_font_manager_get_typeface_from_native` imports a native token as an
owned Typeface. Raw callback-resource construction is internal.

Typeface providers register `create_font` and the nested `font_callbacks`
table. Advance, bounds, metrics and em-height queries receive the sized C font
handle rather than a Typeface and a separate size. Providers obtain their
borrowed sized native object with `textra_font_get_native_font`, their original
provider Typeface object with `textra_font_get_native_typeface`, and sizing values with the font property getters. Fetch these once per callback,
not inside per-glyph loops.
Providers without a distinct native font may omit `create_font` and borrow the
Typeface object; they must leave the font destroy callback NULL. These tables
use the containing Typeface table's ABI version, currently 1.0.

The Skity adapter creates one `skity_font` per sized instance and reuses it for
all glyph queries. Shaping runs and results retain that instance; numeric font
metrics remain cached by Typeface and size. The glyph loop neither allocates
native fonts nor changes reference counts. Drawing continues to use a separate
font because its bold/skew/subpixel settings can differ from shaping.

## C font descriptors

`textra_font_descriptor_t` is an opaque C resource. Create/destroy, clone,
reset, family/style/feature setters and content hash/equality are declared in
`textra_font_descriptor.h`. Setters copy their inputs; styles and cache keys
keep independent immutable snapshots, including retained typefaces. Use
create/clone to obtain a descriptor and destroy to release it. Its owned arrays
and platform font state are private to Textra; use the public query APIs to
read descriptor properties. The engine uses the same C storage internally.

```c
textra_font_descriptor_t* font = NULL;
textra_status_t status = textra_font_descriptor_create(&font);
if (status == TEXTRA_STATUS_OK) {
  status = textra_font_descriptor_add_family(font, "Inter", 5, TEXTRA_TRUE);
  if (status == TEXTRA_STATUS_OK)
    status = textra_style_set_font_descriptor(style, font);
  textra_font_descriptor_destroy(font);
}
```

## Path records

Include `<textra/textra_path.h>` for `textra_path_t` and the path-kind
constants. Records describe lines, arcs, Bezier curves, moves, or child paths.
Canvas `draw_path` callbacks borrow the record, point arrays and child arrays
for the synchronous call. Callers own that storage; no create/destroy API is
required. The header is also included by `textra_canvas.h` and `textra.h`.

## Paragraph spacing

Paragraph spacing storage is private. Use the paragraph-style setters for
before/after spacing and line-space offsets. The `*_line_height_in_px` and
`*_line_height_in_percent` accessors preserve independent pixel/factor values,
matching the original C++ property setters; changing the factor does not
change the selected rule. The combined `set_line_height` and
`set_line_height_factor` APIs still select the active representation directly.

## Line geometry

`textra_text_line_get_metrics` and `textra_text_line_get_content_metrics` return
`textra_text_line_metrics_t`: a `textra_rect_t bounds` and a baseline, all in
region coordinates. The former includes line spacing; the latter uses content
vertical bounds and the same horizontal layout advance range. Content can
extend outside the line box. Use `get_bounds` for glyph/character bounds.
Character ranges, indents and paragraph-last-line state are queried separately
through `get_char_range`, `get_indents` and `is_last_line_in_paragraph`.
These are value queries with no allocations or retained line handles; callers
keep the region and its contributing paragraphs valid between queries.
