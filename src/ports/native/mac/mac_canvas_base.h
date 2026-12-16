// Copyright (c) 2022 The Bytedance, Inc . All rights reserved.
// Use of this source code is governed by a BSD-style license that can be found
// in the LICENSE file.
//
// Created by wenhe on 2020/11/24.
//

#ifndef SRC_PORTS_NATIVE_MAC_MAC_CANVAS_BASE_H_
#define SRC_PORTS_NATIVE_MAC_MAC_CANVAS_BASE_H_

#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#include <textra/textra_color.h>

#include <memory>

#include "src/capi/textra_paint_internal.h"
#include "src/ports/native/ios/coregraphics_gradient.h"
#include "src/ports/native/ios/typeface_coretext.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/layout_definition.h"

/**
 * @brief A canvas helper implementation backed by Apple's CoreGraphics
 * framework.
 */
namespace cg_canvas {
inline void StartPaint(CGContextRef context);
inline void EndPaint(CGContextRef context);
inline void Save(CGContextRef context);
inline void Restore(CGContextRef context);
inline void Translate(CGContextRef context, float dx, float dy);
inline void Scale(CGContextRef context, float sx, float sy);
inline void Rotate(CGContextRef context, float degrees);
inline void Skew(CGContextRef context, float sx, float sy);
inline void ClipRect(CGContextRef context, float left, float top, float right,
                     float bottom, bool doAntiAlias);
inline void Clear(CGContextRef context);
inline void ClearRect(CGContextRef context, float left, float top, float right,
                      float bottom);
inline void FillRect(CGContextRef context, float left, float top, float right,
                     float bottom, uint32_t color);
inline void DrawColor(CGContextRef context, uint32_t color);
inline void DrawLine(CGContextRef context, float x1, float y1, float x2,
                     float y2, const textra_paint_t* painter);
inline void DrawRect(CGContextRef context, float left, float top, float right,
                     float bottom, const textra_paint_t* painter);
inline void DrawRoundRect(CGContextRef context, float left, float top,
                          float right, float bottom, float radius,
                          const textra_paint_t* painter);
inline void DrawOval(CGContextRef context, float left, float top, float right,
                     float bottom, const textra_paint_t* painter);
inline void DrawCircle(CGContextRef context, float x, float y, float radius,
                       const textra_paint_t* painter);
inline void DrawArc(CGContextRef context, float left, float top, float right,
                    float bottom, float startAngle, float sweepAngle,
                    bool useCenter, const textra_paint_t* painter);
inline void AddPath(CGContextRef context, const textra_path_t* path);
inline void DrawPath(CGContextRef context, const textra_path_t* path,
                     const textra_paint_t* painter);
inline void DrawArcTo(CGContextRef context, float start_x, float start_y,
                      float mid_x, float mid_y, float end_x, float end_y,
                      float radius, const textra_paint_t* painter);
inline void DrawText(CGContextRef context, const textra_font_t* font,
                     const char* text, uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter);
inline void DrawGlyphs(CGContextRef context, const textra_font_t* font,
                       uint32_t glyph_count, const uint16_t* glyphs,
                       textra_write_direction_t direction, float ox, float oy,
                       const float* x, const float* y,
                       const textra_paint_t* painter);

inline void DrawImage(CGContextRef context, const char* src, float left,
                      float top, float right, float bottom,
                      const textra_paint_t* painter);
inline void DrawImageRect(CGContextRef context, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent);
inline BOOL CheckValide(CGContextRef context);
inline CGLineCap ToCGLineCap(CGContextRef context, textra_paint_cap_t cap);
inline CGPathDrawingMode ApplyPainterStyle(CGContextRef context,
                                           const textra_paint_t* painter);
inline void StartPaint(CGContextRef context) {
  if (!CheckValide(context)) return;
}
inline void EndPaint(CGContextRef context) {
  if (!CheckValide(context)) return;
}
inline void Save(CGContextRef context) {
  if (!CheckValide(context)) return;
  CGContextSaveGState(context);
}
inline void Restore(CGContextRef context) {
  if (!CheckValide(context)) return;
  CGContextRestoreGState(context);
}
inline void Translate(CGContextRef context, float dx, float dy) {
  if (!CheckValide(context)) return;
  CGContextTranslateCTM(context, dx, dy);
}
inline void Scale(CGContextRef context, float sx, float sy) {
  if (!CheckValide(context)) return;
  CGContextScaleCTM(context, sx, sy);
}
inline void Rotate(CGContextRef context, float degrees) {
  if (!CheckValide(context)) return;
  CGContextRotateCTM(context, degrees);
}
inline void Skew(CGContextRef context, float sx, float sy) {
  if (!CheckValide(context)) return;
  auto skew_mat = CGAffineTransformConcat(
      CGAffineTransformIdentity, CGAffineTransformMake(1, sy, sx, 1, 0, 0));
  CGContextConcatCTM(context, skew_mat);
}
inline void ClipRect(CGContextRef context, float left, float top, float right,
                     float bottom, bool doAntiAlias) {
  if (!CheckValide(context)) return;
  CGContextClipToRect(context,
                      CGRectMake(left, top, right - left, bottom - top));
}
inline void Clear(CGContextRef context) {
  if (!CheckValide(context)) return;
  assert(false);
}
inline void ClearRect(CGContextRef context, float left, float top, float right,
                      float bottom) {
  if (!CheckValide(context)) return;
  CGContextClearRect(context,
                     CGRectMake(left, top, right - left, bottom - top));
}
inline void FillRect(CGContextRef context, float left, float top, float right,
                     float bottom, uint32_t color) {
  if (!CheckValide(context)) return;
  CGContextSetRGBFillColor(
      context, ((color >> 16) & 0xFF) / 255.0f, ((color >> 8) & 0xFF) / 255.f,
      (color & 0xFF) / 255.f, ((color >> 24) & 0xFF) / 255.f);
  CGContextFillRect(context, CGRectMake(left, top, right - left, bottom - top));
}
inline void DrawColor(CGContextRef context, uint32_t color) {
  if (!CheckValide(context)) return;
  CGContextSetRGBFillColor(
      context, ((color >> 16) & 0xFF) / 255.0f, ((color >> 8) & 0xFF) / 255.f,
      (color & 0xFF) / 255.f, ((color >> 24) & 0xFF) / 255.f);
  CGContextFillRect(context, CGContextGetClipBoundingBox(context));
}
inline bool HasVisibleColor(const textra_paint_t* painter) {
  return (painter->has_fill_color && painter->fill_color) ||
         (painter->has_stroke_color && painter->stroke_color);
}
inline void DrawLine(CGContextRef context, float x1, float y1, float x2,
                     float y2, const textra_paint_t* painter) {
  if (!CheckValide(context) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(context);
  CGContextMoveToPoint(context, x1, y1);
  CGContextAddLineToPoint(context, x2, y2);
  CGContextSetLineWidth(context, painter->stroke_width);
  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void DrawRect(CGContextRef context, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {
  if (!CheckValide(context) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(context);
  CGContextAddRect(context, CGRectMake(left, top, right - left, bottom - top));
  CGContextClosePath(context);
  CGContextSetLineWidth(context, painter->stroke_width);
  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void DrawRoundRect(CGContextRef context, float left, float top,
                          float right, float bottom, float radius,
                          const textra_paint_t* painter) {
  if (!CheckValide(context) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(context);
  auto path = CGPathCreateWithRoundedRect(
      CGRectMake(left, top, right - left, bottom - top), radius, radius,
      nullptr);
  CGContextAddPath(context, path);
  CGPathRelease(path);
  CGContextClosePath(context);
  CGContextSetLineWidth(context, painter->stroke_width);
  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void DrawOval(CGContextRef context, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {
  if (!CheckValide(context) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(context);
  CGContextAddEllipseInRect(context,
                            CGRectMake(left, top, right - left, bottom - top));
  CGContextClosePath(context);
  CGContextSetLineWidth(context, painter->stroke_width);
  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void DrawCircle(CGContextRef context, float x, float y, float radius,
                       const textra_paint_t* painter) {
  if (!CheckValide(context) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(context);
  CGContextAddArc(context, x, y, radius, 0, 2 * M_PI, 1);
  CGContextClosePath(context);
  CGContextSetLineWidth(context, painter->stroke_width);
  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void DrawArc(CGContextRef context, float left, float top, float right,
                    float bottom, float startAngle, float sweepAngle,
                    bool useCenter, const textra_paint_t* painter) {
  if (!CheckValide(context)) return;
  assert(false);
  //  CGContextBeginPath(context);
  //  CGContextClosePath(context);
  //  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void AddPath(CGContextRef context, const textra_path_t* path) {
  //  switch (path->type_) {
  //    case ttoffice::PathType::kMoveTo: {
  //      auto *point = reinterpret_cast<ttoffice::MoveToPath *>(path);
  //      CGContextMoveToPoint(context, point->point_.x_,
  //      point->point_.y_); break;
  //    }
  //    case ttoffice::PathType::kLines: {
  //      auto lines = reinterpret_cast<ttoffice::LinesPath *>(path);
  //      if (lines->points_.empty()) return;
  //      for (auto iter = lines->points_.begin(); iter !=
  //      lines->points_.end(); iter++) {
  //        CGContextAddLineToPoint(context, iter->x_, iter->y_);
  //      }
  //    } break;
  //    case ttoffice::PathType::kArc: {
  //      auto arc = reinterpret_cast<ttoffice::ArcPath *>(path);
  //      CGContextAddLineToPoint(context, arc->start_.x_,
  //      arc->start_.y_); CGContextAddArcToPoint(context, arc->mid_.x_,
  //      arc->mid_.y_, arc->end_.x_, arc->end_.y_,
  //                             arc->radius_);
  //    } break;
  //    case ttoffice::PathType::kBezier: {
  //      auto bezier = reinterpret_cast<ttoffice::BezierPath *>(path);
  //      auto count = bezier->points_.size();
  //      if (count < 3) return;
  //      if (count == 3) {
  //        CGContextAddLineToPoint(context, bezier->points_[0].x_,
  //        bezier->points_[0].y_); CGContextAddQuadCurveToPoint(context,
  //        bezier->points_[1].x_, bezier->points_[1].y_,
  //                                     bezier->points_[2].x_,
  //                                     bezier->points_[2].y_);
  //      } else {
  //        CGContextAddLineToPoint(context, bezier->points_[0].x_,
  //        bezier->points_[0].y_); CGContextAddCurveToPoint(context,
  //        bezier->points_[1].x_, bezier->points_[1].y_,
  //                                 bezier->points_[2].x_,
  //                                 bezier->points_[2].y_,
  //                                 bezier->points_[3].x_,
  //                                 bezier->points_[3].y_);
  //      }
  //    } break;
  //    case ttoffice::PathType::kMultiPath: {
  //      auto multi = reinterpret_cast<ttoffice::MultiPath *>(path);
  //      for (auto &one_path : multi->path_list_) {
  //        AddPath(context, one_path.get());
  //      }
  //    } break;
  //    default:
  //      break;
  //  }
}
inline void DrawPath(CGContextRef context, const textra_path_t* path,
                     const textra_paint_t* painter) {
  //  if (!CheckValide(context)) return;
  //  CGContextBeginPath(context);
  //  AddPath(context, path);
  //  CGContextClosePath(context);
  //  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void DrawArcTo(CGContextRef context, float start_x, float start_y,
                      float mid_x, float mid_y, float end_x, float end_y,
                      float radius, const textra_paint_t* painter) {
  if (!CheckValide(context)) return;
  //  CGContextBeginPath(context);
  CGContextMoveToPoint(context, start_x, start_y);
  CGContextAddArcToPoint(context, mid_x, mid_y, end_x, end_y, radius);
  //  CGContextClosePath(context);
  CGContextSetLineWidth(context, painter->stroke_width);
  CGContextDrawPath(context, ApplyPainterStyle(context, painter));
}
inline void DrawText(CGContextRef context, const textra_font_t* font,
                     const char* text, uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) {
  if (!CheckValide(context)) return;
  if (!font) return;
  auto native_font = static_cast<CTFontRef>(font->native_font);
  if (native_font == nullptr) return;
  CFStringRef cf_text = CFStringCreateWithBytes(
      kCFAllocatorDefault, reinterpret_cast<const UInt8*>(text), text_bytes,
      kCFStringEncodingUTF8, FALSE);
  CFIndex cf_text_count = CFStringGetLength(cf_text);
  UniChar uni_chars[cf_text_count];
  CGGlyph cg_glyphs[cf_text_count];
  CFStringGetCharacters(cf_text, CFRangeMake(0, cf_text_count), uni_chars);
  BOOL ret = CTFontGetGlyphsForCharacters(native_font, uni_chars, cg_glyphs,
                                          cf_text_count);
  if (!ret) {
    native_font = CTFontCreateForString(native_font, cf_text,
                                        CFRangeMake(0, cf_text_count));
    ret = CTFontGetGlyphsForCharacters(native_font, uni_chars, cg_glyphs,
                                       cf_text_count);
  }
  if (!ret) {
    //    LogUtil::W("iOS Canvas CTFontGetGlyphsForCharacters return false");
  }
  uint16_t glyphs[cf_text_count];
  float pos_x[cf_text_count];
  float pos_y[cf_text_count];
  CGSize size;
  for (int i = 0; i < cf_text_count; i++) {
    glyphs[i] = cg_glyphs[i];
    CTFontGetAdvancesForGlyphs(native_font, kCTFontOrientationDefault,
                               cg_glyphs + i, &size, 1);
    if (i == 0) {
      pos_x[0] = 0;
    } else {
      pos_x[i] = pos_x[i - 1] + size.width;
    }
    pos_y[i] = 0;
  }
  DrawGlyphs(context, font, (uint32_t)cf_text_count, glyphs,
             TEXTRA_WRITE_DIRECTION_LTR, x, y, pos_x, pos_y, painter);
  CFRelease(cf_text);
}
inline void DrawGlyphs(CGContextRef context, const textra_font_t* font,
                       uint32_t glyph_count, const uint16_t* glyphs,
                       textra_write_direction_t direction, float ox, float oy,
                       const float* x, const float* y,
                       const textra_paint_t* painter) {
  if (!CheckValide(context)) return;
  if (!painter->gradient && !HasVisibleColor(painter)) return;
  if (!font || !font->native_font) return;
  auto ct_font = static_cast<CTFontRef>(font->native_font);

  CGGlyph cg_glyphs[glyph_count];
  CGPoint cg_position[glyph_count];
  for (uint32_t i = 0; i < glyph_count; i++) {
    cg_glyphs[i] = glyphs[i];
    cg_position[i].x = x[i];
    cg_position[i].y = y[i];
  }
  auto fill_color = textra_color_t(painter->fill_color);
  ApplyPainterStyle(context, painter);
  CGContextSaveGState(context);
  auto text_mat = CGAffineTransformIdentity;
  float bold_width = 0;
  // Synthesis is already resolved from the actual typeface by the engine.
  if (painter->fake_bold && !painter->stroke_color) {
    auto size = CTFontGetSize(ct_font);
    bold_width = size / 40.0;
    CGContextSetTextDrawingMode(context, kCGTextFillStroke);
    CGContextSetLineWidth(context, bold_width);
    CGContextSetRGBStrokeColor(context, textra_color_get_red_ratio(fill_color),
                               textra_color_get_green_ratio(fill_color),
                               textra_color_get_blue_ratio(fill_color),
                               textra_color_get_alpha_ratio(fill_color));
  }
  const auto resolved_skew =
      painter->text_skew +
      (painter->fake_italic ? tttext::FAKE_ITALIC_SKEW : 0);
  if (resolved_skew != 0) {
    text_mat = CGAffineTransformConcat(
        text_mat, CGAffineTransformMake(1, 0, -resolved_skew, 1, 0, 0));
  }
  CGContextSetTextMatrix(context, text_mat);
  CGContextTranslateCTM(context, ox, oy);
  CGContextScaleCTM(context, 1, -1);
  // Color glyphs keep their native rendering instead of an outline mask.
  if (painter->gradient &&
      !(CTFontGetSymbolicTraits(ct_font) & kCTFontColorGlyphsTrait)) {
    CGContextSaveGState(context);
    tttext::ClipGradientGlyphs(context, ct_font, cg_glyphs, cg_position,
                               glyph_count, text_mat, bold_width);
    CGContextScaleCTM(context, 1, -1);
    CGContextTranslateCTM(context, -ox, -oy);
    tttext::DrawCoreGraphicsGradient(context, *painter->gradient);
    CGContextRestoreGState(context);
    if (painter->has_stroke_color && painter->stroke_color) {
      CGContextSetTextDrawingMode(context, kCGTextStroke);
      CTFontDrawGlyphs(ct_font, cg_glyphs, cg_position, glyph_count, context);
    }
  } else {
    CTFontDrawGlyphs(ct_font, cg_glyphs, cg_position, glyph_count, context);
  }
  CGContextRestoreGState(context);
  if (painter->underline) {
    auto underline_y = CTFontGetUnderlinePosition(ct_font);
    auto thickness = CTFontGetUnderlineThickness(ct_font);
    CGContextBeginPath(context);
    CGContextMoveToPoint(context, ox + cg_position[0].x, oy + underline_y);
    CGContextAddLineToPoint(context, ox + cg_position[glyph_count].x,
                            oy + underline_y);
    CGContextSetLineWidth(context, thickness);
    CGContextSetLineCap(
        context,
        ToCGLineCap(context, static_cast<textra_paint_cap_t>(painter->cap)));
    CGContextSetRGBStrokeColor(context, textra_color_get_red_ratio(fill_color),
                               textra_color_get_green_ratio(fill_color),
                               textra_color_get_blue_ratio(fill_color),
                               textra_color_get_alpha_ratio(fill_color));
    CGContextDrawPath(context, kCGPathStroke);
  }
}

inline void DrawImage(CGContextRef context, const char* src, float left,
                      float top, float right, float bottom,
                      const textra_paint_t* painter) {
  if (!CheckValide(context)) return;
}
inline void DrawImageRect(CGContextRef context, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent) {
  if (!CheckValide(context)) return;
}
inline BOOL CheckValide(CGContextRef context) { return context != NULL; }
inline CGLineCap ToCGLineCap(CGContextRef context, textra_paint_cap_t cap) {
  switch (cap) {
    case TEXTRA_PAINT_CAP_ROUND:
      return kCGLineCapRound;
    case TEXTRA_PAINT_CAP_SQUARE:
      return kCGLineCapSquare;
    case TEXTRA_PAINT_CAP_BUTT:
    default:
      return kCGLineCapButt;
  }
}
inline CGPathDrawingMode ApplyPainterStyle(CGContextRef context,
                                           const textra_paint_t* painter) {
  CGPathDrawingMode mode = kCGPathFillStroke;
  auto fill_color = textra_color_t(painter->fill_color);
  auto stroke_color = textra_color_t(painter->stroke_color);
  const bool fill =
      painter->has_fill_color && (fill_color || painter->gradient);
  const bool stroke = painter->has_stroke_color && stroke_color;
  if (fill && stroke) {
    mode = kCGPathFillStroke;
    CGContextSetTextDrawingMode(context, kCGTextFillStroke);
  } else {
    if (fill) {
      mode = kCGPathFill;
      CGContextSetTextDrawingMode(context, kCGTextFill);
    }
    if (stroke) {
      mode = kCGPathStroke;
      CGContextSetTextDrawingMode(context, kCGTextStroke);
    }
  }
  CGContextSetRGBFillColor(context, textra_color_get_red_ratio(fill_color),
                           textra_color_get_green_ratio(fill_color),
                           textra_color_get_blue_ratio(fill_color),
                           textra_color_get_alpha_ratio(fill_color));
  CGContextSetRGBStrokeColor(context, textra_color_get_red_ratio(stroke_color),
                             textra_color_get_green_ratio(stroke_color),
                             textra_color_get_blue_ratio(stroke_color),
                             textra_color_get_alpha_ratio(stroke_color));
  CGContextSetLineWidth(context, painter->stroke_width);
  CGContextSetLineCap(
      context,
      ToCGLineCap(context, static_cast<textra_paint_cap_t>(painter->cap)));
  return mode;
}
inline const textra_backend_canvas_api_t& Callbacks() {
  static const auto table = [] {
    textra_backend_canvas_api_t a{};
    a.struct_size = sizeof(a);
    a.version = TEXTRA_ABI_VERSION;

    a.start_paint = [](void* p) -> textra_status_t {
      StartPaint(static_cast<CGContextRef>(p));
      return TEXTRA_STATUS_OK;
    };
    a.end_paint = [](void* p) -> textra_status_t {
      EndPaint(static_cast<CGContextRef>(p));
      return TEXTRA_STATUS_OK;
    };
    a.save = [](void* p) -> textra_status_t {
      Save(static_cast<CGContextRef>(p));
      return TEXTRA_STATUS_OK;
    };
    a.restore = [](void* p) -> textra_status_t {
      Restore(static_cast<CGContextRef>(p));
      return TEXTRA_STATUS_OK;
    };
    a.translate = [](void* p, float dx, float dy) -> textra_status_t {
      Translate(static_cast<CGContextRef>(p), dx, dy);
      return TEXTRA_STATUS_OK;
    };
    a.scale = [](void* p, float sx, float sy) -> textra_status_t {
      Scale(static_cast<CGContextRef>(p), sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.rotate = [](void* p, float degrees) -> textra_status_t {
      Rotate(static_cast<CGContextRef>(p), degrees);
      return TEXTRA_STATUS_OK;
    };
    a.skew = [](void* p, float sx, float sy) -> textra_status_t {
      Skew(static_cast<CGContextRef>(p), sx, sy);
      return TEXTRA_STATUS_OK;
    };
    a.clip_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t doAntiAlias) -> textra_status_t {
      ClipRect(static_cast<CGContextRef>(p), left, top, right, bottom,
               doAntiAlias != 0);
      return TEXTRA_STATUS_OK;
    };
    a.clear = [](void* p) -> textra_status_t {
      Clear(static_cast<CGContextRef>(p));
      return TEXTRA_STATUS_OK;
    };
    a.clear_rect = [](void* p, float left, float top, float right,
                      float bottom) -> textra_status_t {
      ClearRect(static_cast<CGContextRef>(p), left, top, right, bottom);
      return TEXTRA_STATUS_OK;
    };
    a.fill_rect = [](void* p, float left, float top, float right, float bottom,
                     uint32_t color) -> textra_status_t {
      FillRect(static_cast<CGContextRef>(p), left, top, right, bottom, color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_color = [](void* p, uint32_t color) -> textra_status_t {
      DrawColor(static_cast<CGContextRef>(p), color);
      return TEXTRA_STATUS_OK;
    };
    a.draw_line = [](void* p, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawLine(static_cast<CGContextRef>(p), x1, y1, x2, y2, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_rect = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawRect(static_cast<CGContextRef>(p), left, top, right, bottom, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_oval = [](void* p, float left, float top, float right, float bottom,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawOval(static_cast<CGContextRef>(p), left, top, right, bottom, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_circle = [](void* p, float x, float y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawCircle(static_cast<CGContextRef>(p), x, y, radius, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc = [](void* p, float left, float top, float right, float bottom,
                    float startAngle, float sweepAngle, uint32_t useCenter,
                    const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawArc(static_cast<CGContextRef>(p), left, top, right, bottom,
              startAngle, sweepAngle, useCenter != 0, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_path = [](void* p, const textra_path_t* path,
                     const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawPath(static_cast<CGContextRef>(p), path, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_arc_to = [](void* p, float start_x, float start_y, float mid_x,
                       float mid_y, float end_x, float end_y, float radius,
                       const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawArcTo(static_cast<CGContextRef>(p), start_x, start_y, mid_x, mid_y,
                end_x, end_y, radius, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_text = [](void* p, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawText(static_cast<CGContextRef>(p), font, text, text_bytes, x, y,
               painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_glyphs = [](void* p, const textra_font_t* font, uint32_t glyph_count,
                       const uint16_t* glyphs,
                       textra_write_direction_t direction, float origin_x,
                       float origin_y, const float* x, const float* y,
                       const textra_paint_t* painter) -> textra_status_t {
      if (!font || !painter) return TEXTRA_STATUS_INVALID_ARGUMENT;
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawGlyphs(static_cast<CGContextRef>(p), font, glyph_count, glyphs,
                 direction, origin_x, origin_y, x, y, painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_image = [](void* p, const char* src, float left, float top,
                      float right, float bottom,
                      const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawImage(static_cast<CGContextRef>(p), src, left, top, right, bottom,
                painter);
      return TEXTRA_STATUS_OK;
    };
    a.draw_image_rect = [](void* p, const char* src, float src_left,
                           float src_top, float src_right, float src_bottom,
                           float dst_left, float dst_top, float dst_right,
                           float dst_bottom, const textra_paint_t* painter,
                           uint32_t srcRectPercent) -> textra_status_t {
      DrawImageRect(static_cast<CGContextRef>(p), src, src_left, src_top,
                    src_right, src_bottom, dst_left, dst_top, dst_right,
                    dst_bottom, painter, srcRectPercent != 0);
      return TEXTRA_STATUS_OK;
    };
    a.draw_round_rect = [](void* p, float left, float top, float right,
                           float bottom, float radius,
                           const textra_paint_t* painter) -> textra_status_t {
      void* host_paint = nullptr;
      textra_paint_get_host_object(painter, &host_paint);
      if (host_paint) return TEXTRA_STATUS_UNSUPPORTED;
      DrawRoundRect(static_cast<CGContextRef>(p), left, top, right, bottom,
                    radius, painter);
      return TEXTRA_STATUS_OK;
    };
    return a;
  }();
  return table;
}
inline tttext::Canvas MakeCanvas(CGContextRef target) {
  textra_canvas_t canvas{};
  canvas.struct_size = sizeof(canvas);
  canvas.backend = TEXTRA_RENDERING_BACKEND_MACOS;
  canvas.callbacks = &Callbacks();
  canvas.native_canvas = target;
  return canvas;
}

}  // namespace cg_canvas

#endif  // SRC_PORTS_NATIVE_MAC_MAC_CANVAS_BASE_H_
