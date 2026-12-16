// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_PORTS_NATIVE_ARK_GRAPHICS_AG_CANVAS_HELPER_H_
#define SRC_PORTS_NATIVE_ARK_GRAPHICS_AG_CANVAS_HELPER_H_
#include <multimedia/image_framework/image/image_source_native.h>
#include <native_drawing/drawing_brush.h>
#include <native_drawing/drawing_canvas.h>
#include <native_drawing/drawing_color.h>
#include <native_drawing/drawing_font.h>
#include <native_drawing/drawing_path.h>
#include <native_drawing/drawing_pen.h>
#include <native_drawing/drawing_pixel_map.h>
#include <native_drawing/drawing_point.h>
#include <native_drawing/drawing_rect.h>
#include <native_drawing/drawing_round_rect.h>
#include <native_drawing/drawing_sampling_options.h>
#include <native_drawing/drawing_text_blob.h>
#include <textra/textra_color.h>
#include <textra/textra_paint.h>

#include <memory>

#include "src/capi/textra_paint_internal.h"
#include "src/ports/native/ark_graphics/ag_gradient.h"
#include "src/ports/native/ark_graphics/ag_typeface_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_definition.h"
#include "src/textlayout/macro.h"

namespace ttoffice {
namespace tttext {
namespace ag_canvas {
struct State {
  OH_Drawing_Canvas* canvas_ = nullptr;
};
struct ShapePainter {
  OH_Drawing_Brush* brush;
  OH_Drawing_Pen* pen;
};
inline void StartPaint(State& state);
inline void EndPaint(State& state);
inline void Save(State& state);
inline void Restore(State& state);
inline void Translate(State& state, float dx, float dy);
inline void Scale(State& state, float sx, float sy);
inline void Rotate(State& state, float degrees);
inline void Skew(State& state, float sx, float sy);
inline void ClipRect(State& state, float left, float top, float right,
                     float bottom, bool doAntiAlias);
inline void Clear(State& state);
inline void ClearRect(State& state, float left, float top, float right,
                      float bottom);
inline void FillRect(State& state, float left, float top, float right,
                     float bottom, uint32_t color);
inline void DrawColor(State& state, uint32_t color);
inline void DrawLine(State& state, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter);
inline void DrawRect(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter);
inline void DrawRoundRect(State& state, float left, float top, float right,
                          float bottom, float radius,
                          const textra_paint_t* painter);
inline void DrawOval(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter);
inline void DrawCircle(State& state, float x, float y, float radius,
                       const textra_paint_t* painter);
inline void DrawArc(State& state, float left, float top, float right,
                    float bottom, float startAngle, float sweepAngle,
                    bool useCenter, const textra_paint_t* painter);
inline void BuildPath(State& state, OH_Drawing_Path* target,
                      const textra_path_t* path) {
  if (!path) return;
  switch (path->kind) {
    case TEXTRA_PATH_KIND_MOVE_TO:
      if (path->point_count)
        OH_Drawing_PathMoveTo(target, path->points[0].x, path->points[0].y);
      break;
    case TEXTRA_PATH_KIND_LINES:
      for (uint32_t i = 0; i < path->point_count; ++i)
        OH_Drawing_PathLineTo(target, path->points[i].x, path->points[i].y);
      break;
    case TEXTRA_PATH_KIND_BEZIER:
      if (path->point_count < 3) return;
      OH_Drawing_PathLineTo(target, path->points[0].x, path->points[0].y);
      if (path->point_count == 3)
        OH_Drawing_PathQuadTo(target, path->points[1].x, path->points[1].y,
                              path->points[2].x, path->points[2].y);
      else
        OH_Drawing_PathCubicTo(target, path->points[1].x, path->points[1].y,
                               path->points[2].x, path->points[2].y,
                               path->points[3].x, path->points[3].y);
      break;
    case TEXTRA_PATH_KIND_MULTI_PATH:
      for (uint32_t i = 0; i < path->child_count; ++i)
        BuildPath(state, target, &path->children[i]);
      break;
    case TEXTRA_PATH_KIND_ARC:
      TTASSERT(false);
      break;
  }
}
inline void DrawPath(State& state, const textra_path_t* path,
                     const textra_paint_t* painter);
inline void DrawArcTo(State& state, float start_x, float start_y, float mid_x,
                      float mid_y, float end_x, float end_y, float radius,
                      const textra_paint_t* painter);
inline void DrawText(State& state, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter);
inline void DrawGlyphs(State& state, const textra_font_t* font,
                       uint32_t glyph_count, const uint16_t* glyphs,
                       textra_write_direction_t direction, float origin_x,
                       float origin_y, const float* x, const float* y,
                       const textra_paint_t* painter);

inline void DrawImage(State& state, const char* src, float left, float top,
                      float right, float bottom, const textra_paint_t* painter);
inline void DrawImageRect(State& state, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent = false);
inline ShapePainter AttachShapePainter(State& state,
                                       const textra_paint_t* painter);
inline OH_Drawing_PenLineCapStyle ToAGPenLineCap(State& state,
                                                 textra_paint_cap_t cap);
inline void DetachShapePainter(State& state, const ShapePainter& painter);
inline void StartPaint(State& state) {}
inline void EndPaint(State& state) {}
inline void Save(State& state) { OH_Drawing_CanvasSave(state.canvas_); }
inline void Restore(State& state) { OH_Drawing_CanvasRestore(state.canvas_); }
inline void Translate(State& state, float dx, float dy) {
  OH_Drawing_CanvasTranslate(state.canvas_, dx, dy);
}
inline void Scale(State& state, float sx, float sy) {
  OH_Drawing_CanvasScale(state.canvas_, sx, sy);
}
inline void Rotate(State& state, float degrees) {}
inline void Skew(State& state, float sx, float sy) {}
inline void ClipRect(State& state, float left, float top, float right,
                     float bottom, bool doAntiAlias) {
  auto* rect = OH_Drawing_RectCreate(left, top, right, bottom);
  OH_Drawing_CanvasClipRect(state.canvas_, rect, INTERSECT, doAntiAlias);
  OH_Drawing_RectDestroy(rect);
}
inline void Clear(State& state) {
  OH_Drawing_CanvasClear(state.canvas_, 0xFFFFFFFF);
}
inline void ClearRect(State& state, float left, float top, float right,
                      float bottom) {
  TTASSERT(false);
}
inline void FillRect(State& state, float left, float top, float right,
                     float bottom, uint32_t color) {
  TTASSERT(false);
}
inline void DrawColor(State& state, uint32_t color) {
  OH_Drawing_CanvasDrawColor(state.canvas_, color, BLEND_MODE_CLEAR);
}
inline void DrawLine(State& state, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter) {
  if (!painter->stroke_color) return;
  auto* pen = OH_Drawing_PenCreate();
  OH_Drawing_PenSetColor(pen, textra_color_t(painter->stroke_color));
  OH_Drawing_PenSetWidth(pen, painter->stroke_width);
  OH_Drawing_PenSetCap(
      pen,
      ToAGPenLineCap(state, static_cast<textra_paint_cap_t>(painter->cap)));
  OH_Drawing_CanvasAttachPen(state.canvas_, pen);
  OH_Drawing_CanvasDrawLine(state.canvas_, x1, y1, x2, y2);
  OH_Drawing_CanvasDetachPen(state.canvas_);
  // release resources
  OH_Drawing_PenDestroy(pen);
}
inline void DrawRect(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {
  if (!painter->fill_color && !painter->stroke_color) return;
  auto paint = AttachShapePainter(state, painter);
  auto* rect = OH_Drawing_RectCreate(left, top, right, bottom);
  OH_Drawing_CanvasDrawRect(state.canvas_, rect);
  DetachShapePainter(state, paint);
  OH_Drawing_RectDestroy(rect);
}
inline void DrawRoundRect(State& state, float left, float top, float right,
                          float bottom, float radius,
                          const textra_paint_t* painter) {
  if (!painter->fill_color && !painter->stroke_color) return;
  auto paint = AttachShapePainter(state, painter);
  auto* rect = OH_Drawing_RectCreate(left, top, right, bottom);
  auto* round_rect = OH_Drawing_RoundRectCreate(rect, radius, radius);
  OH_Drawing_CanvasDrawRoundRect(state.canvas_, round_rect);
  DetachShapePainter(state, paint);
  OH_Drawing_RectDestroy(rect);
  OH_Drawing_RoundRectDestroy(round_rect);
}
inline void DrawOval(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {
  TTASSERT(false);
}
inline void DrawCircle(State& state, float x, float y, float radius,
                       const textra_paint_t* painter) {
  if (!painter->fill_color && !painter->stroke_color) return;
  auto paint = AttachShapePainter(state, painter);
  auto* point = OH_Drawing_PointCreate(x, y);
  OH_Drawing_CanvasDrawCircle(state.canvas_, point, radius);
  DetachShapePainter(state, paint);
  OH_Drawing_PointDestroy(point);
}
inline void DrawArc(State& state, float left, float top, float right,
                    float bottom, float startAngle, float sweepAngle,
                    bool useCenter, const textra_paint_t* painter) {
  TTASSERT(false);
}
inline void DrawPath(State& state, const textra_path_t* path,
                     const textra_paint_t* painter) {
  if (!painter->fill_color && !painter->stroke_color) return;
  auto* ag_path = OH_Drawing_PathCreate();
  auto paint = AttachShapePainter(state, painter);

  BuildPath(state, ag_path, path);
  OH_Drawing_CanvasDrawPath(state.canvas_, ag_path);
  DetachShapePainter(state, paint);
  OH_Drawing_PathDestroy(ag_path);
}
inline void DrawArcTo(State& state, float start_x, float start_y, float mid_x,
                      float mid_y, float end_x, float end_y, float radius,
                      const textra_paint_t* painter) {
  TTASSERT(false);
}
inline void DrawText(State& state, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) {
  TTASSERT(false);
}
inline void DrawGlyphs(State& state, const textra_font_t* font,
                       uint32_t glyph_count, const uint16_t* glyphs,
                       textra_write_direction_t direction, float origin_x,
                       float origin_y, const float* x, const float* y,
                       const textra_paint_t* painter) {
  auto* source = static_cast<OH_Drawing_Font*>(font->native_font);
  auto* oh_font = OH_Drawing_FontCreate();
  if (!oh_font) return;
  OH_Drawing_CanvasSave(state.canvas_);
  OH_Drawing_FontSetTypeface(oh_font, OH_Drawing_FontGetTypeface(source));
  OH_Drawing_FontSetTextSize(oh_font, font->font_size);
  OH_Drawing_FontSetSubpixel(oh_font, OH_Drawing_FontIsSubpixel(source));
  OH_Drawing_FontSetBaselineSnap(oh_font,
                                 OH_Drawing_FontIsBaselineSnap(source));
  OH_Drawing_FontSetForceAutoHinting(oh_font,
                                     OH_Drawing_FontIsForceAutoHinting(source));
  OH_Drawing_FontSetLinearText(oh_font, OH_Drawing_FontIsLinearText(source));
  OH_Drawing_FontSetEmbeddedBitmaps(oh_font,
                                    OH_Drawing_FontIsEmbeddedBitmaps(source));
  OH_Drawing_FontSetEdging(oh_font, OH_Drawing_FontGetEdging(source));
  OH_Drawing_FontSetHinting(oh_font, OH_Drawing_FontGetHinting(source));
  OH_Drawing_FontSetScaleX(oh_font, OH_Drawing_FontGetScaleX(source));
  auto* const gradient =
      painter->gradient ? MakeAGGradient(*painter->gradient) : nullptr;
  OH_Drawing_FontSetTextSkewX(
      oh_font, OH_Drawing_FontGetTextSkewX(source) +
                   (painter->fake_italic ? FAKE_ITALIC_SKEW : 0) +
                   painter->text_skew);
  OH_Drawing_FontSetFakeBoldText(
      oh_font, OH_Drawing_FontIsFakeBoldText(source) || painter->fake_bold);
  OH_Drawing_TextBlobBuilder* builder = OH_Drawing_TextBlobBuilderCreate();
  const OH_Drawing_RunBuffer* runBuffer = OH_Drawing_TextBlobBuilderAllocRunPos(
      builder, oh_font, glyph_count, nullptr);
  for (auto idx = 0u; idx < glyph_count; idx++) {
    runBuffer->glyphs[idx] = glyphs[idx];
    runBuffer->pos[idx * 2] = x[idx];
    runBuffer->pos[idx * 2 + 1] = y[idx];
  }
  OH_Drawing_TextBlob* textBlob = OH_Drawing_TextBlobBuilderMake(builder);
  OH_Drawing_FontDestroy(oh_font);
  auto* brush = OH_Drawing_BrushCreate();
  auto* pen = OH_Drawing_PenCreate();
  if (gradient || painter->has_fill_color) {
    OH_Drawing_BrushSetColor(brush, gradient
                                        ? TEXTRA_COLOR_WHITE
                                        : textra_color_t(painter->fill_color));
    if (gradient) OH_Drawing_BrushSetShaderEffect(brush, gradient);
    OH_Drawing_CanvasAttachBrush(state.canvas_, brush);
  }
  if (painter->has_stroke_color) {
    OH_Drawing_PenSetColor(pen, textra_color_t(painter->stroke_color));
    OH_Drawing_PenSetWidth(pen, painter->stroke_width);
    OH_Drawing_PenSetCap(
        pen,
        ToAGPenLineCap(state, static_cast<textra_paint_cap_t>(painter->cap)));
    OH_Drawing_CanvasAttachPen(state.canvas_, pen);
  }

  OH_Drawing_CanvasDrawTextBlob(state.canvas_, textBlob, origin_x, origin_y);
  OH_Drawing_CanvasDetachBrush(state.canvas_);
  OH_Drawing_BrushDestroy(brush);

  OH_Drawing_CanvasDetachPen(state.canvas_);
  OH_Drawing_PenDestroy(pen);
  OH_Drawing_CanvasRestore(state.canvas_);
  if (gradient) OH_Drawing_ShaderEffectDestroy(gradient);
  OH_Drawing_TextBlobDestroy(textBlob);
  OH_Drawing_TextBlobBuilderDestroy(builder);
}

inline void DrawImage(State& state, const char* src, float left, float top,
                      float right, float bottom,
                      const textra_paint_t* painter) {
  auto* pix = reinterpret_cast<const OH_PixelmapNative*>(src);
  OH_Drawing_PixelMap* pixelMap = OH_Drawing_PixelMapGetFromOhPixelMapNative(
      const_cast<OH_PixelmapNative*>(pix));
  // Pixel extraction area in PixelMap
  OH_Drawing_Rect* src_rect =
      OH_Drawing_RectCreate(0, 0, right - left, bottom - top);
  // Display area in canvas
  OH_Drawing_Rect* dst_rect = OH_Drawing_RectCreate(left, top, right, bottom);
  // Sampling options object
  OH_Drawing_SamplingOptions* samplingOptions =
      OH_Drawing_SamplingOptionsCreate(
          OH_Drawing_FilterMode::FILTER_MODE_LINEAR,
          OH_Drawing_MipmapMode::MIPMAP_MODE_LINEAR);
  OH_Drawing_CanvasDrawPixelMapRect(state.canvas_, pixelMap, src_rect, dst_rect,
                                    samplingOptions);
  OH_Drawing_PixelMapDissolve(pixelMap);
}
inline void DrawImageRect(State& state, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent) {
  TTASSERT(false);
}
inline ShapePainter AttachShapePainter(State& state,
                                       const textra_paint_t* painter) {
  OH_Drawing_Brush* brush = nullptr;
  OH_Drawing_Pen* pen = nullptr;
  if (painter->fill_color) {
    brush = OH_Drawing_BrushCreate();
    OH_Drawing_BrushSetColor(brush, painter->fill_color);
    OH_Drawing_CanvasAttachBrush(state.canvas_, brush);
  }
  if (painter->stroke_color) {
    pen = OH_Drawing_PenCreate();
    OH_Drawing_PenSetColor(pen, painter->stroke_color);
    OH_Drawing_PenSetWidth(pen, painter->stroke_width);
    OH_Drawing_PenSetCap(
        pen,
        ToAGPenLineCap(state, static_cast<textra_paint_cap_t>(painter->cap)));
    OH_Drawing_CanvasAttachPen(state.canvas_, pen);
  }
  return {brush, pen};
}
inline OH_Drawing_PenLineCapStyle ToAGPenLineCap(State& state,
                                                 textra_paint_cap_t cap) {
  switch (cap) {
    case TEXTRA_PAINT_CAP_ROUND:
      return LINE_ROUND_CAP;
    case TEXTRA_PAINT_CAP_SQUARE:
      return LINE_SQUARE_CAP;
    case TEXTRA_PAINT_CAP_BUTT:
    default:
      return LINE_FLAT_CAP;
  }
}
inline void DetachShapePainter(State& state, const ShapePainter& painter) {
  if (painter.brush) {
    OH_Drawing_CanvasDetachBrush(state.canvas_);
    OH_Drawing_BrushDestroy(painter.brush);
  }
  if (painter.pen) {
    OH_Drawing_CanvasDetachPen(state.canvas_);
    OH_Drawing_PenDestroy(painter.pen);
  }
}
inline const textra_backend_canvas_api_t& Callbacks() {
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
      DrawText(*static_cast<State*>(p), font, text, text_bytes, x, y, painter);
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
      DrawGlyphs(*static_cast<State*>(p), font, glyph_count, glyphs, direction,
                 origin_x, origin_y, x, y, painter);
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
inline tttext::Canvas MakeCanvas(void* target) {
  auto state = std::make_unique<State>();
  state->canvas_ = static_cast<OH_Drawing_Canvas*>(target);
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.callbacks = &Callbacks();
  options.native_canvas = state.get();
  state.release();
  return options;
}
}  // namespace ag_canvas

};  // namespace tttext
};  // namespace ttoffice

#endif  // SRC_PORTS_NATIVE_ARK_GRAPHICS_AG_CANVAS_HELPER_H_
