# Skity with CoreText

Use `TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT` for CoreText shaping and Skity
rendering on iOS or macOS. The public adapter header is C11-compatible:

```c
#include <textra/platform/textra_capi_skity_coretext.h>
```

Canvas callbacks use the common Skity implementation and borrow a `skity_canvas`.
The font initializers use the Skity C++ SDK internally for CoreText import/export,
without exposing a Textra C++ interface:

- `textra_skity_coretext_font_manager_callbacks_initialize`: initializes ordinary
  family matching. NULL manager input creates an owned default SDK manager.
- `textra_skity_coretext_webkit_font_manager_callbacks_initialize`: preserves
  the WebKit legacy `MatchFamily()->MatchStyle()` matching policy.
- `textra_skity_coretext_typeface_callbacks_initialize`: takes a borrowed
  `CTFontRef`, creates an owning Skity typeface, and returns its C callback record.

A custom manager input is a borrowed `skity::FontManager*`. Its owner must keep
it alive through all dependent objects. Initializers preserve userdata and leave
options unchanged on failure. Release initialized records with their destroy
callbacks unless transferring ownership to Textra. Typeface callbacks expose a
borrowed `CTFontRef` for shaping; draw callbacks receive the separate Skity face
state. The owning SDK typeface keeps both tokens alive.

Link `textra_capi_skity_coretext`, the Skity SDK/CAPI bridge binary, and Textra
core. The CMake target compiles
`src/ports/skity_coretext/textra_skity_coretext_bridge.cc` as C++17. Without CMake,
compile that source once in the host and link CoreText. C API client translation
units can remain C11. GN hosts set `textra_skity_sdk_configs` to their SDK compile
configs and supply the SDK link dependency. Canvas-only use stays header-only.

No `public/textra/platform` C++ factories or compatibility headers are required.
