// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PUBLIC_TEXTRA_CAPI_TEXTRA_CANVAS_OPERATIONS_H_
#define PUBLIC_TEXTRA_CAPI_TEXTRA_CANVAS_OPERATIONS_H_

#include <textra/capi/textra_platform.h>
#include <textra/capi/textra_style.h>

/* Optional paint input for host-drawn markers and borders. NULL uses an empty
 * paint (transparent fill/stroke, width 0). A style supplies effective colors,
 * text stroke, gradient, shadows and optional host paint; no C++ Painter is
 * exposed. The style and native resources remain borrowed for the call.
 * cap: 0 butt, 1 round, 2 square. Other values return UNSUPPORTED. */
typedef struct textra_canvas_paint_options {
  uint32_t struct_size;
  const textra_style_t* style;
  uint32_t cap;
} textra_canvas_paint_options_t;

/* Operations serialize externally. They are allowed outside layout/draw, or
 * on the exact borrowed canvas within a run delegate draw callback. Other
 * reentry returns BUSY. Coordinates must be finite. Pair successful saves
 * with restore even after a drawing failure. Restore remains available for
 * cleanup after a delegate operation fails. Native SDK errors without a
 * status channel cannot be translated by this facade. */
TEXTRA_EXTERN_C_BEGIN
TEXTRA_API textra_status_t TEXTRA_CALL
textra_canvas_save(textra_canvas_t* canvas);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_canvas_restore(textra_canvas_t* canvas);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_canvas_translate(textra_canvas_t* canvas, float x, float y);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_canvas_clip_rect(textra_canvas_t* canvas, const textra_rect_t* rect,
                        textra_bool_t antialias);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_canvas_draw_line(textra_canvas_t* canvas, float x1, float y1, float x2,
                        float y2, const textra_canvas_paint_options_t* paint);
TEXTRA_API textra_status_t TEXTRA_CALL
textra_canvas_draw_rect(textra_canvas_t* canvas, const textra_rect_t* rect,
                        const textra_canvas_paint_options_t* paint);
TEXTRA_API textra_status_t TEXTRA_CALL textra_canvas_draw_round_rect(
    textra_canvas_t* canvas, const textra_rect_t* rect, float radius,
    const textra_canvas_paint_options_t* paint);
TEXTRA_API textra_status_t TEXTRA_CALL textra_canvas_draw_circle(
    textra_canvas_t* canvas, float x, float y, float radius,
    const textra_canvas_paint_options_t* paint);
TEXTRA_EXTERN_C_END
#endif  // PUBLIC_TEXTRA_CAPI_TEXTRA_CANVAS_OPERATIONS_H_
