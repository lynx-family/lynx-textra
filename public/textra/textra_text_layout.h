// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_TEXTRA_TEXT_LAYOUT_H_
#define PUBLIC_TEXTRA_TEXTRA_TEXT_LAYOUT_H_

#include <textra/textra_font_descriptor.h>
#include <textra/textra_layout_region.h>
#include <textra/textra_paragraph.h>
#include <textra/textra_text_context.h>

typedef struct textra_text_layout_options {
  uint32_t struct_size;
  textra_rendering_backend_t backend; /* 0 = compiled native default. */
  uint32_t flags;                     /* Must be zero. */
  const textra_font_manager_options_t* default_font_manager;
  const textra_font_manager_options_t* asset_font_manager;
  const textra_font_manager_options_t* dynamic_font_manager;
  const textra_font_manager_options_t* test_font_manager;
  const char* default_font_family; /* Optional UTF-8, copied at creation. */
  uint32_t default_font_family_length;
  textra_bool_t disable_font_fallback; /* Zero preserves default fallback. */
} textra_text_layout_options_t;

TEXTRA_EXTERN_C_BEGIN

/* Managers are searched dynamic > asset > test > default. Missing optional
 * slots are skipped. A missing default requests the built-in native manager;
 * callback backends must supply a default. All sources share layout.backend.
 * Configuration/tables are copied. Creation success adopts one owned provider
 * object per configured manager; failure adopts none. Each slot needs its own
 * object. The engine owns its configured managers. Callers keep the engine
 * alive through destruction of paragraphs it has shaped and while using
 * regions, contexts or cached positions that borrow it. Font/cache ownership
 * rules remain those of the configured backend.
 */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_layout_create(const textra_text_layout_options_t* options,
                          textra_text_layout_t** out_layout);
TEXTRA_API void TEXTRA_CALL
textra_text_layout_destroy(textra_text_layout_t* layout);
/* Optional. On native iOS this synchronously resolves all system font
 * weights and their fallback lists. Normal layout resolves fonts on demand. */
TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_layout_preload(textra_rendering_backend_t backend);
TEXTRA_API void TEXTRA_CALL textra_text_layout_clear_shape_cache(void);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_text_layout_clear_font_cache(textra_text_layout_t* layout);

/* Starts at a reset context or resumes its opaque continuation state. Layout
 * appends lines to the region, borrowing the paragraph and engine. It never
 * draws. The caller keeps both alive and unchanged while results or
 * continuation state are in use; layout does not retain or lock them.
 * out_flow is required and receives layout control flow on OK only; unsupported
 * content returns UNSUPPORTED as an API status, not a successful flow value.
 * A context with active continuation is bound to the same engine/paragraph.
 * NORMAL means the paragraph completed; other flows require continuation or
 * caller-directed retry. Resuming into a different/cleared region starts at
 * bottom=0 unless set_layout_bottom explicitly overrides it for that call.
 * A fresh paragraph requires a reset context.
 */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_layout_layout(
    textra_text_layout_t* layout, textra_paragraph_t* paragraph,
    textra_layout_region_t* region, textra_text_context_t* context,
    textra_layout_flow_t* out_flow);

/* Only SINGLE_LINE paragraphs, unwrapped one-style LTR supported content.
 * Replaces the paragraph's previous single-line result. The paragraph borrows
 * the engine, which the caller keeps alive through paragraph destruction.
 * Font resources remain owned by their documented owners. Successful mutation
 * invalidates it. Unsupported operations leave the paragraph unchanged.
 * Draw/get_metrics require a successful, still-valid result. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_text_layout_layout_single_line(
    textra_text_layout_t* layout, textra_paragraph_t* paragraph,
    textra_text_context_t* context);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_TEXTRA_TEXT_LAYOUT_H_
