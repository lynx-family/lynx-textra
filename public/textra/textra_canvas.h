// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PUBLIC_TEXTRA_TEXTRA_CANVAS_H_
#define PUBLIC_TEXTRA_TEXTRA_CANVAS_H_

#include <stddef.h>
#include <textra/textra_font.h>
#include <textra/textra_paint.h>
#include <textra/textra_path.h>
#include <textra/textra_types.h>

/* Read an optional callback only when its complete slot is present. The
 * callback record and table remain borrowed; this performs no dispatch. */
#define TEXTRA_CANVAS_CALLBACK(canvas, field)                 \
  ((canvas) && (canvas)->callbacks &&                         \
           (canvas)->callbacks->struct_size >=                \
               offsetof(textra_backend_canvas_api_t, field) + \
                   sizeof((canvas)->callbacks->field)         \
       ? (canvas)->callbacks->field                           \
       : NULL)

/* Canvas callback table. Ownership and versioning follow textra_backend.h. */

/* Opaque host rendering resource (for example a retained/copied SkPaint).
 * Creation adopts one reference only on success. destroy, when present, runs
 * exactly once after the handle and every retained style/paragraph reference
 * are released. NULL destroy borrows paint/userdata through those lifetimes.
 * Keep the object immutable while used by layout or drawing. Textra neither
 * reads nor modifies its SDK-specific contents. Available since ABI 1.0. */
typedef struct textra_host_paint_options {
  uint32_t struct_size;
  void* paint; /* Required; interpreted only by the host canvas adapter. */
  void* userdata;
  void(TEXTRA_CALL* destroy)(void* userdata, void* paint);
} textra_host_paint_options_t;

TEXTRA_EXTERN_C_BEGIN
TEXTRA_API textra_status_t TEXTRA_CALL
textra_host_paint_create(const textra_host_paint_options_t* options,
                         textra_host_paint_t** out_paint);
TEXTRA_API void TEXTRA_CALL
textra_host_paint_destroy(textra_host_paint_t* paint);
TEXTRA_EXTERN_C_END

/* Arguments are borrowed for the synchronous call. Font and paint are opaque
 * handles; do not retain these arguments or mutate/destroy the paint. Path
 * records must not be retained. Missing canvas callbacks are no-ops.
 * canvas is the provider object; store any extra host state in that object.
 * Font is an opaque handle. Use the font property getters and native font
 * accessors for the resolved typeface, size and measurement properties. Paint
 * supplies synthesis, drawing colors, strokes, shadows and gradients. Canvas
 * and font providers must be compatible. All callback tables use
 * TEXTRA_ABI_VERSION (1.0). Inline-object drawing uses
 * textra_run_callbacks_t.draw independently. */
typedef struct textra_backend_canvas_api {
  uint32_t struct_size;
  uint32_t version;
  void(TEXTRA_CALL* destroy)(void* canvas);
  textra_status_t(TEXTRA_CALL* start_paint)(void* canvas);
  textra_status_t(TEXTRA_CALL* end_paint)(void* canvas);
  textra_status_t(TEXTRA_CALL* save)(void* canvas);
  textra_status_t(TEXTRA_CALL* restore)(void* canvas);
  textra_status_t(TEXTRA_CALL* translate)(void* canvas, float dx, float dy);
  textra_status_t(TEXTRA_CALL* scale)(void* canvas, float sx, float sy);
  textra_status_t(TEXTRA_CALL* rotate)(void* canvas, float degrees);
  textra_status_t(TEXTRA_CALL* skew)(void* canvas, float sx, float sy);
  textra_status_t(TEXTRA_CALL* clip_rect)(void* canvas, float left, float top,
                                          float right, float bottom,
                                          textra_bool_t antialias);
  textra_status_t(TEXTRA_CALL* clear)(void* canvas);
  textra_status_t(TEXTRA_CALL* clear_rect)(void* canvas, float left, float top,
                                           float right, float bottom);
  textra_status_t(TEXTRA_CALL* fill_rect)(void* canvas, float left, float top,
                                          float right, float bottom,
                                          uint32_t color);
  textra_status_t(TEXTRA_CALL* draw_color)(void* canvas, uint32_t color);
  textra_status_t(TEXTRA_CALL* draw_line)(void* canvas, float x1, float y1,
                                          float x2, float y2,
                                          const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_rect)(void* canvas, float left, float top,
                                          float right, float bottom,
                                          const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_oval)(void* canvas, float left, float top,
                                          float right, float bottom,
                                          const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_circle)(void* canvas, float x, float y,
                                            float radius,
                                            const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_arc)(void* canvas, float left, float top,
                                         float right, float bottom,
                                         float start_angle, float sweep_angle,
                                         textra_bool_t use_center,
                                         const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_path)(void* canvas,
                                          const textra_path_t* path,
                                          const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_arc_to)(void* canvas, float start_x,
                                            float start_y, float mid_x,
                                            float mid_y, float end_x,
                                            float end_y, float radius,
                                            const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_text)(void* canvas,
                                          const textra_font_t* font,
                                          const char* text, uint32_t text_bytes,
                                          float x, float y,
                                          const textra_paint_t* paint);
  /* direction is LTR or RTL; glyphs are already shaped and positioned. */
  textra_status_t(TEXTRA_CALL* draw_glyphs)(
      void* canvas, const textra_font_t* font, uint32_t glyph_count,
      const uint16_t* glyphs, textra_write_direction_t direction,
      float origin_x, float origin_y, const float* x, const float* y,
      const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_image)(void* canvas, const char* source,
                                           float left, float top, float right,
                                           float bottom,
                                           const textra_paint_t* paint);
  textra_status_t(TEXTRA_CALL* draw_image_rect)(
      void* canvas, const char* source, float src_left, float src_top,
      float src_right, float src_bottom, float dst_left, float dst_top,
      float dst_right, float dst_bottom, const textra_paint_t* paint,
      textra_bool_t source_rect_percent);
  textra_status_t(TEXTRA_CALL* draw_round_rect)(void* canvas, float left,
                                                float top, float right,
                                                float bottom, float radius,
                                                const textra_paint_t* paint);
} textra_backend_canvas_api_t;

#endif  // PUBLIC_TEXTRA_TEXTRA_CANVAS_H_
