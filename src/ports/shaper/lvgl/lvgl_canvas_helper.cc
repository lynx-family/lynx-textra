// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include "src/ports/native/lvgl/lvgl_canvas_helper.h"

#include <lvgl/src/draw/lv_draw.h>
#include <lvgl/src/draw/lv_draw_arc.h>
#include <lvgl/src/draw/lv_draw_label.h>
#include <lvgl/src/draw/lv_draw_line.h>
#include <lvgl/src/draw/lv_draw_rect.h>
#include <lvgl/src/draw/lv_draw_vector.h>
#include <lvgl/src/misc/lv_area.h>
#include <lvgl/src/misc/lv_area_private.h>

#include <cmath>

#include "src/capi/textra_paint_internal.h"
#include "src/ports/native/lvgl/lvgl_typeface.h"
#include "src/textlayout/backend_resources.h"

#define RELAX_USE_LV_MATRIX 0

namespace ttoffice {
namespace tttext {
namespace lvgl_cpp_detail {

lv_color_t ToLvColor(textra_color_t color) {
  return lv_color_make(textra_color_get_red(color), textra_color_get_green(color), textra_color_get_blue(color));
}

lv_opa_t ToLvOpa(textra_color_t color) {
  return static_cast<lv_opa_t>(textra_color_get_alpha(color));
}

textra_color_t ResolveLineColor(const textra_paint_t* painter) {
  if (painter == nullptr) {
    return TEXTRA_COLOR_TRANSPARENT;
  }
  auto stroke_color = textra_color_t(painter->stroke_color);
  if (painter->has_stroke_color) {
    return stroke_color;
  }
  return textra_color_t(painter->fill_color);
}

int32_t NormalizeLineWidth(float width) {
  if (width <= 0.f) {
    return 1;
  }
  return std::max<int32_t>(1, static_cast<int32_t>(std::lround(width)));
}

uint8_t ShouldRoundCap(textra_paint_cap_t cap) {
  return cap == TEXTRA_PAINT_CAP_ROUND ? 1 : 0;
}

bool InitRectDscFromPainter(lv_draw_rect_dsc_t* rect_dsc,
                            const textra_paint_t* painter) {
  if (rect_dsc == nullptr || painter == nullptr) {
    return false;
  }
  auto fill_color = textra_color_t(painter->fill_color);
  auto stroke_color = textra_color_t(painter->stroke_color);
  if (!painter->has_fill_color && !painter->has_stroke_color) {
    return false;
  }
  lv_draw_rect_dsc_init(rect_dsc);
  if (painter->has_fill_color) {
    rect_dsc->bg_color = ToLvColor(fill_color);
    rect_dsc->bg_opa = ToLvOpa(fill_color);
  } else {
    rect_dsc->bg_opa = LV_OPA_TRANSP;
  }
  if (painter->has_stroke_color) {
    rect_dsc->border_color = ToLvColor(stroke_color);
    rect_dsc->border_opa = ToLvOpa(stroke_color);
    rect_dsc->border_width = NormalizeLineWidth(painter->stroke_width);
    rect_dsc->border_side = LV_BORDER_SIDE_FULL;
  } else {
    rect_dsc->border_width = 0;
    rect_dsc->border_opa = LV_OPA_TRANSP;
  }
  return true;
}

}  // namespace lvgl_cpp_detail

namespace lvgl_canvas {
void ApplyMatrixToLayer(State& state);
lv_fpoint_t TransformPoint(State& state, float x, float y);
lv_area_t TransformRectToArea(State& state, float left, float top, float right,
                              float bottom);
void StartPaint(State& state);
void EndPaint(State& state);
void Save(State& state);
void Restore(State& state);
void Translate(State& state, float dx, float dy);
void Scale(State& state, float sx, float sy);
void Rotate(State& state, float degrees);
void Skew(State& state, float sx, float sy);
void ClipRect(State& state, float left, float top, float right, float bottom,
              bool doAntiAlias);
void Clear(State& state);
void ClearRect(State& state, float left, float top, float right, float bottom);
void FillRect(State& state, float left, float top, float right, float bottom,
              uint32_t color);
void DrawColor(State& state, uint32_t color);
void DrawLine(State& state, float x1, float y1, float x2, float y2,
              const textra_paint_t* painter);
void DrawRect(State& state, float left, float top, float right, float bottom,
              const textra_paint_t* painter);
void DrawRoundRect(State& state, float left, float top, float right,
                   float bottom, float radius, const textra_paint_t* painter);
void DrawOval(State& state, float left, float top, float right, float bottom,
              const textra_paint_t* painter);
void DrawCircle(State& state, float x, float y, float radius,
                const textra_paint_t* painter);
void DrawArc(State& state, float left, float top, float right, float bottom,
             float startAngle, float sweepAngle, bool useCenter,
             const textra_paint_t* painter);
void DrawPath(State& state, const textra_path_t* path,
              const textra_paint_t* painter);
void DrawArcTo(State& state, float start_x, float start_y, float mid_x,
               float mid_y, float end_x, float end_y, float radius,
               const textra_paint_t* painter);
void DrawText(State& state, const void* font, const char* text,
              uint32_t text_bytes, float x, float y,
              const textra_paint_t* painter);
void DrawGlyphs(State& state, const void* font, uint32_t glyph_count,
                const uint16_t* glyphs, textra_write_direction_t direction,
                float origin_x, float origin_y, const float* x, const float* y,
                const textra_paint_t* painter);

void DrawImage(State& state, const char* src, float left, float top,
               float right, float bottom, const textra_paint_t* painter);
void DrawImageRect(State& state, const char* src, float src_left, float src_top,
                   float src_right, float src_bottom, float dst_left,
                   float dst_top, float dst_right, float dst_bottom,
                   const textra_paint_t* painter, bool srcRectPercent);
void ApplyMatrixToLayer(State& state) {
#if RELAX_USE_LV_MATRIX
  if (state.layer_ != nullptr) {
    state.layer_->matrix = state.current_;
  }
#endif
}
lv_fpoint_t TransformPoint(State& state, float x, float y) {
  lv_fpoint_t point{x, y};
  lv_matrix_transform_point(&state.current_, &point);
  return point;
}
lv_area_t TransformRectToArea(State& state, float left, float top, float right,
                              float bottom) {
#if !RELAX_USE_LV_MATRIX
  auto p1 = TransformPoint(state, left, top);
  auto p2 = TransformPoint(state, right, top);
  auto p3 = TransformPoint(state, right, bottom);
  auto p4 = TransformPoint(state, left, bottom);
  float min_x = std::min(std::min(p1.x, p2.x), std::min(p3.x, p4.x));
  float max_x = std::max(std::max(p1.x, p2.x), std::max(p3.x, p4.x));
  float min_y = std::min(std::min(p1.y, p2.y), std::min(p3.y, p4.y));
  float max_y = std::max(std::max(p1.y, p2.y), std::max(p3.y, p4.y));
  lv_area_t coords;
  coords.x1 = static_cast<int32_t>(std::lround(min_x));
  coords.y1 = static_cast<int32_t>(std::lround(min_y));
  coords.x2 = static_cast<int32_t>(std::lround(max_x));
  coords.y2 = static_cast<int32_t>(std::lround(max_y));
  return coords;
#else
  return lv_area_t{static_cast<int32_t>(std::lround(left)),
                   static_cast<int32_t>(std::lround(top)),
                   static_cast<int32_t>(std::lround(right)),
                   static_cast<int32_t>(std::lround(bottom))};
#endif
}
void StartPaint(State& state) {
  lv_matrix_identity(&state.current_);
  state.stack_.clear();
  state.clip_stack_.clear();
  ApplyMatrixToLayer(state);
}
void EndPaint(State& state) {}
void Save(State& state) {
  state.stack_.push_back(state.current_);
  if (state.layer_ != nullptr) {
    state.clip_stack_.push_back(state.layer_->_clip_area);
  }
}
void Restore(State& state) {
  if (state.stack_.empty()) {
    return;
  }
  state.current_ = state.stack_.back();
  state.stack_.pop_back();
  ApplyMatrixToLayer(state);

  if (state.layer_ != nullptr && !state.clip_stack_.empty()) {
    state.layer_->_clip_area = state.clip_stack_.back();
    state.clip_stack_.pop_back();
  }
}
void Translate(State& state, float dx, float dy) {
  lv_matrix_translate(&state.current_, dx, dy);
  ApplyMatrixToLayer(state);
}
void Scale(State& state, float sx, float sy) {
  lv_matrix_scale(&state.current_, sx, sy);
  ApplyMatrixToLayer(state);
}
void Rotate(State& state, float degrees) {
  lv_matrix_rotate(&state.current_, degrees);
  ApplyMatrixToLayer(state);
}
void Skew(State& state, float sx, float sy) {
  lv_matrix_skew(&state.current_, sx, sy);
  ApplyMatrixToLayer(state);
}
void ClipRect(State& state, float left, float top, float right, float bottom,
              bool doAntiAlias) {
  if (state.layer_ == nullptr) {
    return;
  }
  auto p1 = TransformPoint(state, left, top);
  auto p2 = TransformPoint(state, right, top);
  auto p3 = TransformPoint(state, right, bottom);
  auto p4 = TransformPoint(state, left, bottom);
  float min_x = std::min(std::min(p1.x, p2.x), std::min(p3.x, p4.x));
  float max_x = std::max(std::max(p1.x, p2.x), std::max(p3.x, p4.x));
  float min_y = std::min(std::min(p1.y, p2.y), std::min(p3.y, p4.y));
  float max_y = std::max(std::max(p1.y, p2.y), std::max(p3.y, p4.y));
  lv_area_t clip_area;
  clip_area.x1 = static_cast<int32_t>(std::lround(min_x));
  clip_area.y1 = static_cast<int32_t>(std::lround(min_y));
  clip_area.x2 = static_cast<int32_t>(std::lround(max_x));
  clip_area.y2 = static_cast<int32_t>(std::lround(max_y));
  lv_area_t intersected;
  if (lv_area_intersect(&intersected, &state.layer_->_clip_area, &clip_area)) {
    state.layer_->_clip_area = intersected;
  } else {
    state.layer_->_clip_area.x1 = clip_area.x1;
    state.layer_->_clip_area.y1 = clip_area.y1;
    state.layer_->_clip_area.x2 = clip_area.x1 - 1;
    state.layer_->_clip_area.y2 = clip_area.y1 - 1;
  }
}
void Clear(State& state) {
  if (state.layer_ == nullptr || state.layer_->draw_buf == nullptr) {
    return;
  }
  lv_draw_buf_clear(state.layer_->draw_buf, nullptr);
}
void ClearRect(State& state, float left, float top, float right, float bottom) {
  printf("ClearRect is not implemented~\n");
}
void FillRect(State& state, float left, float top, float right, float bottom,
              uint32_t color) {
  printf("FillRect is not implemented~\n");
}
void DrawColor(State& state, uint32_t color) {
  if (state.layer_ == nullptr) {
    return;
  }
  lv_draw_rect_dsc_t rect_dsc;
  lv_draw_rect_dsc_init(&rect_dsc);
  textra_color_t tt_color(color);
  rect_dsc.bg_color = lvgl_cpp_detail::ToLvColor(tt_color);
  rect_dsc.bg_opa = lvgl_cpp_detail::ToLvOpa(tt_color);
  rect_dsc.border_width = 0;
  rect_dsc.border_opa = LV_OPA_TRANSP;
  lv_draw_rect(state.layer_, &rect_dsc, &state.layer_->buf_area);
}
void DrawLine(State& state, float x1, float y1, float x2, float y2,
              const textra_paint_t* painter) {
  if (state.layer_ == nullptr || painter == nullptr) {
    return;
  }
  auto color = lvgl_cpp_detail::ResolveLineColor(painter);
  if (color == TEXTRA_COLOR_TRANSPARENT) {
    return;
  }
  lv_draw_line_dsc_t line_dsc;
  lv_draw_line_dsc_init(&line_dsc);
  auto p1 = TransformPoint(state, x1, y1);
  auto p2 = TransformPoint(state, x2 + 1, y2 + 1);
  line_dsc.p1.x = static_cast<int32_t>(std::lround(p1.x));
  line_dsc.p1.y = static_cast<int32_t>(std::lround(p1.y));
  line_dsc.p2.x = static_cast<int32_t>(std::lround(p2.x));
  line_dsc.p2.y = static_cast<int32_t>(std::lround(p2.y));
  line_dsc.color = lvgl_cpp_detail::ToLvColor(color);
  line_dsc.opa = lvgl_cpp_detail::ToLvOpa(color);
  line_dsc.width = lvgl_cpp_detail::NormalizeLineWidth(painter->stroke_width);
  line_dsc.round_start = lvgl_cpp_detail::ShouldRoundCap(
      static_cast<textra_paint_cap_t>(painter->cap));
  line_dsc.round_end = line_dsc.round_start;
  lv_draw_line(state.layer_, &line_dsc);
}
void DrawRect(State& state, float left, float top, float right, float bottom,
              const textra_paint_t* painter) {
  if (state.layer_ == nullptr || painter == nullptr) {
    return;
  }
  lv_draw_rect_dsc_t rect_dsc;
  if (!lvgl_cpp_detail::InitRectDscFromPainter(&rect_dsc, painter)) {
    return;
  }
  lv_area_t coords = TransformRectToArea(state, left, top, right, bottom);
  lv_draw_rect(state.layer_, &rect_dsc, &coords);
}
void DrawRoundRect(State& state, float left, float top, float right,
                   float bottom, float radius, const textra_paint_t* painter) {
  if (state.layer_ == nullptr || painter == nullptr) {
    return;
  }
  lv_draw_rect_dsc_t rect_dsc;
  if (!lvgl_cpp_detail::InitRectDscFromPainter(&rect_dsc, painter)) {
    return;
  }
  rect_dsc.radius = static_cast<int32_t>(std::lround(radius));
  lv_area_t coords = TransformRectToArea(state, left, top, right, bottom);
  lv_draw_rect(state.layer_, &rect_dsc, &coords);
}
void DrawOval(State& state, float left, float top, float right, float bottom,
              const textra_paint_t* painter) {
  printf("DrawOval is not implemented~\n");
}
void DrawCircle(State& state, float x, float y, float radius,
                const textra_paint_t* painter) {
  if (state.layer_ == nullptr || painter == nullptr || radius <= 0.0f) {
    return;
  }
  lv_draw_rect_dsc_t rect_dsc;
  if (!lvgl_cpp_detail::InitRectDscFromPainter(&rect_dsc, painter)) {
    return;
  }
  rect_dsc.radius = LV_RADIUS_CIRCLE;
  lv_area_t coords = TransformRectToArea(state, x - radius, y - radius,
                                         x + radius, y + radius);
  lv_draw_rect(state.layer_, &rect_dsc, &coords);
}
void DrawArc(State& state, float left, float top, float right, float bottom,
             float startAngle, float sweepAngle, bool useCenter,
             const textra_paint_t* painter) {
  if (state.layer_ == nullptr || painter == nullptr) {
    return;
  }
  auto color = lvgl_cpp_detail::ResolveLineColor(painter);
  if (color == TEXTRA_COLOR_TRANSPARENT) {
    return;
  }
  lv_area_t area = TransformRectToArea(state, left, top, right, bottom);
  int32_t width = area.x2 - area.x1 + 1;
  int32_t height = area.y2 - area.y1 + 1;
  int32_t radius = LV_MIN(width, height) / 2;
  if (radius <= 0) {
    return;
  }
  lv_draw_arc_dsc_t arc_dsc;
  lv_draw_arc_dsc_init(&arc_dsc);
  arc_dsc.color = lvgl_cpp_detail::ToLvColor(color);
  arc_dsc.opa = lvgl_cpp_detail::ToLvOpa(color);
  arc_dsc.width = lvgl_cpp_detail::NormalizeLineWidth(painter->stroke_width);
  arc_dsc.rounded = lvgl_cpp_detail::ShouldRoundCap(
      static_cast<textra_paint_cap_t>(painter->cap));
  arc_dsc.center.x = area.x1 + width / 2;
  arc_dsc.center.y = area.y1 + height / 2;
  arc_dsc.radius = static_cast<uint16_t>(radius);
  arc_dsc.start_angle = static_cast<int16_t>(std::lround(startAngle));
  arc_dsc.end_angle =
      static_cast<int16_t>(std::lround(startAngle + sweepAngle));
  lv_draw_arc(state.layer_, &arc_dsc);
}
void DrawPath(State& state, const textra_path_t* path,
              const textra_paint_t* painter) {
  printf("DrawPath is not implemented~\n");
}
void DrawArcTo(State& state, float start_x, float start_y, float mid_x,
               float mid_y, float end_x, float end_y, float radius,
               const textra_paint_t* painter) {
  printf("DrawArcTo is not implemented~\n");
}
void DrawText(State& state, const void* font, const char* text,
              uint32_t text_bytes, float x, float y,
              const textra_paint_t* painter) {
  printf("DrawText is not implemented~\n");
}
void DrawGlyphs(State& state, const void* font, uint32_t glyph_count,
                const uint16_t* glyphs, textra_write_direction_t direction,
                float origin_x, float origin_y, const float* x, const float* y,
                const textra_paint_t* painter) {
  if (state.layer_ == nullptr || painter == nullptr) {
    return;
  }
  textra_color_t color = lvgl_cpp_detail::ResolveLineColor(painter);
  if (color == TEXTRA_COLOR_TRANSPARENT) {
    return;
  }

  auto* font_state = static_cast<lvgl_font::State*>(const_cast<void*>(font));
  lv_draw_letter_dsc_t letter_dsc;
  lv_draw_letter_dsc_init(&letter_dsc);
  letter_dsc.color = lvgl_cpp_detail::ToLvColor(color);
  letter_dsc.opa = lvgl_cpp_detail::ToLvOpa(color);
  letter_dsc.font = lvgl_font::Select(*font_state, painter->text_size);
  if (painter->underline) {
    letter_dsc.decor = LV_TEXT_DECOR_UNDERLINE;
  }
  auto xx = origin_x;
  auto yy = origin_y;

  uint32_t idx = 0;
  char32_t char32 = 0;
  while (idx < glyph_count) {
    lv_point_t point = {static_cast<int32_t>(std::lround(xx + x[idx])),
                        static_cast<int32_t>(std::lround(yy + y[idx]))};
    char32 = glyphs[idx++];
    if (char32 >= 0xd800 && char32 <= 0xdbff && idx < glyph_count &&
        glyphs[idx] >= 0xdc00 && glyphs[idx] <= 0xdfff) {
      char32 = 0x10000 + ((char32 - 0xd800) << 10) + (glyphs[idx++] - 0xdc00);
    }
    letter_dsc.unicode = static_cast<uint32_t>(char32);
    letter_dsc.color =
        lv_color_hex(textra_color_t(painter->fill_color));
    lv_draw_letter(state.layer_, &letter_dsc, &point);
  }
}

void DrawImage(State& state, const char* src, float left, float top,
               float right, float bottom, const textra_paint_t* painter) {
  printf("DrawImage is not implemented~\n");
}
void DrawImageRect(State& state, const char* src, float src_left, float src_top,
                   float src_right, float src_bottom, float dst_left,
                   float dst_top, float dst_right, float dst_bottom,
                   const textra_paint_t* painter, bool srcRectPercent) {
  printf("DrawImageRect is not implemented~\n");
}
const textra_backend_canvas_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_canvas_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;

    a.destroy = [](void* p) { delete static_cast<State*>(p); };
    a.start_paint = [](void* p) -> textra_status_t {
      StartPaint(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.end_paint = [](void* p) -> textra_status_t {
      EndPaint(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.save = [](void* p) -> textra_status_t {
      Save(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.restore = [](void* p) -> textra_status_t {
      Restore(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.translate = [](void* p, float dx, float dy) -> textra_status_t {
      Translate(*static_cast<State*>(p), dx, dy);
      return TEXTRA_STATUS_OK;
    };
    a.scale = [](void* p, float sx, float sy) -> textra_status_t {
      Scale(*static_cast<State*>(p), sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.rotate = [](void* p, float degrees) -> textra_status_t {
      Rotate(*static_cast<State*>(p), degrees);
      return TEXTRA_STATUS_OK;
    };
    a.skew = [](void* p, float sx, float sy) -> textra_status_t {
      Skew(*static_cast<State*>(p), sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.clip_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t doAntiAlias) -> textra_status_t {
      ClipRect(*static_cast<State*>(p), left, top, right, bottom,
               doAntiAlias != 0);
      return TEXTRA_STATUS_OK;
    };
    a.clear = [](void* p) -> textra_status_t {
      Clear(*static_cast<State*>(p));
      return TEXTRA_STATUS_OK;
    };
    a.clear_rect = [](void* p, float left, float top, float right,
                      float bottom) -> textra_status_t {
      ClearRect(*static_cast<State*>(p), left, top, right, bottom);
      return TEXTRA_STATUS_OK;
    };
    a.fill_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t color) -> textra_status_t {
      FillRect(*static_cast<State*>(p), left, top, right, bottom, color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_color = [](void* p, uint32_t color) -> textra_status_t {
      DrawColor(*static_cast<State*>(p), color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_line = [](void* p, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawLine(*static_cast<State*>(p), x1, y1, x2, y2, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_rect = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawRect(*static_cast<State*>(p), left, top, right, bottom, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_oval = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawOval(*static_cast<State*>(p), left, top, right, bottom, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_circle = [](void* p, float x, float y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawCircle(*static_cast<State*>(p), x, y, radius, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc = [](void* p, float left, float top, float right, float bottom,
                    float startAngle, float sweepAngle, uint32_t useCenter,
                    const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawArc(*static_cast<State*>(p), left, top, right, bottom, startAngle,
              sweepAngle, useCenter != 0, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_path = [](void* p, const textra_path_t* path,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawPath(*static_cast<State*>(p), path, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc_to = [](void* p, float start_x, float start_y, float mid_x,
                       float mid_y, float end_x, float end_y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawArcTo(*static_cast<State*>(p), start_x, start_y, mid_x, mid_y, end_x,
                end_y, radius, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_text = [](void* p, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      auto resolved_paint = *painter;
      resolved_paint.text_size = font->font_size;
      painter = &resolved_paint;
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawText(*static_cast<State*>(p), font->typeface->native_font, text,
               text_bytes, x, y, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_glyphs = [](void* p, const textra_font_t* font, uint32_t glyph_count,
                       const uint16_t* glyphs,
                       textra_write_direction_t direction, float origin_x,
                       float origin_y, const float* x, const float* y,
                       const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      auto resolved_paint = *painter;
      resolved_paint.text_size = font->font_size;
      painter = &resolved_paint;
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawGlyphs(*static_cast<State*>(p), font->typeface->native_font,
                 glyph_count, glyphs, direction, origin_x, origin_y, x, y,
                 painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_image = [](void* p, const char* src, float left, float top,
                      float right, float bottom,
                      const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawImage(*static_cast<State*>(p), src, left, top, right, bottom,
                painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_image_rect = [](void* p, const char* src, float src_left,
                           float src_top, float src_right, float src_bottom,
                           float dst_left, float dst_top, float dst_right,
                           float dst_bottom, const textra_paint_t* painter,
                           uint32_t srcRectPercent) -> textra_status_t {
      DrawImageRect(*static_cast<State*>(p), src, src_left, src_top, src_right,
                    src_bottom, dst_left, dst_top, dst_right, dst_bottom,
                    painter, srcRectPercent != 0);
      return TEXTRA_STATUS_OK;
    };
    a.draw_round_rect = [](void* p, float left, float top, float right,
                           float bottom, float radius,
                           const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawRoundRect(*static_cast<State*>(p), left, top, right, bottom, radius,
                    painter);
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
Canvas MakeCanvas(lv_layer_t* layer) {
  auto state = std::make_unique<State>();
  state->layer_ = layer;
  lv_matrix_identity(&state->current_);
  ApplyMatrixToLayer(*state);
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.callbacks = &Callbacks();
  options.native_canvas = state.get();
  state.release();
  return options;
}
}  // namespace lvgl_canvas
}  // namespace tttext
}  // namespace ttoffice
