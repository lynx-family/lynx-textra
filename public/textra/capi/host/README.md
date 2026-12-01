# C++ host helpers for the C API

These optional header-only helpers own C handles and adapt a host's existing
Skia or Skity SDK objects to the C callback tables. They do not exchange Textra
C++ engine objects and do not add rendering SDK dependencies to the native
module umbrella header.

- `capi_handle.h`: movable RAII handles and checked-output construction.
- `skia_callbacks.h`: retained font sources, canvas callbacks, and copied host
  paint resources for Skia.
- `skity_font_callbacks.h` / `skity_font_metrics.h`: retained Skity font sources,
  family matching policy, metrics and optional iOS CoreText font tokens.
- `skity_canvas_callbacks.h`: Skity canvas callbacks and copied host paints.

Include only the adapters matching the host's SDK. The helpers use the
`textra_host` namespace and require C++17. Adopt a font source only after
`textra_text_layout_create` succeeds; otherwise the temporary owner releases its
reference. Keep the SDK, callback code, canvas context and borrowed drawing
paint alive through their documented calls. The engine retains copied host
paint resources through the paragraph's last reference.

The Skity helpers use C++ SDK objects on the host and C callbacks across the
engine boundary. They do not require the Skity C API or upgrade its SDK version.
