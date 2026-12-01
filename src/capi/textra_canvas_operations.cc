// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <textra/capi/textra_canvas_operations.h>

#include "src/capi/textra_canvas_proxy.h"
#include "src/capi/textra_internal.h"
#include "src/textlayout/style/style_impl.h"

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
  OperationScope scope(canvas);
  Fail(invoke());
  return scope.local.error;
}
bool ValidRect(const textra_rect_t* rect) {
  return rect && Finite(rect->left) && Finite(rect->top) &&
         Finite(rect->right) && Finite(rect->bottom);
}
template <typename Draw>
textra_status_t Paint(textra_canvas_t* canvas,
                      const textra_canvas_paint_options_t* options, Draw draw) {
  if (options && !ValidStruct(options)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto* style = options
                    ? TEXTRA_READ(options, style,
                                  static_cast<const textra_style_t*>(nullptr))
                    : nullptr;
  auto cap = options ? TEXTRA_READ(options, cap, 0u) : 0u;
  if (cap > 2) return TEXTRA_STATUS_UNSUPPORTED;
  return OnCanvas(canvas, [&]() -> textra_status_t {
    const auto* host =
        style ? style->impl.GetImpl().GetHostForegroundPaint().get() : nullptr;
    if (host && !canvas->callback_backed) return TEXTRA_STATUS_UNSUPPORTED;
    tt::HostPaintScope host_scope(host);
    auto painter = canvas->impl->CreatePainter();
    if (!painter) return TEXTRA_STATUS_UNSUPPORTED;
    painter->SetCap(static_cast<tt::Cap>(cap));
    if (style) {
      const auto& value = style->impl;
      painter->SetFillColor(value.GetForegroundColor());
      painter->SetStrokeColor(value.GetTextStrokeColor());
      painter->SetStrokeWidth(value.GetTextStrokeWidth());
      painter->SetFillGradient(value.GetForegroundGradient());
      painter->SetShadowList(value.GetTextShadowList());
      painter->SetTextSize(value.GetScaledTextSize());
      painter->SetTextSkew(value.GetTextSkew());
      painter->SetBold(value.GetBold());
      painter->SetItalic(value.GetItalic());
    }
    draw(canvas->impl.get(), painter.get());
    return TEXTRA_STATUS_OK;
  });
}
}  // namespace

void TEXTRA_CALL textra_canvas_destroy(textra_canvas_t* canvas) {
  Release(canvas);
}
textra_status_t TEXTRA_CALL textra_canvas_save(textra_canvas_t* canvas) {
  return OnCanvas(canvas, [&] {
    canvas->impl->Save();
    return TEXTRA_STATUS_OK;
  });
}
textra_status_t TEXTRA_CALL textra_canvas_restore(textra_canvas_t* canvas) {
  return OnCanvas(
      canvas,
      [&] {
        canvas->impl->Restore();
        return TEXTRA_STATUS_OK;
      },
      true);
}
textra_status_t TEXTRA_CALL textra_canvas_translate(textra_canvas_t* canvas,
                                                    float x, float y) {
  if (!Finite(x) || !Finite(y)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return OnCanvas(canvas, [&] {
    canvas->impl->Translate(x, y);
    return TEXTRA_STATUS_OK;
  });
}

textra_status_t TEXTRA_CALL textra_canvas_clip_rect(textra_canvas_t* canvas,
                                                    const textra_rect_t* rect,
                                                    textra_bool_t antialias) {
  if (!ValidRect(rect) || !Bool(antialias))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return OnCanvas(canvas, [&] {
    canvas->impl->ClipRect(rect->left, rect->top, rect->right, rect->bottom,
                           antialias != 0);
    return TEXTRA_STATUS_OK;
  });
}
textra_status_t TEXTRA_CALL
textra_canvas_draw_line(textra_canvas_t* canvas, float x1, float y1, float x2,
                        float y2, const textra_canvas_paint_options_t* paint) {
  if (!Finite(x1) || !Finite(y1) || !Finite(x2) || !Finite(y2))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint,
               [&](tt::ICanvasHelper* target, tt::Painter* value) {
                 target->DrawLine(x1, y1, x2, y2, value);
               });
}
textra_status_t TEXTRA_CALL
textra_canvas_draw_rect(textra_canvas_t* canvas, const textra_rect_t* rect,
                        const textra_canvas_paint_options_t* paint) {
  if (!ValidRect(rect)) return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint,
               [&](tt::ICanvasHelper* target, tt::Painter* value) {
                 target->DrawRect(rect->left, rect->top, rect->right,
                                  rect->bottom, value);
               });
}
textra_status_t TEXTRA_CALL textra_canvas_draw_round_rect(
    textra_canvas_t* canvas, const textra_rect_t* rect, float radius,
    const textra_canvas_paint_options_t* paint) {
  if (!ValidRect(rect) || !Nonnegative(radius))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint,
               [&](tt::ICanvasHelper* target, tt::Painter* value) {
                 target->DrawRoundRect(rect->left, rect->top, rect->right,
                                       rect->bottom, radius, value);
               });
}
textra_status_t TEXTRA_CALL textra_canvas_draw_circle(
    textra_canvas_t* canvas, float x, float y, float radius,
    const textra_canvas_paint_options_t* paint) {
  if (!Finite(x) || !Finite(y) || !Nonnegative(radius))
    return TEXTRA_STATUS_INVALID_ARGUMENT;
  return Paint(canvas, paint,
               [&](tt::ICanvasHelper* target, tt::Painter* value) {
                 target->DrawCircle(x, y, radius, value);
               });
}
