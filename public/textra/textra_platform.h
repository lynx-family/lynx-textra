// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_PLATFORM_H_
#define PUBLIC_TEXTRA_TEXTRA_PLATFORM_H_

#include <textra/textra_backend.h>

/* A caller-owned, borrowed drawing record. Supply callbacks before creating a
 * drawer: native platforms use textra_native_canvas_callbacks_initialize;
 * Skia/Skity use their header-only callback initializers. The record, table,
 * and native target must outlive every drawer/draw using them and
 * remain unchanged during an active draw. No canvas handle is allocated or
 * retained by the engine. Font-manager/typeface ownership is documented below.
 */
struct textra_canvas {
  uint32_t struct_size;
  textra_rendering_backend_t backend; /* 0 = compiled native default. */
  uint32_t flags;                     /* Must be zero. */
  void* native_canvas;
  const textra_backend_canvas_api_t* callbacks;
  /* Borrowed host context for inline delegates, independent of the canvas
   * provider object. NULL when absent. Keep alive through the canvas/drawer
   * lifetime.
   */
  void* delegate_userdata;
};
typedef textra_canvas_t textra_canvas_options_t;

/* One font source. The TextLayout selects the backend for all four sources.
 * NULL callback tables select the built-in native manager. Custom managers
 * provide both tables. On successful layout creation the provider manager
 * object is adopted; on failure it remains with the caller. Reusing a source in
 * another engine requires a separately initialized owned provider object.
 * Tables are copied; userdata/modules outlive dependent results. */
typedef struct textra_font_manager_options {
  uint32_t struct_size;
  void* font_manager; /* Callback object; NULL for built-in native managers. */
  const textra_backend_font_manager_api_t* manager_callbacks;
  const textra_backend_typeface_api_t* typeface_callbacks;
  void* userdata;
} textra_font_manager_options_t;

typedef struct textra_typeface_options {
  uint32_t struct_size;
  textra_rendering_backend_t backend; /* 0 = compiled native default. */
  uint32_t flags;                     /* Must be zero. */
  const void* native_font; /* Native font or callback-owned face object. */
  const textra_backend_typeface_api_t* callbacks;
  void* userdata;
} textra_typeface_options_t;

TEXTRA_EXTERN_C_BEGIN
/* Platform-side setup only: fills a caller-owned record with native callbacks.
 * The caller releases any adapter state using callbacks->destroy after every
 * draw and drawer borrowing this record has finished. The engine never owns or
 * destroys a canvas, its callback table or native target. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_native_canvas_callbacks_initialize(textra_canvas_t* canvas);

/* Select the compiled host-drawn shaping backend for SKIA or SKITY.
 * Prefer the requested SkShaper backend, then SKITY_CORETEXT when available.
 * The caller supplies compatible canvas/font callbacks, including native
 * CoreText font access for the fallback. Returns INVALID for other inputs or
 * when neither implementation is compiled. Does not preload runtime shaping
 * dependencies or change explicit factory behavior. Available since ABI 1.0. */
TEXTRA_API textra_rendering_backend_t TEXTRA_CALL
textra_get_self_rendering_backend(textra_rendering_backend_t preferred);

/* Initializes the original Android Java/C++ SDK.
 * Other engine builds return UNSUPPORTED. Call before concurrent layout. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_android_runtime_initialize(void* jni_env);
TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_PLATFORM_H_
