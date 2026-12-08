// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include "test/capi/canvas_operations_test_support.h"

#include "src/capi/textra_internal.h"
#include "src/capi/textra_style_internal.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/style/style.h"
#include "test/capi/backend_operations_test_support.h"

using namespace textra_capi;
namespace {
template <typename Invoke>
textra_status_t OnCanvas(textra_canvas_t* canvas, Invoke invoke,
                         bool cleanup = false) {
  if (!canvas) return TEXTRA_STATUS_INVALID_ARGUMENT;
  if (operation) {
    if (operation->delegate_canvas != canvas) return TEXTRA_STATUS_BUSY;
    if (operation->error && !cleanup) return operation->error;
    // Backend callbacks cannot reuse their caller's delegate capability.
    auto* previous = operation->delegate_canvas;
    operation->delegate_canvas = nullptr;
    Fail(invoke());
    operation->delegate_canvas = previous;
    return operation->error;
  }
  OperationScope scope;
  Fail(invoke());
  return scope.local.error;
}
bool ValidRect(const textra_rect_t* rect) {
  return rect && Finite(rect->left) && Finite(rect->top) &&
         Finite(rect->right) && Finite(rect->bottom);
}
template <typename Draw>
textra_status_t Paint(textra_canvas_t* canvas,
                      const textra_test_canvas_paint_options_t* options,
                      Draw draw) {
  if (options && !ValidStruct(options)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* style = options
                    ? TEXTRA_READ(options, style,
                                  static_cast<const textra_style_t*>(nullptr))
                    : nullptr;
  auto cap = options ? TEXTRA_READ(options, cap, 0u) : 0u;
  if (cap > 2) return TEXTRA_STATUS_UNSUPPORTED;
  return OnCanvas(canvas, [&]() -> textra_status_t {
    const auto* host = style ? style->foreground_paint : nullptr;
    auto painter = tt::TestCreatePaint(canvas);
    if (!painter)
      return operation ? operation->error : TEXTRA_STATUS_INVALID_STATE;
    textra_paint_set_host_paint(painter.get(), host);
    textra_paint_set_cap(painter.get(), static_cast<textra_paint_cap_t>(cap));
    if (style) {
      textra_paint_set_fill_color(painter.get(), style->foreground_color);
      textra_paint_set_stroke_color(painter.get(),
                                    static_cast<uint32_t>(style->text_stroke));
      textra_paint_set_stroke_width(
          painter.get(),
          static_cast<uint16_t>(style->text_stroke >> 32) / 10.f);
      textra_paint_set_fill_gradient(painter.get(), style->foreground_gradient);
      textra_paint_set_shadows(painter.get(), style->shadows,
                               style->shadow_count);
      textra_paint_set_text_size(
          painter.get(),
          style->shape_style->text_size * style->shape_style->text_scale);
      textra_paint_set_text_skew(painter.get(), style->text_skew);
    }
    draw(canvas, painter.get());
    return TEXTRA_STATUS_OK;
  });
}
}  // namespace

textra_status_t TEXTRA_CALL textra_test_canvas_save(textra_canvas_t* canvas) {
  return OnCanvas(canvas, [&] {
    ttoffice::tttext::TestCanvasSave(canvas);
    return TEXTRA_STATUS_OK;
  });
}
textra_status_t TEXTRA_CALL
textra_test_canvas_restore(textra_canvas_t* canvas) {
  return OnCanvas(
      canvas,
      [&] {
        ttoffice::tttext::TestCanvasRestore(canvas);
        return TEXTRA_STATUS_OK;
      },
      true);
}
textra_status_t TEXTRA_CALL
textra_test_canvas_translate(textra_canvas_t* canvas, float x, float y) {
  if (!Finite(x) || !Finite(y)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return OnCanvas(canvas, [&] {
    ttoffice::tttext::TestCanvasTranslate(canvas, x, y);
    return TEXTRA_STATUS_OK;
  });
}

textra_status_t TEXTRA_CALL
textra_test_canvas_clip_rect(textra_canvas_t* canvas, const textra_rect_t* rect,
                             textra_bool_t antialias) {
  if (!ValidRect(rect) || !Bool(antialias))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return OnCanvas(canvas, [&] {
    ttoffice::tttext::TestCanvasClipRect(canvas, rect->left, rect->top,
                                         rect->right, rect->bottom,
                                         antialias != 0);
    return TEXTRA_STATUS_OK;
  });
}
textra_status_t TEXTRA_CALL textra_test_canvas_draw_line(
    textra_canvas_t* canvas, float x1, float y1, float x2, float y2,
    const textra_test_canvas_paint_options_t* paint) {
  if (!Finite(x1) || !Finite(y1) || !Finite(x2) || !Finite(y2))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint, [&](tt::Canvas* target, textra_paint_t* value) {
    ttoffice::tttext::TestCanvasDrawLine(target, x1, y1, x2, y2, value);
  });
}
textra_status_t TEXTRA_CALL
textra_test_canvas_draw_rect(textra_canvas_t* canvas, const textra_rect_t* rect,
                             const textra_test_canvas_paint_options_t* paint) {
  if (!ValidRect(rect)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint, [&](tt::Canvas* target, textra_paint_t* value) {
    ttoffice::tttext::TestCanvasDrawRect(target, rect->left, rect->top,
                                         rect->right, rect->bottom, value);
  });
}
textra_status_t TEXTRA_CALL textra_test_canvas_draw_round_rect(
    textra_canvas_t* canvas, const textra_rect_t* rect, float radius,
    const textra_test_canvas_paint_options_t* paint) {
  if (!ValidRect(rect) || !Nonnegative(radius))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint, [&](tt::Canvas* target, textra_paint_t* value) {
    ttoffice::tttext::TestCanvasDrawRoundRect(target, rect->left, rect->top,
                                              rect->right, rect->bottom, radius,
                                              value);
  });
}
textra_status_t TEXTRA_CALL textra_test_canvas_draw_circle(
    textra_canvas_t* canvas, float x, float y, float radius,
    const textra_test_canvas_paint_options_t* paint) {
  if (!Finite(x) || !Finite(y) || !Nonnegative(radius))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint, [&](tt::Canvas* target, textra_paint_t* value) {
    ttoffice::tttext::TestCanvasDrawCircle(target, x, y, radius, value);
  });
}
