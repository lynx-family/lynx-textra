// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef TEST_CAPI_CANVAS_OPERATIONS_TEST_SUPPORT_H_
#define TEST_CAPI_CANVAS_OPERATIONS_TEST_SUPPORT_H_

#include <textra/textra.h>

/* Test-only canvas facade; not installed or exported by Textra.
 * Optional paint input for host-drawn markers and borders. NULL uses an empty
 * paint initialized by the provider factory. A style supplies effective colors,
 * text stroke, gradient, shadows and optional host paint; no C++ textra_paint_t
 * is exposed. The style and native resources remain borrowed for the call. cap:
 * 0 butt, 1 round, 2 square. Other values return UNSUPPORTED. */
typedef struct textra_test_canvas_paint_options {
  uint32_t struct_size;
  const textra_style_t* style;
  uint32_t cap;
} textra_test_canvas_paint_options_t;

/* Operations serialize externally. They are allowed outside layout/draw, or
 * on the exact borrowed canvas within a run delegate draw callback. Other
 * reentry returns BUSY. Coordinates must be finite. Pair successful saves
 * with restore even after a drawing failure. Restore remains available for
 * cleanup after a delegate operation fails. Native SDK errors without a
 * status channel cannot be translated by this facade. */
static inline textra_status_t InitializeTestCanvas(
    const textra_canvas_t* canvas) {
  if (!canvas) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (canvas->callbacks) return TEXTRA_STATUS_OK;
#ifdef __cplusplus
  return textra_native_canvas_callbacks_initialize(
      const_cast<textra_canvas_t*>(canvas));
#else
  return textra_native_canvas_callbacks_initialize((textra_canvas_t*)canvas);
#endif
}

TEXTRA_EXTERN_C_BEGIN
textra_status_t TEXTRA_CALL textra_test_canvas_save(textra_canvas_t* canvas);
textra_status_t TEXTRA_CALL textra_test_canvas_restore(textra_canvas_t* canvas);
textra_status_t TEXTRA_CALL
textra_test_canvas_translate(textra_canvas_t* canvas, float x, float y);
textra_status_t TEXTRA_CALL
textra_test_canvas_clip_rect(textra_canvas_t* canvas, const textra_rect_t* rect,
                             textra_bool_t antialias);
textra_status_t TEXTRA_CALL textra_test_canvas_draw_line(
    textra_canvas_t* canvas, float x1, float y1, float x2, float y2,
    const textra_test_canvas_paint_options_t* paint);
textra_status_t TEXTRA_CALL
textra_test_canvas_draw_rect(textra_canvas_t* canvas, const textra_rect_t* rect,
                             const textra_test_canvas_paint_options_t* paint);
textra_status_t TEXTRA_CALL textra_test_canvas_draw_round_rect(
    textra_canvas_t* canvas, const textra_rect_t* rect, float radius,
    const textra_test_canvas_paint_options_t* paint);
textra_status_t TEXTRA_CALL textra_test_canvas_draw_circle(
    textra_canvas_t* canvas, float x, float y, float radius,
    const textra_test_canvas_paint_options_t* paint);
TEXTRA_EXTERN_C_END
#endif  // TEST_CAPI_CANVAS_OPERATIONS_TEST_SUPPORT_H_
