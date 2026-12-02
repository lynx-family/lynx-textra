// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#ifndef PUBLIC_TEXTRA_CAPI_HOST_SKITY_CANVAS_CALLBACKS_H_
#define PUBLIC_TEXTRA_CAPI_HOST_SKITY_CANVAS_CALLBACKS_H_

#include <textra/capi/host/skity_font_callbacks.h>
#include <textra/capi/textra_canvas.h>
#include <textra/capi/textra_style.h>

#include <algorithm>
#include <memory>
#include <skity/effect/mask_filter.hpp>
#include <skity/effect/shader.hpp>
#include <skity/skity.hpp>
#include <skity/text/text_blob.hpp>
#include <vector>

namespace textra_host {

inline textra_status_t SetSkityForegroundPaint(textra_style_t* style,
                                               const skity::Paint& paint) {
  auto copy = std::make_unique<skity::Paint>(paint);
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = copy.get();
  options.destroy = [](void*, void* value) {
    delete static_cast<skity::Paint*>(value);
  };
  textra_host_paint_t* handle = nullptr;
  auto status = textra_host_paint_create(&options, &handle);
  if (status != TEXTRA_STATUS_OK) return status;
  copy.release();
  status = textra_style_set_foreground_paint(style, handle);
  textra_host_paint_destroy(handle);
  return status;
}

struct SkityCanvasContext {
  skity::Canvas* canvas = nullptr;
  // Move glyph positions without changing the coordinate space of host paints.
  float offset_x = 0;
  float offset_y = 0;
  // Optional whole-draw paint, borrowed only for the synchronous C API call.
  const skity::Paint* paint_override = nullptr;
};

inline std::shared_ptr<skity::Shader> MakeSkityGradient(
    const textra_backend_gradient_view_t& fill) {
  std::vector<skity::Vec4> colors;
  for (uint32_t i = 0; i < fill.stop_count; ++i) {
    auto color = fill.colors[i];
    colors.push_back({((color >> 16) & 255) / 255.f,
                      ((color >> 8) & 255) / 255.f, (color & 255) / 255.f,
                      (color >> 24) / 255.f});
  }
  auto count = static_cast<int>(colors.size());
  switch (fill.type) {
    case TEXTRA_GRADIENT_TYPE_LINEAR: {
      skity::Point points[]{{fill.start.x, fill.start.y, 0, 1},
                            {fill.end.x, fill.end.y, 0, 1}};
      return skity::Shader::MakeLinear(points, colors.data(), fill.positions,
                                       count);
    }
    case TEXTRA_GRADIENT_TYPE_RADIAL: {
      float ratio = fill.radius_x == 0 || fill.radius_y == 0
                        ? 1
                        : fill.radius_x / fill.radius_y;
      auto shader = skity::Shader::MakeRadial(
          {fill.center.x, fill.center.y, 0, 1}, std::max(fill.radius_x, 1.f),
          colors.data(), fill.positions, count);
      if (shader && ratio != 1) {
        shader->SetLocalMatrix(
            skity::Matrix::Translate(fill.center.x, fill.center.y) *
            skity::Matrix::Scale(1, 1 / ratio) *
            skity::Matrix::Translate(-fill.center.x, -fill.center.y));
      }
      return shader;
    }
    case TEXTRA_GRADIENT_TYPE_CONIC: {
      auto shader = skity::Shader::MakeSweep(fill.center.x, fill.center.y, 0,
                                             360, colors.data(), fill.positions,
                                             count, skity::TileMode::kClamp, 0);
      if (shader)
        shader->SetLocalMatrix(skity::Matrix::RotateDeg(
            fill.start_angle - 90, skity::Vec2(fill.center.x, fill.center.y)));
      return shader;
    }
    default:
      return nullptr;
  }
}

struct SkityPaint {
  skity::Paint value;
  bool from_host = false;
};

inline SkityPaint MakeSkityPaint(const textra_backend_paint_t& view) {
  SkityPaint result;
  void* host = nullptr;
  if (textra_backend_paint_get_host_object(&view, &host) == TEXTRA_STATUS_OK &&
      host) {
    result.value = *static_cast<const skity::Paint*>(host);
    result.from_host = true;
  } else {
    result.value.SetFillColor(view.fill_color);
    result.value.SetStyle(skity::Paint::kFill_Style);
    if (view.stroke_color != 0) {
      result.value.SetStrokeColor(view.stroke_color);
      result.value.SetStrokeWidth(view.stroke_width);
      result.value.SetStyle(view.fill_color ? skity::Paint::kStrokeAndFill_Style
                                            : skity::Paint::kStroke_Style);
    }
    if (view.gradient) {
      result.value.SetColor(0xffffffff);
      result.value.SetStyle(skity::Paint::kFill_Style);
      result.value.SetShader(MakeSkityGradient(*view.gradient));
    }
  }
  result.value.SetTextSize(view.text_size);
  if (!result.from_host || view.cap != 0) {
    result.value.SetStrokeCap(static_cast<skity::Paint::Cap>(view.cap));
  }
  return result;
}

inline std::shared_ptr<skity::TextBlob> MakeSkityTextBlob(
    const SkityTypeface& typeface, uint32_t count, const uint16_t* glyphs,
    const float* x, const float* y, const textra_backend_paint_t& paint) {
  std::vector<skity::GlyphID> ids(glyphs, glyphs + count);
  std::vector<float> px(x, x + count), py;
  py.reserve(count);
  for (uint32_t i = 0; i < count; ++i) py.push_back(-y[i]);
  skity::Font font(typeface.face, paint.text_size);
  font.SetSubpixel(true);
  font.SetBaselineSnap(true);
  font.SetHinting(skity::Font::FontHinting::kSlight);
  font.SetEmbolden(paint.bold != 0);
  font.SetSkewX((paint.italic ? -0.25f : 0.f) + paint.text_skew);
  std::vector<skity::TextRun> runs;
  runs.emplace_back(font, ids, px, py);
  return std::make_shared<skity::TextBlob>(runs);
}

template <typename Draw>
void DrawSkityPaint(const textra_backend_paint_t& view, const SkityPaint& paint,
                    Draw draw) {
  draw(paint.value);
  if (!paint.from_host && view.gradient && view.stroke_color) {
    auto stroke = paint.value;
    stroke.SetShader(nullptr);
    stroke.SetColor(view.stroke_color);
    stroke.SetStyle(skity::Paint::kStroke_Style);
    draw(stroke);
  }
}

inline const textra_backend_canvas_api_t& SkityCanvasCallbacks() {
  static const auto callbacks = [] {
    textra_backend_canvas_api_t api{};
    api.struct_size = sizeof(api);
    api.version = TEXTRA_CANVAS_API_VERSION;
    api.save = [](void*, void* value) {
      static_cast<SkityCanvasContext*>(value)->canvas->Save();
      return TEXTRA_STATUS_OK;
    };
    api.restore = [](void*, void* value) {
      static_cast<SkityCanvasContext*>(value)->canvas->Restore();
      return TEXTRA_STATUS_OK;
    };
    api.translate = [](void*, void* value, float x, float y) {
      static_cast<SkityCanvasContext*>(value)->canvas->Translate(x, y);
      return TEXTRA_STATUS_OK;
    };
    api.scale = [](void*, void* value, float x, float y) {
      static_cast<SkityCanvasContext*>(value)->canvas->Scale(x, y);
      return TEXTRA_STATUS_OK;
    };
    api.rotate = [](void*, void* value, float angle) {
      static_cast<SkityCanvasContext*>(value)->canvas->Rotate(angle);
      return TEXTRA_STATUS_OK;
    };
    api.skew = [](void*, void* value, float x, float y) {
      static_cast<SkityCanvasContext*>(value)->canvas->Skew(x, y);
      return TEXTRA_STATUS_OK;
    };
    api.clip_rect = [](void*, void* value, float left, float top, float right,
                       float bottom, textra_bool_t) {
      static_cast<SkityCanvasContext*>(value)->canvas->ClipRect(
          skity::Rect::MakeLTRB(left, top, right, bottom));
      return TEXTRA_STATUS_OK;
    };
    api.draw_color = [](void*, void* value, uint32_t color) {
      static_cast<SkityCanvasContext*>(value)->canvas->DrawColor(color);
      return TEXTRA_STATUS_OK;
    };
    api.draw_line = [](void*, void* value, float x1, float y1, float x2,
                       float y2, const textra_backend_paint_t* view) {
      auto paint = MakeSkityPaint(*view);
      if (!paint.from_host && view->gradient) {
        paint.value.SetShader(nullptr);
        paint.value.SetColor(view->stroke_color);
      }
      static_cast<SkityCanvasContext*>(value)->canvas->DrawLine(x1, y1, x2, y2,
                                                                paint.value);
      return TEXTRA_STATUS_OK;
    };
    api.draw_rect = [](void*, void* value, float left, float top, float right,
                       float bottom, const textra_backend_paint_t* view) {
      auto* canvas = static_cast<SkityCanvasContext*>(value)->canvas;
      auto paint = MakeSkityPaint(*view);
      DrawSkityPaint(*view, paint, [&](const skity::Paint& pass) {
        canvas->DrawRect(skity::Rect::MakeLTRB(left, top, right, bottom), pass);
      });
      return TEXTRA_STATUS_OK;
    };
    api.draw_circle = [](void*, void* value, float x, float y, float radius,
                         const textra_backend_paint_t* view) {
      auto* canvas = static_cast<SkityCanvasContext*>(value)->canvas;
      auto paint = MakeSkityPaint(*view);
      DrawSkityPaint(*view, paint, [&](const skity::Paint& pass) {
        canvas->DrawCircle(x, y, radius, pass);
      });
      return TEXTRA_STATUS_OK;
    };
    api.draw_round_rect = [](void*, void* value, float left, float top,
                             float right, float bottom, float radius,
                             const textra_backend_paint_t* view) {
      auto* canvas = static_cast<SkityCanvasContext*>(value)->canvas;
      auto paint = MakeSkityPaint(*view);
      DrawSkityPaint(*view, paint, [&](const skity::Paint& pass) {
        canvas->DrawRoundRect(skity::Rect::MakeLTRB(left, top, right, bottom),
                              radius, radius, pass);
      });
      return TEXTRA_STATUS_OK;
    };
    api.draw_glyphs = [](void*, void* value, void* face, uint32_t count,
                         const uint16_t* glyphs, const char*, uint32_t,
                         float origin_x, float origin_y, float* x, float* y,
                         const textra_backend_paint_t* view) {
      auto& context = *static_cast<SkityCanvasContext*>(value);
      auto paint = MakeSkityPaint(*view);
      if (context.paint_override) {
        paint.value = *context.paint_override;
        paint.value.SetTextSize(view->text_size);
        if (view->cap != 0)
          paint.value.SetStrokeCap(static_cast<skity::Paint::Cap>(view->cap));
        paint.from_host = true;
      }
      auto blob = MakeSkityTextBlob(*static_cast<SkityTypeface*>(face), count,
                                    glyphs, x, y, *view);
      origin_x += context.offset_x;
      origin_y += context.offset_y;
      for (uint32_t i = 0; i < view->shadow_count; ++i) {
        auto shadow_paint = paint.value;
        const auto& shadow = view->shadows[i];
        if (!paint.from_host && view->gradient) shadow_paint.SetShader(nullptr);
        shadow_paint.SetColor(shadow.color);
        if (shadow.blur_radius != 0)
          shadow_paint.SetMaskFilter(skity::MaskFilter::MakeBlur(
              skity::BlurStyle::kNormal, shadow.blur_radius));
        context.canvas->DrawTextBlob(blob, origin_x + shadow.offset_x,
                                     origin_y + shadow.offset_y, shadow_paint);
      }
      DrawSkityPaint(*view, paint, [&](const skity::Paint& pass) {
        context.canvas->DrawTextBlob(blob, origin_x, origin_y, pass);
      });
      return TEXTRA_STATUS_OK;
    };
    return api;
  }();
  return callbacks;
}

}  // namespace textra_host
#endif  // PUBLIC_TEXTRA_CAPI_HOST_SKITY_CANVAS_CALLBACKS_H_
