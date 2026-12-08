// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_CANVAS_IMPL_HPP_
#define PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_CANVAS_IMPL_HPP_

#include <include/core/SkBlurTypes.h>
#include <include/core/SkCanvas.h>
#include <include/core/SkMaskFilter.h>
#include <include/core/SkPath.h>
#include <include/core/SkTextBlob.h>

#include <textra/platform/skia/textra_skia_paint_impl.hpp>
#include <textra/platform/skia/textra_skia_typeface_impl.hpp>

namespace textra_native {
namespace skia_backend {
// Canvas remains borrowed from the host.
inline void TEXTRA_CALL DestroyCanvas(void*) {}
inline textra_status_t Path(SkPath& out, const textra_path_t* p) {
  if (!p) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto pts = p->points;
  switch (p->kind) {
    case TEXTRA_PATH_KIND_LINES:
      for (uint32_t i = 0; i < p->point_count; ++i)
        out.lineTo(pts[i].x, pts[i].y);
      break;
    case TEXTRA_PATH_KIND_ARC:
      if (p->point_count != 3) return TEXTRA_STATUS_INVALID_ARGUMENT;
      out.lineTo(pts[0].x, pts[0].y);
      out.arcTo(pts[1].x, pts[1].y, pts[2].x, pts[2].y, p->radius);
      break;
    case TEXTRA_PATH_KIND_BEZIER:
      if (p->point_count < 3 || p->point_count > 4)
        return TEXTRA_STATUS_UNSUPPORTED;
      out.lineTo(pts[0].x, pts[0].y);
      if (p->point_count == 3)
        out.quadTo(pts[1].x, pts[1].y, pts[2].x, pts[2].y);
      else
        out.cubicTo(pts[1].x, pts[1].y, pts[2].x, pts[2].y, pts[3].x, pts[3].y);
      break;
    case TEXTRA_PATH_KIND_MOVE_TO:
      if (p->point_count != 1) return TEXTRA_STATUS_INVALID_ARGUMENT;
      out.moveTo(pts[0].x, pts[0].y);
      break;
    case TEXTRA_PATH_KIND_MULTI_PATH:
      for (uint32_t i = 0; i < p->child_count; ++i) {
        auto s = Path(out, p->children + i);
        if (s) return s;
      }
      break;
    default:
      return TEXTRA_STATUS_UNSUPPORTED;
  }
  return 0;
}
inline textra_status_t TEXTRA_CALL StartPaint(void*) { return 0; }

inline textra_status_t TEXTRA_CALL EndPaint(void*) { return 0; }

inline textra_status_t TEXTRA_CALL Save(void* object) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->save();
  return 0;
}

inline textra_status_t TEXTRA_CALL Restore(void* object) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->restore();
  return 0;
}

inline textra_status_t TEXTRA_CALL Translate(void* object, float dx, float dy) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->translate(dx, dy);
  return 0;
}

inline textra_status_t TEXTRA_CALL Scale(void* object, float sx, float sy) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->scale(sx, sy);
  return 0;
}

inline textra_status_t TEXTRA_CALL Rotate(void* object, float degrees) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->rotate(degrees);
  return 0;
}

inline textra_status_t TEXTRA_CALL Skew(void* object, float sx, float sy) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->skew(sx, sy);
  return 0;
}

inline textra_status_t TEXTRA_CALL ClipRect(void* object, float left, float top,
                                            float right, float bottom,
                                            textra_bool_t antialias) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->clipRect(SkRect::MakeLTRB(left, top, right, bottom),
                   SkClipOp::kIntersect, antialias != 0);
  return 0;
}

inline textra_status_t TEXTRA_CALL Clear(void* object) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->clear(0);
  return 0;
}

inline textra_status_t TEXTRA_CALL ClearRect(void* object, float left,
                                             float top, float right,
                                             float bottom) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->save();
  canvas->clipRect(SkRect::MakeLTRB(left, top, right, bottom));
  canvas->drawColor(0, SkBlendMode::kClear);
  canvas->restore();
  return 0;
}

inline textra_status_t TEXTRA_CALL FillRect(void* object, float left, float top,
                                            float right, float bottom,
                                            uint32_t color) {
  auto canvas = static_cast<SkCanvas*>(object);
  SkPaint fill;
  fill.setColor(color);
  canvas->drawRect(SkRect::MakeLTRB(left, top, right, bottom), fill);
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawColor(void* object, uint32_t color) {
  auto canvas = static_cast<SkCanvas*>(object);
  canvas->drawColor(color);
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawLine(void* object, float x1, float y1,
                                            float x2, float y2,
                                            const textra_paint_t* paint) {
  const textra_resolved_gradient_t* paint_gradient =
      textra_paint_get_gradient(paint);
  uint32_t paint_stroke_color = 0;
  textra_paint_get_stroke_color(paint, &paint_stroke_color);
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  if (paint_gradient && !HostPaint(paint)) {
    native_paint.setShader(nullptr);
    native_paint.setColor(paint_stroke_color);
  }
  canvas->drawLine(x1, y1, x2, y2, native_paint);
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawRect(void* object, float left, float top,
                                            float right, float bottom,
                                            const textra_paint_t* paint) {
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  Draw(paint, native_paint, [&](const SkPaint& draw) {
    canvas->drawRect(SkRect::MakeLTRB(left, top, right, bottom), draw);
  });
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawOval(void* object, float left, float top,
                                            float right, float bottom,
                                            const textra_paint_t* paint) {
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  Draw(paint, native_paint, [&](const SkPaint& draw) {
    canvas->drawOval(SkRect::MakeLTRB(left, top, right, bottom), draw);
  });
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawCircle(void* object, float x, float y,
                                              float radius,
                                              const textra_paint_t* paint) {
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  Draw(paint, native_paint,
       [&](const SkPaint& draw) { canvas->drawCircle(x, y, radius, draw); });
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawArc(void* object, float left, float top,
                                           float right, float bottom,
                                           float start_angle, float sweep_angle,
                                           textra_bool_t use_center,
                                           const textra_paint_t* paint) {
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  Draw(paint, native_paint, [&](const SkPaint& draw) {
    canvas->drawArc(SkRect::MakeLTRB(left, top, right, bottom), start_angle,
                    sweep_angle, use_center != 0, draw);
  });
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawPath(void* object,
                                            const textra_path_t* path,
                                            const textra_paint_t* paint) {
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  SkPath native_path;
  auto status = Path(native_path, path);
  if (status) return status;
  Draw(paint, native_paint,
       [&](const SkPaint& draw) { canvas->drawPath(native_path, draw); });
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawArcTo(void* object, float start_x,
                                             float start_y, float mid_x,
                                             float mid_y, float end_x,
                                             float end_y, float radius,
                                             const textra_paint_t* paint) {
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  SkPath native_path;
  native_path.moveTo(start_x, start_y);
  native_path.arcTo(mid_x, mid_y, end_x, end_y, radius);
  Draw(paint, native_paint,
       [&](const SkPaint& draw) { canvas->drawPath(native_path, draw); });
  return 0;
}

inline textra_status_t TEXTRA_CALL
DrawText(void* object, const textra_font_t* font, const char* text,
         uint32_t text_bytes, float x, float y, const textra_paint_t* paint) {
  const textra_resolved_gradient_t* paint_gradient =
      textra_paint_get_gradient(paint);
  float paint_stroke_width = 0;
  textra_paint_get_stroke_width(paint, &paint_stroke_width);
  float paint_text_skew = 0;
  textra_paint_get_text_skew(paint, &paint_text_skew);
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  const auto* native_font =
      static_cast<const SkFont*>(textra_font_get_native_font(font));
  if (!native_font) return TEXTRA_STATUS_INVALID_ARGUMENT;
  const float font_size = textra_font_get_size(font);
  textra_bool_t fake_bold = TEXTRA_FALSE;
  textra_paint_get_fake_bold(paint, &fake_bold);
  textra_bool_t fake_italic = TEXTRA_FALSE;
  textra_paint_get_fake_italic(paint, &fake_italic);
  auto native_paint = Paint(paint);
  auto drawing_font = *native_font;
  drawing_font.setSkewX((fake_italic ? -0.25f : 0) + paint_text_skew);
  if (fake_bold && !paint_gradient) {
    native_paint.setStyle(SkPaint::kStrokeAndFill_Style);
    native_paint.setStrokeWidth(paint_stroke_width + font_size / 20.f);
  }
  if (paint_gradient) drawing_font.setEmbolden(fake_bold != 0);
  Draw(paint, native_paint, [&](const SkPaint& draw) {
    canvas->drawSimpleText(text, text_bytes, SkTextEncoding::kUTF8, x, y,
                           drawing_font, draw);
  });
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawGlyphs(
    void* object, const textra_font_t* font, uint32_t glyph_count,
    const uint16_t* glyphs, textra_write_direction_t, float origin_x,
    float origin_y, const float* x, const float*, const textra_paint_t* paint) {
  const textra_resolved_gradient_t* paint_gradient =
      textra_paint_get_gradient(paint);
  uint32_t paint_shadow_count = 0;
  const textra_text_shadow_t* paint_shadows =
      textra_paint_get_shadows(paint, &paint_shadow_count);
  float paint_stroke_width = 0;
  textra_paint_get_stroke_width(paint, &paint_stroke_width);
  float paint_text_skew = 0;
  textra_paint_get_text_skew(paint, &paint_text_skew);
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  const auto* native_font =
      static_cast<const SkFont*>(textra_font_get_native_font(font));
  if (!native_font) return TEXTRA_STATUS_INVALID_ARGUMENT;
  const float font_size = textra_font_get_size(font);
  textra_bool_t fake_bold = TEXTRA_FALSE;
  textra_paint_get_fake_bold(paint, &fake_bold);
  textra_bool_t fake_italic = TEXTRA_FALSE;
  textra_paint_get_fake_italic(paint, &fake_italic);
  auto native_paint = Paint(paint);
  auto drawing_font = *native_font;
  drawing_font.setSkewX((fake_italic ? -0.25f : 0) + paint_text_skew);
  if (fake_bold && !paint_gradient) {
    native_paint.setStyle(SkPaint::kStrokeAndFill_Style);
    native_paint.setStrokeWidth(paint_stroke_width + font_size / 20.f);
  }
  if (paint_gradient) drawing_font.setEmbolden(fake_bold != 0);
  if (!glyph_count) return 0;
  SkTextBlobBuilder builder;
  auto run = builder.allocRunPosH(drawing_font, static_cast<int>(glyph_count),
                                  0, nullptr);
  for (uint32_t i = 0; i < glyph_count; ++i) {
    run.glyphs[i] = glyphs[i];
    run.pos[i] = x[i];
  }
  auto blob = builder.make();
  for (uint32_t i = 0; i < paint_shadow_count; ++i) {
    auto shadow = native_paint;
    auto& s = paint_shadows[i];
    shadow.setShader(nullptr);
    shadow.setColor(s.argb);
    shadow.setMaskFilter(
        s.blur_radius
            ? SkMaskFilter::MakeBlur(kNormal_SkBlurStyle,
                                     static_cast<float>(s.blur_radius), false)
            : nullptr);
    canvas->drawTextBlob(blob, origin_x + s.offset_x, origin_y + s.offset_y,
                         shadow);
  }
  Draw(paint, native_paint, [&](const SkPaint& draw) {
    canvas->drawTextBlob(blob, origin_x, origin_y, draw);
  });
  return 0;
}

inline textra_status_t TEXTRA_CALL DrawImage(void*, const char*, float, float,
                                             float, float,
                                             const textra_paint_t*) {
  return TEXTRA_STATUS_UNSUPPORTED;
}

inline textra_status_t TEXTRA_CALL DrawImageRect(void*, const char*, float,
                                                 float, float, float, float,
                                                 float, float, float,
                                                 const textra_paint_t*,
                                                 textra_bool_t) {
  return TEXTRA_STATUS_UNSUPPORTED;
}

inline textra_status_t TEXTRA_CALL DrawRoundRect(void* object, float left,
                                                 float top, float right,
                                                 float bottom, float radius,
                                                 const textra_paint_t* paint) {
  auto canvas = static_cast<SkCanvas*>(object);
  if (!paint) return TEXTRA_STATUS_INVALID_ARGUMENT;
  auto native_paint = Paint(paint);
  Draw(paint, native_paint, [&](const SkPaint& draw) {
    canvas->drawRoundRect(SkRect::MakeLTRB(left, top, right, bottom), radius,
                          radius, draw);
  });
  return 0;
}

inline const textra_backend_canvas_api_t& CanvasApi() {
  static const textra_backend_canvas_api_t kCanvasApi = {
      sizeof(textra_backend_canvas_api_t),
      TEXTRA_ABI_VERSION,
      DestroyCanvas,
      StartPaint,
      EndPaint,
      Save,
      Restore,
      Translate,
      Scale,
      Rotate,
      Skew,
      ClipRect,
      Clear,
      ClearRect,
      FillRect,
      DrawColor,
      DrawLine,
      DrawRect,
      DrawOval,
      DrawCircle,
      DrawArc,
      DrawPath,
      DrawArcTo,
      DrawText,
      DrawGlyphs,
      DrawImage,
      DrawImageRect,
      DrawRoundRect};
  return kCanvasApi;
}
}  // namespace skia_backend
}  // namespace textra_native
#endif  // PUBLIC_TEXTRA_PLATFORM_SKIA_TEXTRA_SKIA_CANVAS_IMPL_HPP_
