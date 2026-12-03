// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_CAPI_TEXTRA_LAYOUT_DRAWER_H_
#define PUBLIC_TEXTRA_CAPI_TEXTRA_LAYOUT_DRAWER_H_

#include <textra/capi/textra_paragraph.h>
#include <textra/capi/textra_platform.h>
#include <textra/capi/textra_text_line.h>

typedef uint8_t textra_theme_category_t;
#define TEXTRA_THEME_CATEGORY_NORMAL ((textra_theme_category_t)0)
#define TEXTRA_THEME_CATEGORY_LINK ((textra_theme_category_t)1)
#define TEXTRA_THEME_CATEGORY_BACKGROUND ((textra_theme_category_t)2)
#define TEXTRA_THEME_CATEGORY_BORDER ((textra_theme_category_t)3)
#define TEXTRA_THEME_CATEGORY_FOOTNOTE ((textra_theme_category_t)4)

/* Optional table, copied at create; version=1. NULL resolve_color preserves
 * original_argb. Synchronous/non-reentrant callbacks must not throw. Creation
 * success adopts or borrows userdata per the common callback ownership rules.
 * Final drawer destruction invokes destroy once if present. Failure leaves
 * userdata with the caller.
 */
typedef struct textra_layout_drawer_callbacks {
  uint32_t struct_size;
  uint32_t version;
  textra_status_t(TEXTRA_CALL* resolve_color)(void* userdata,
                                              textra_theme_category_t category,
                                              uint32_t original_argb,
                                              uint32_t* out_argb);
  void(TEXTRA_CALL* destroy)(void* userdata);
} textra_layout_drawer_callbacks_t;

typedef struct textra_layout_drawer_options {
  uint32_t struct_size;
  const textra_canvas_options_t*
      canvas; /* Required; copied/adopted on success. */
  const textra_layout_drawer_callbacks_t* callbacks;
  void* userdata;
} textra_layout_drawer_options_t;

TEXTRA_EXTERN_C_BEGIN
TEXTRA_API textra_status_t TEXTRA_CALL
textra_layout_drawer_create(const textra_layout_drawer_options_t* options,
                            textra_layout_drawer_t** out_drawer);
TEXTRA_API void TEXTRA_CALL
textra_layout_drawer_destroy(textra_layout_drawer_t* drawer);
/* Drawing does not mutate layout coordinates. The caller must ensure that the
 * canvas and all font/layout resources are compatible with one another.
 * A delegate without a draw callback returns UNSUPPORTED when actually visited.
 * A failed draw can leave partial pixels/commands; drawing is not rolled back.
 * Canvas callback errors propagate to the returned status. Native SDK errors
 * without a status channel cannot be translated. Repeated successful draws
 * preserve results.
 * Regions/paragraphs are borrowed for each call. The caller keeps the region,
 * its contributing paragraphs and their engines alive until the call returns;
 * none are retained by drawing.
 */
TEXTRA_API textra_status_t TEXTRA_CALL textra_layout_drawer_draw_region(
    textra_layout_drawer_t* drawer, const textra_layout_region_t* region);
/* Draw with a region-local translation, saving/restoring the canvas state.
 * x/y are finite drawing coordinates; layout/hit-test coordinates are
 * unchanged. The host callback canvas must implement save, translate and
 * restore. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_layout_drawer_draw_region_at(
    textra_layout_drawer_t* drawer, const textra_layout_region_t* region,
    float x, float y);
/* Range is line-relative codepoint [start,end); NULL draws the whole line. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_layout_drawer_draw_line(
    textra_layout_drawer_t* drawer, const textra_layout_region_t* region,
    uint32_t line_index, const textra_text_range_t* range);
/* x/y identify the single-line layout-box top, not its baseline. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_layout_drawer_draw_single_line(
    textra_layout_drawer_t* drawer, const textra_paragraph_t* paragraph,
    float x, float y);

/* Draw already laid out nested content from a run delegate draw callback.
 * canvas must be the exact borrowed handle passed to that active callback.
 * Saves/restores its transform and translates by x/y. No layout or ordinary
 * drawer reentry is permitted. Nested regions must differ from every active
 * region; cycles and nesting beyond 64 regions return BUSY. Propagate a failed
 * status from the delegate callback to the enclosing draw. The nested region,
 * paragraphs and engine remain caller-owned and unchanged throughout the outer
 * draw. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_canvas_draw_region(
    textra_canvas_t* canvas, const textra_layout_region_t* region, float x,
    float y);
/* Read the host/native canvas pointer and userdata during that same delegate
 * callback. Both are borrowed for the callback only; backend is resolved.
 * Native handles follow the platform conventions in textra_platform.h. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_canvas_get_native_context(
    const textra_canvas_t* canvas, textra_rendering_backend_t* out_backend,
    void** out_native_canvas, void** out_userdata);
/* Read the host inline-delegate context supplied in canvas options. Valid only
 * for the exact borrowed canvas in a delegate draw callback; otherwise clears
 * the output and returns INVALID_STATE. The returned context is borrowed. */
TEXTRA_API textra_status_t TEXTRA_CALL textra_canvas_get_delegate_userdata(
    const textra_canvas_t* canvas, void** out_userdata);

TEXTRA_EXTERN_C_END

#endif  // PUBLIC_TEXTRA_CAPI_TEXTRA_LAYOUT_DRAWER_H_
