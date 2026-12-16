// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_PAINT_IMPL_HPP_
#define PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_PAINT_IMPL_HPP_

#include <include/core/SkPaint.h>
#include <textra/textra_paint.h>

#include <textra/platform/skia/textra_skia_gradient_impl.hpp>

namespace textra_native {
namespace skia_backend {
inline const SkPaint* HostPaint(const textra_paint_t* p) {
  void* object = nullptr;
  textra_paint_get_host_object(p, &object);
  return static_cast<const SkPaint*>(object);
}
inline SkPaint Paint(const textra_paint_t* p) {
  textra_paint_cap_t p_cap = 0;
  textra_paint_get_cap(p, &p_cap);
  uint32_t p_fill_color = 0;
  textra_paint_get_fill_color(p, &p_fill_color);
  const textra_resolved_gradient_t* p_gradient = textra_paint_get_gradient(p);
  textra_paint_join_t p_join = 0;
  textra_paint_get_join(p, &p_join);
  uint32_t p_stroke_color = 0;
  textra_paint_get_stroke_color(p, &p_stroke_color);
  float p_stroke_miter = 0;
  textra_paint_get_stroke_miter(p, &p_stroke_miter);
  float p_stroke_width = 0;
  textra_paint_get_stroke_width(p, &p_stroke_width);
  const auto* host = HostPaint(p);
  SkPaint out = host ? *host : SkPaint();
  if (!host) out.setAntiAlias(true);
  out.setStrokeCap(static_cast<SkPaint::Cap>(p_cap));
  out.setStrokeJoin(static_cast<SkPaint::Join>(p_join));
  out.setStrokeMiter(p_stroke_miter);
  out.setStrokeWidth(p_stroke_width);
  if (host) return out;
  if (textra_paint_has_fill_color(p)) {
    out.setColor(p_fill_color);
    out.setStyle(SkPaint::kFill_Style);
  }
  if (textra_paint_has_stroke_color(p) && !textra_paint_has_fill_color(p) &&
      !p_gradient) {
    out.setColor(p_stroke_color);
    out.setStyle(SkPaint::kStroke_Style);
  }
  if (p_gradient) {
    out.setStyle(SkPaint::kFill_Style);
    out.setColor(SK_ColorWHITE);
    out.setShader(MakeSkiaGradient(*p_gradient));
  }
  return out;
}
template <class F>
inline void Draw(const textra_paint_t* p, const SkPaint& paint, F draw) {
  const textra_resolved_gradient_t* p_gradient = textra_paint_get_gradient(p);
  uint32_t p_stroke_color = 0;
  textra_paint_get_stroke_color(p, &p_stroke_color);
  if (HostPaint(p)) {
    draw(paint);
    return;
  }
  if (p_gradient || paint.getColor() != 0) draw(paint);
  if ((p_gradient || textra_paint_has_fill_color(p)) &&
      textra_paint_has_stroke_color(p) && p_stroke_color) {
    auto stroke = paint;
    stroke.setShader(nullptr);
    stroke.setColor(p_stroke_color);
    stroke.setStyle(SkPaint::kStroke_Style);
    draw(stroke);
  }
}
}  // namespace skia_backend
}  // namespace textra_native
#endif  // PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_PAINT_IMPL_HPP_
