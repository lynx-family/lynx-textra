// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef PUBLIC_TEXTRA_CAPI_HOST_SKIA_CALLBACKS_H_
#define PUBLIC_TEXTRA_CAPI_HOST_SKIA_CALLBACKS_H_

#include <textra/capi/platform/textra_capi_skia.h>
#include <textra/capi/textra_style.h>

#include <memory>

namespace textra_host {

class SkiaFontSource {
 public:
  explicit SkiaFontSource(const sk_sp<SkFontMgr>& manager) {
    if (!manager) return;
    options_.struct_size = sizeof(options_);
    options_.font_manager = manager.get();
    valid_ = textra_skia_font_manager_callbacks_initialize(&options_) ==
             TEXTRA_STATUS_OK;
  }
  ~SkiaFontSource() {
    if (valid_ && !adopted_)
      options_.manager_callbacks->destroy(options_.userdata,
                                          options_.font_manager);
  }
  SkiaFontSource(const SkiaFontSource&) = delete;
  SkiaFontSource& operator=(const SkiaFontSource&) = delete;
  const textra_font_manager_options_t* Get() const {
    return valid_ ? &options_ : nullptr;
  }
  void Adopt() { adopted_ = true; }

 private:
  textra_font_manager_options_t options_{};
  bool valid_ = false;
  bool adopted_ = false;
};

inline textra_status_t SetSkiaForegroundPaint(textra_style_t* style,
                                              const SkPaint& paint) {
  auto copy = std::make_unique<SkPaint>(paint);
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = copy.get();
  options.destroy = [](void*, void* value) {
    delete static_cast<SkPaint*>(value);
  };
  textra_host_paint_t* handle = nullptr;
  auto status = textra_host_paint_create(&options, &handle);
  if (status != TEXTRA_STATUS_OK) return status;
  copy.release();
  status = textra_style_set_foreground_paint(style, handle);
  textra_host_paint_destroy(handle);
  return status;
}

inline SkPaint MakeSkiaPaint(const textra_backend_paint_t& view,
                             bool* from_host = nullptr) {
  void* host = nullptr;
  const bool found =
      textra_backend_paint_get_host_object(&view, &host) == TEXTRA_STATUS_OK &&
      host;
  if (from_host) *from_host = found;
  if (!found) return textra_native::skia_backend::Paint(view);
  auto paint = *static_cast<const SkPaint*>(host);
  if (view.cap != 0) paint.setStrokeCap(static_cast<SkPaint::Cap>(view.cap));
  return paint;
}

template <typename Draw>
inline textra_status_t DrawSkiaPaint(const textra_backend_paint_t* view,
                                     Draw draw) {
  if (!view) return TEXTRA_STATUS_INVALID_ARGUMENT;
  bool from_host = false;
  auto paint = MakeSkiaPaint(*view, &from_host);
  if (from_host) {
    draw(paint);
  } else {
    textra_native::skia_backend::Draw(*view, paint, draw);
  }
  return TEXTRA_STATUS_OK;
}

inline const textra_backend_canvas_api_t& SkiaCanvasCallbacks() {
  static const auto callbacks = [] {
    auto api = textra_native::skia_backend::CanvasApi();
    // Decorations and placeholders share the host paint with glyphs.
    api.draw_line = [](void*, void* value, float x1, float y1, float x2,
                       float y2, const textra_backend_paint_t* view) {
      return DrawSkiaPaint(view, [&](const SkPaint& paint) {
        static_cast<SkCanvas*>(value)->drawLine(x1, y1, x2, y2, paint);
      });
    };
    api.draw_rect = [](void*, void* value, float left, float top, float right,
                       float bottom, const textra_backend_paint_t* view) {
      return DrawSkiaPaint(view, [&](const SkPaint& paint) {
        static_cast<SkCanvas*>(value)->drawRect(
            SkRect::MakeLTRB(left, top, right, bottom), paint);
      });
    };
    api.draw_oval = [](void*, void* value, float left, float top, float right,
                       float bottom, const textra_backend_paint_t* view) {
      return DrawSkiaPaint(view, [&](const SkPaint& paint) {
        static_cast<SkCanvas*>(value)->drawOval(
            SkRect::MakeLTRB(left, top, right, bottom), paint);
      });
    };
    api.draw_circle = [](void*, void* value, float x, float y, float radius,
                         const textra_backend_paint_t* view) {
      return DrawSkiaPaint(view, [&](const SkPaint& paint) {
        static_cast<SkCanvas*>(value)->drawCircle(x, y, radius, paint);
      });
    };
    api.draw_arc = [](void*, void* value, float left, float top, float right,
                      float bottom, float start, float sweep,
                      textra_bool_t center,
                      const textra_backend_paint_t* view) {
      return DrawSkiaPaint(view, [&](const SkPaint& paint) {
        static_cast<SkCanvas*>(value)->drawArc(
            SkRect::MakeLTRB(left, top, right, bottom), start, sweep,
            center != 0, paint);
      });
    };
    api.draw_arc_to = [](void*, void* value, float start_x, float start_y,
                         float mid_x, float mid_y, float end_x, float end_y,
                         float radius, const textra_backend_paint_t* view) {
      SkPath path;
      path.moveTo(start_x, start_y);
      path.arcTo(mid_x, mid_y, end_x, end_y, radius);
      return DrawSkiaPaint(view, [&](const SkPaint& paint) {
        static_cast<SkCanvas*>(value)->drawPath(path, paint);
      });
    };
    api.draw_path = [](void*, void* value, const textra_backend_path_t* input,
                       const textra_backend_paint_t* view) {
      SkPath path;
      auto status = textra_native::skia_backend::Path(path, input);
      if (status != TEXTRA_STATUS_OK) return status;
      return DrawSkiaPaint(view, [&](const SkPaint& paint) {
        static_cast<SkCanvas*>(value)->drawPath(path, paint);
      });
    };
    api.draw_glyphs = [](void*, void* value, void* face, uint32_t count,
                         const uint16_t* glyphs, const char*, uint32_t,
                         float origin_x, float origin_y, float* x, float*,
                         const textra_backend_paint_t* view) {
      if (!count) return TEXTRA_STATUS_OK;
      auto* canvas = static_cast<SkCanvas*>(value);
      bool from_host = false;
      auto paint = MakeSkiaPaint(*view, &from_host);
      auto font = textra_native::skia_backend::Font(face, view->text_size);
      font.setSkewX(view->italic ? -0.25f : 0);
      if (!from_host && view->gradient) {
        font.setEmbolden(view->bold != 0);
        font.setSkewX(font.getSkewX() + view->text_skew);
      }
      SkTextBlobBuilder builder;
      auto run = builder.allocRunPosH(font, count, 0, nullptr);
      for (uint32_t i = 0; i < count; ++i) {
        run.glyphs[i] = glyphs[i];
        run.pos[i] = x[i];
      }
      auto blob = builder.make();
      for (uint32_t i = 0; i < view->shadow_count; ++i) {
        const auto& shadow = view->shadows[i];
        SkPaint pass;
        pass.setColor(shadow.color);
        if (shadow.blur_radius)
          pass.setMaskFilter(SkMaskFilter::MakeBlur(kNormal_SkBlurStyle,
                                                    shadow.blur_radius, false));
        canvas->drawTextBlob(blob, origin_x, origin_y, pass);
      }
      canvas->drawTextBlob(blob, origin_x, origin_y, paint);
      if (!from_host && view->gradient && view->stroke_color) {
        paint.setShader(nullptr);
        paint.setColor(view->stroke_color);
        paint.setStrokeWidth(view->stroke_width);
        paint.setStyle(SkPaint::kStroke_Style);
        canvas->drawTextBlob(blob, origin_x, origin_y, paint);
      }
      return TEXTRA_STATUS_OK;
    };
    return api;
  }();
  return callbacks;
}

}  // namespace textra_host

#endif  // PUBLIC_TEXTRA_CAPI_HOST_SKIA_CALLBACKS_H_
