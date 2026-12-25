// Copyright 2022 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef SRC_PORTS_NATIVE_IOS_IOS_CANVAS_BASE_H_
#define SRC_PORTS_NATIVE_IOS_IOS_CANVAS_BASE_H_

#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <UIKit/UIKit.h>
#include <textra/textra_color.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <type_traits>
#include <vector>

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
struct State {
  CGContextRef context_ = nullptr;
  std::vector<CGPoint> glyph_positions_;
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
inline void AddPath(State& state, const textra_path_t* path);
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
                       textra_write_direction_t direction, float ox, float oy,
                       const float* x, const float* y,
                       const textra_paint_t* painter);

inline void DrawImage(State& state, const char* src, float left, float top,
                      float right, float bottom, const textra_paint_t* painter);
inline void DrawImageRect(State& state, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent);
inline BOOL CheckValide(State& state);
inline CGLineCap ToCGLineCap(State& state, textra_paint_cap_t cap);
inline CGPathDrawingMode ApplyPainterStyle(State& state,
                                           const textra_paint_t* painter);
inline void StartPaint(State& state) {
  if (!CheckValide(state)) return;
}
inline void EndPaint(State& state) {
  if (!CheckValide(state)) return;
}
inline void Save(State& state) {
  if (!CheckValide(state)) return;
  CGContextSaveGState(state.context_);
}
inline void Restore(State& state) {
  if (!CheckValide(state)) return;
  CGContextRestoreGState(state.context_);
}
inline void Translate(State& state, float dx, float dy) {
  if (!CheckValide(state)) return;
  CGContextTranslateCTM(state.context_, dx, dy);
}
inline void Scale(State& state, float sx, float sy) {
  if (!CheckValide(state)) return;
  CGContextScaleCTM(state.context_, sx, sy);
}
inline void Rotate(State& state, float degrees) {
  if (!CheckValide(state)) return;
  CGContextRotateCTM(state.context_, degrees);
}
inline void Skew(State& state, float sx, float sy) {
  if (!CheckValide(state)) return;
  auto skew_mat = CGAffineTransformConcat(
      CGAffineTransformIdentity, CGAffineTransformMake(1, sy, sx, 1, 0, 0));
  CGContextConcatCTM(state.context_, skew_mat);
}
inline void ClipRect(State& state, float left, float top, float right,
                     float bottom, bool doAntiAlias) {
  if (!CheckValide(state)) return;
  CGContextClipToRect(state.context_,
                      CGRectMake(left, top, right - left, bottom - top));
}
inline void Clear(State& state) {
  if (!CheckValide(state)) return;
  assert(false);
}
inline void ClearRect(State& state, float left, float top, float right,
                      float bottom) {
  if (!CheckValide(state)) return;
  CGContextClearRect(state.context_,
                     CGRectMake(left, top, right - left, bottom - top));
}
inline void FillRect(State& state, float left, float top, float right,
                     float bottom, uint32_t color) {
  if (!CheckValide(state)) return;
  CGContextSetRGBFillColor(state.context_, ((color >> 16) & 0xFF) / 255.0f,
                           ((color >> 8) & 0xFF) / 255.f,
                           (color & 0xFF) / 255.f,
                           ((color >> 24) & 0xFF) / 255.f);
  CGContextFillRect(state.context_,
                    CGRectMake(left, top, right - left, bottom - top));
}
inline void DrawColor(State& state, uint32_t color) {
  if (!CheckValide(state)) return;
  CGContextSetRGBFillColor(state.context_, ((color >> 16) & 0xFF) / 255.0f,
                           ((color >> 8) & 0xFF) / 255.f,
                           (color & 0xFF) / 255.f,
                           ((color >> 24) & 0xFF) / 255.f);
  CGContextFillRect(state.context_,
                    CGContextGetClipBoundingBox(state.context_));
}
inline bool HasVisibleColor(const textra_paint_t* painter) {
  return (painter->has_fill_color && painter->fill_color) ||
         (painter->has_stroke_color && painter->stroke_color);
}
inline void DrawLine(State& state, float x1, float y1, float x2, float y2,
                     const textra_paint_t* painter) {
  if (!CheckValide(state) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(state.context_);
  CGContextMoveToPoint(state.context_, x1, y1);
  CGContextAddLineToPoint(state.context_, x2, y2);
  CGContextSetLineWidth(state.context_, painter->stroke_width);
  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void DrawRect(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {
  if (!CheckValide(state) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(state.context_);
  CGContextAddRect(state.context_,
                   CGRectMake(left, top, right - left, bottom - top));
  CGContextClosePath(state.context_);
  CGContextSetLineWidth(state.context_, painter->stroke_width);
  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void DrawRoundRect(State& state, float left, float top, float right,
                          float bottom, float radius,
                          const textra_paint_t* painter) {
  if (!CheckValide(state) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(state.context_);
  UIBezierPath* path = [UIBezierPath
      bezierPathWithRoundedRect:CGRectMake(left, top, right - left,
                                           bottom - top)
                   cornerRadius:radius];
  CGContextAddPath(state.context_, path.CGPath);
  CGContextClosePath(state.context_);
  CGContextSetLineWidth(state.context_, painter->stroke_width);
  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void DrawOval(State& state, float left, float top, float right,
                     float bottom, const textra_paint_t* painter) {
  if (!CheckValide(state) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(state.context_);
  CGContextAddEllipseInRect(state.context_,
                            CGRectMake(left, top, right - left, bottom - top));
  CGContextClosePath(state.context_);
  CGContextSetLineWidth(state.context_, painter->stroke_width);
  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void DrawCircle(State& state, float x, float y, float radius,
                       const textra_paint_t* painter) {
  if (!CheckValide(state) || !HasVisibleColor(painter)) return;
  CGContextBeginPath(state.context_);
  CGContextAddArc(state.context_, x, y, radius, 0, 2 * M_PI, 1);
  CGContextClosePath(state.context_);
  CGContextSetLineWidth(state.context_, painter->stroke_width);
  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void DrawArc(State& state, float left, float top, float right,
                    float bottom, float startAngle, float sweepAngle,
                    bool useCenter, const textra_paint_t* painter) {
  if (!CheckValide(state)) return;
  assert(false);
  //  CGContextBeginPath(state.context_);
  //  CGContextClosePath(state.context_);
  //  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void AddPath(State& state, const textra_path_t* path) {
  //  switch (path->type_) {
  //    case ttoffice::PathType::kMoveTo: {
  //      auto *point = reinterpret_cast<ttoffice::MoveToPath *>(path);
  //      CGContextMoveToPoint(state.context_, point->point_.x_,
  //      point->point_.y_); break;
  //    }
  //    case ttoffice::PathType::kLines: {
  //      auto lines = reinterpret_cast<ttoffice::LinesPath *>(path);
  //      if (lines->points_.empty()) return;
  //      for (auto iter = lines->points_.begin(); iter !=
  //      lines->points_.end(); iter++) {
  //        CGContextAddLineToPoint(state.context_, iter->x_, iter->y_);
  //      }
  //    } break;
  //    case ttoffice::PathType::kArc: {
  //      auto arc = reinterpret_cast<ttoffice::ArcPath *>(path);
  //      CGContextAddLineToPoint(state.context_, arc->start_.x_,
  //      arc->start_.y_); CGContextAddArcToPoint(state.context_, arc->mid_.x_,
  //      arc->mid_.y_, arc->end_.x_, arc->end_.y_,
  //                             arc->radius_);
  //    } break;
  //    case ttoffice::PathType::kBezier: {
  //      auto bezier = reinterpret_cast<ttoffice::BezierPath *>(path);
  //      auto count = bezier->points_.size();
  //      if (count < 3) return;
  //      if (count == 3) {
  //        CGContextAddLineToPoint(state.context_, bezier->points_[0].x_,
  //        bezier->points_[0].y_); CGContextAddQuadCurveToPoint(state.context_,
  //        bezier->points_[1].x_, bezier->points_[1].y_,
  //                                     bezier->points_[2].x_,
  //                                     bezier->points_[2].y_);
  //      } else {
  //        CGContextAddLineToPoint(state.context_, bezier->points_[0].x_,
  //        bezier->points_[0].y_); CGContextAddCurveToPoint(state.context_,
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
  //        AddPath(state, one_path.get());
  //      }
  //    } break;
  //    default:
  //      break;
  //  }
}
inline void DrawPath(State& state, const textra_path_t* path,
                     const textra_paint_t* painter) {
  //  if (!CheckValide(state)) return;
  //  CGContextBeginPath(state.context_);
  //  AddPath(state, path);
  //  CGContextClosePath(state.context_);
  //  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void DrawArcTo(State& state, float start_x, float start_y, float mid_x,
                      float mid_y, float end_x, float end_y, float radius,
                      const textra_paint_t* painter) {
  if (!CheckValide(state)) return;
  //  CGContextBeginPath(state.context_);
  CGContextMoveToPoint(state.context_, start_x, start_y);
  CGContextAddArcToPoint(state.context_, mid_x, mid_y, end_x, end_y, radius);
  //  CGContextClosePath(state.context_);
  CGContextSetLineWidth(state.context_, painter->stroke_width);
  CGContextDrawPath(state.context_, ApplyPainterStyle(state, painter));
}
inline void DrawText(State& state, const textra_font_t* font, const char* text,
                     uint32_t text_bytes, float x, float y,
                     const textra_paint_t* painter) {
  if (!CheckValide(state)) return;
  if (!font) return;
  auto native_font = static_cast<CTFontRef>(font->native_font);
  if (native_font == nullptr) return;
  CFStringRef cf_text = CFStringCreateWithBytes(
      kCFAllocatorDefault, reinterpret_cast<const UInt8*>(text), text_bytes,
      kCFStringEncodingUTF8, FALSE);
  CFIndex cf_text_count = CFStringGetLength(cf_text);
  std::vector<UniChar> uni_chars(cf_text_count);
  std::vector<CGGlyph> cg_glyphs(cf_text_count);
  CFStringGetCharacters(cf_text, CFRangeMake(0, cf_text_count),
                        uni_chars.data());
  BOOL ret = CTFontGetGlyphsForCharacters(native_font, uni_chars.data(),
                                          cg_glyphs.data(), cf_text_count);
  if (!ret) {
    native_font = CTFontCreateForString(native_font, cf_text,
                                        CFRangeMake(0, cf_text_count));
    ret = CTFontGetGlyphsForCharacters(native_font, uni_chars.data(),
                                       cg_glyphs.data(), cf_text_count);
  }
  if (!ret) {
    //    LogUtil::W("iOS Canvas CTFontGetGlyphsForCharacters return false");
  }
  std::vector<uint16_t> glyphs(cf_text_count);
  std::vector<float> pos_x(cf_text_count);
  std::vector<float> pos_y(cf_text_count);
  CGSize size;
  for (int i = 0; i < cf_text_count; i++) {
    glyphs[i] = cg_glyphs[i];
    CTFontGetAdvancesForGlyphs(native_font, kCTFontOrientationDefault,
                               cg_glyphs.data() + i, &size, 1);
    if (i == 0) {
      pos_x[0] = 0;
    } else {
      pos_x[i] = pos_x[i - 1] + size.width;
    }
    pos_y[i] = 0;
  }
  DrawGlyphs(state, font, (uint32_t)cf_text_count, glyphs.data(),
             TEXTRA_WRITE_DIRECTION_LTR, x, y, pos_x.data(), pos_y.data(),
             painter);
  CFRelease(cf_text);
}

inline CGRect GlyphInkBounds(CTFontRef font, const CGGlyph* glyphs,
                             const CGPoint* positions, uint32_t count) {
  // Core Text gives us a common box at the origin. Only the extreme glyph
  // positions affect the union of its translated copies.
  auto box = CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationDefault,
                                             glyphs, nullptr, count);
  CGPoint lo = positions[0], hi = positions[0];
  for (uint32_t i = 1; i < count; ++i) {
    lo.x = std::min(lo.x, positions[i].x);
    lo.y = std::min(lo.y, positions[i].y);
    hi.x = std::max(hi.x, positions[i].x);
    hi.y = std::max(hi.y, positions[i].y);
  }
  box.size.width += hi.x - lo.x;
  box.size.height += hi.y - lo.y;
  return CGRectOffset(box, lo.x, lo.y);
}

// The context is in glyph coordinates (positive Y up). Render each shadow
// independently so neither the foreground alpha nor its gradient tints it.
inline void DrawGlyphShadows(CGContextRef context, CTFontRef font,
                             const CGGlyph* glyphs, const CGPoint* positions,
                             uint32_t count, const textra_paint_t* paint,
                             CGFloat bold_width) {
  const bool stroke =
      paint->has_stroke_color && textra_color_get_alpha(paint->stroke_color);
  // With a transparent foreground the glyph itself still casts a shadow.
  auto mode = bold_width ? kCGTextFillStroke : kCGTextFill;
  if (stroke) {
    const bool fill =
        paint->gradient ||
        (paint->has_fill_color && textra_color_get_alpha(paint->fill_color));
    mode = fill ? kCGTextFillStroke : kCGTextStroke;
  }
  const CGFloat width = stroke ? paint->stroke_width : bold_width;
  const auto text_matrix = CGContextGetTextMatrix(context);
  const bool color_font =
      CTFontGetSymbolicTraits(font) & kCTFontColorGlyphsTrait;
  CGRect ink = CGRectNull;
  CGRect clip = CGRectNull;
  CGFloat scale = 1;
  // A single alpha mask also gives color glyphs and overlapping fill and
  // stroke one tint, independent of the foreground.
  const auto create_mask = [&](CGRect pixels, CGFloat padding,
                               CGFloat blur) -> CGImageRef {
    auto layer =
        CGBitmapContextCreate(nullptr, pixels.size.width, pixels.size.height, 8,
                              0, nullptr, kCGImageAlphaOnly);
    if (!layer) return nullptr;
    if (blur) {
      // Quartz casts shadows in base space and also draws the source. Move
      // the source beyond the bitmap, then shift just its shadow back.
      const CGFloat shift = std::ceil(CGRectGetMaxX(pixels) -
                                      (CGRectGetMinX(ink) - padding) * scale);
      CGContextSetShadowWithColor(layer, CGSizeMake(-shift, 0), blur * scale,
                                  UIColor.blackColor.CGColor);
      CGContextTranslateCTM(layer, shift, 0);
    }
    CGContextTranslateCTM(layer, -pixels.origin.x, -pixels.origin.y);
    CGContextScaleCTM(layer, scale, scale);
    CGContextSetTextMatrix(layer, text_matrix);
    CGContextSetTextDrawingMode(layer, mode);
    CGContextSetLineWidth(layer, width);
    const bool group = blur && mode == kCGTextFillStroke;
    if (group) CGContextBeginTransparencyLayer(layer, nullptr);
    CTFontDrawGlyphs(font, glyphs, positions, count, layer);
    if (group) CGContextEndTransparencyLayer(layer);
    auto image = CGBitmapContextCreateImage(layer);
    CGContextRelease(layer);
    return image;
  };

  CGImageRef mask = nullptr;
  CGRect mask_rect = CGRectNull;
  CGFloat mask_blur = 0;
  for (uint32_t i = 0; i < paint->shadow_count; ++i) {
    const auto& shadow = paint->shadows[i];
    if (!textra_color_get_alpha(shadow.argb)) continue;
    const CGFloat dx = shadow.offset_x;
    const CGFloat dy = -shadow.offset_y;
    const CGFloat r = textra_color_get_red_ratio(shadow.argb);
    const CGFloat g = textra_color_get_green_ratio(shadow.argb);
    const CGFloat b = textra_color_get_blue_ratio(shadow.argb);
    const CGFloat a = textra_color_get_alpha_ratio(shadow.argb);
    if (!shadow.blur_radius && !color_font && mode != kCGTextFillStroke) {
      CGContextSaveGState(context);
      CGContextTranslateCTM(context, dx, dy);
      CGContextSetTextDrawingMode(context, mode);
      if (stroke) {
        CGContextSetRGBStrokeColor(context, r, g, b, a);
      } else {
        CGContextSetRGBFillColor(context, r, g, b, a);
      }
      CTFontDrawGlyphs(font, glyphs, positions, count, context);
      CGContextRestoreGState(context);
      continue;
    }

    if (CGRectIsNull(ink)) {
      ink = CGRectApplyAffineTransform(
          GlyphInkBounds(font, glyphs, positions, count), text_matrix);
      clip = CGContextGetClipBoundingBox(context);
      const auto ctm = CGContextGetCTM(context);
      scale = std::max(std::hypot(ctm.a, ctm.b), std::hypot(ctm.c, ctm.d));
    }
    const CGFloat padding = 3 * shadow.blur_radius + width + 1;
    const auto bounds = CGRectIntersection(CGRectInset(ink, -padding, -padding),
                                           CGRectOffset(clip, -dx, -dy));
    if (CGRectIsEmpty(bounds)) continue;

    // Keep one untinted mask per run. Different offsets may expose parts
    // of the glyphs that were clipped when the mask was first drawn.
    if (!mask || mask_blur != shadow.blur_radius ||
        !CGRectContainsRect(mask_rect, bounds)) {
      const auto pixels = CGRectIntegral(CGRectApplyAffineTransform(
          bounds, CGAffineTransformMakeScale(scale, scale)));
      CGImageRelease(mask);
      mask = create_mask(pixels, padding, shadow.blur_radius);
      if (!mask) continue;
      mask_rect = CGRectApplyAffineTransform(
          pixels, CGAffineTransformMakeScale(1 / scale, 1 / scale));
      mask_blur = shadow.blur_radius;
    }
    const auto dest = CGRectOffset(mask_rect, dx, dy);
    CGContextSaveGState(context);
    CGContextClipToMask(context, dest, mask);
    CGContextSetRGBFillColor(context, r, g, b, a);
    CGContextFillRect(context, dest);
    CGContextRestoreGState(context);
  }
  CGImageRelease(mask);
}

inline void DrawGlyphs(State& state, const textra_font_t* font,
                       uint32_t glyph_count, const uint16_t* glyphs,
                       textra_write_direction_t direction, float ox, float oy,
                       const float* x, const float* y,
                       const textra_paint_t* painter) {
  if (!CheckValide(state)) return;
  const bool foreground = painter->gradient || HasVisibleColor(painter);
  if (!foreground && !painter->shadow_count) return;
  if (font == nullptr || glyph_count == 0) return;
  auto ct_font = static_cast<CTFontRef>(font->native_font);

  static_assert(std::is_same<CGGlyph, uint16_t>::value,
                "CoreGraphics glyphs must match the canvas glyph type");
  constexpr uint32_t kInlineGlyphs = 64;
  std::array<CGPoint, kInlineGlyphs> short_positions;
  auto* cg_position = short_positions.data();
  if (glyph_count > kInlineGlyphs) {
    state.glyph_positions_.resize(glyph_count);
    cg_position = state.glyph_positions_.data();
  }
  for (uint32_t i = 0; i < glyph_count; i++) {
    cg_position[i].x = x[i];
    cg_position[i].y = y[i];
  }
  auto fill_color = textra_color_t(painter->fill_color);
  CGContextSaveGState(state.context_);
  ApplyPainterStyle(state, painter);
  auto text_mat = CGAffineTransformIdentity;
  float bold_width = 0;
  // Synthesis is already resolved from the actual typeface by the engine.
  if (painter->fake_bold && !painter->stroke_color) {
    auto size = CTFontGetSize(ct_font);
    bold_width = size / 40.0;
    CGContextSetTextDrawingMode(state.context_, kCGTextFillStroke);
    CGContextSetLineWidth(state.context_, bold_width);
    CGContextSetRGBStrokeColor(state.context_,
                               textra_color_get_red_ratio(fill_color),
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
  CGContextSetTextMatrix(state.context_, text_mat);
  CGContextTranslateCTM(state.context_, ox, oy);
  CGContextScaleCTM(state.context_, 1, -1);
  if (painter->shadow_count) {
    DrawGlyphShadows(state.context_, ct_font, glyphs, cg_position, glyph_count,
                     painter, bold_width);
    if (!foreground) {
      CGContextRestoreGState(state.context_);
      return;
    }
  }
  // Color glyphs keep their native rendering instead of an outline mask.
  if (painter->gradient &&
      !(CTFontGetSymbolicTraits(ct_font) & kCTFontColorGlyphsTrait)) {
    CGContextSaveGState(state.context_);
    tttext::ClipGradientGlyphs(state.context_, ct_font, glyphs, cg_position,
                               glyph_count, text_mat, bold_width);
    CGContextScaleCTM(state.context_, 1, -1);
    CGContextTranslateCTM(state.context_, -ox, -oy);
    tttext::DrawCoreGraphicsGradient(state.context_, *painter->gradient);
    CGContextRestoreGState(state.context_);
    if (painter->has_stroke_color && painter->stroke_color) {
      CGContextSetTextDrawingMode(state.context_, kCGTextStroke);
      CTFontDrawGlyphs(ct_font, glyphs, cg_position, glyph_count,
                       state.context_);
    }
  } else {
    CTFontDrawGlyphs(ct_font, glyphs, cg_position, glyph_count, state.context_);
  }
  CGContextRestoreGState(state.context_);
  if (painter->underline) {
    auto underline_y = CTFontGetUnderlinePosition(ct_font);
    auto thickness = CTFontGetUnderlineThickness(ct_font);
    CGContextBeginPath(state.context_);
    CGContextMoveToPoint(state.context_, ox + cg_position[0].x,
                         oy + underline_y);
    CGSize last_advance;
    CTFontGetAdvancesForGlyphs(ct_font, kCTFontOrientationDefault,
                               glyphs + glyph_count - 1, &last_advance, 1);
    CGContextAddLineToPoint(
        state.context_,
        ox + cg_position[glyph_count - 1].x + last_advance.width,
        oy + underline_y);
    CGContextSetLineWidth(state.context_, thickness);
    CGContextSetLineCap(
        state.context_,
        ToCGLineCap(state, static_cast<textra_paint_cap_t>(painter->cap)));
    CGContextSetRGBStrokeColor(state.context_,
                               textra_color_get_red_ratio(fill_color),
                               textra_color_get_green_ratio(fill_color),
                               textra_color_get_blue_ratio(fill_color),
                               textra_color_get_alpha_ratio(fill_color));
    CGContextDrawPath(state.context_, kCGPathStroke);
  }
}

inline void DrawImage(State& state, const char* src, float left, float top,
                      float right, float bottom,
                      const textra_paint_t* painter) {
  if (!CheckValide(state)) return;
}
inline void DrawImageRect(State& state, const char* src, float src_left,
                          float src_top, float src_right, float src_bottom,
                          float dst_left, float dst_top, float dst_right,
                          float dst_bottom, const textra_paint_t* painter,
                          bool srcRectPercent) {
  if (!CheckValide(state)) return;
}
inline BOOL CheckValide(State& state) { return state.context_ != NULL; }
inline CGLineCap ToCGLineCap(State& state, textra_paint_cap_t cap) {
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
inline CGPathDrawingMode ApplyPainterStyle(State& state,
                                           const textra_paint_t* painter) {
  CGPathDrawingMode mode = kCGPathFillStroke;
  auto fill_color = textra_color_t(painter->fill_color);
  auto stroke_color = textra_color_t(painter->stroke_color);
  const bool fill =
      painter->has_fill_color && (fill_color || painter->gradient);
  const bool stroke = painter->has_stroke_color && stroke_color;
  if (fill && stroke) {
    mode = kCGPathFillStroke;
    CGContextSetTextDrawingMode(state.context_, kCGTextFillStroke);
  } else {
    if (fill) {
      mode = kCGPathFill;
      CGContextSetTextDrawingMode(state.context_, kCGTextFill);
    }
    if (stroke) {
      mode = kCGPathStroke;
      CGContextSetTextDrawingMode(state.context_, kCGTextStroke);
    }
  }
  CGContextSetRGBFillColor(state.context_,
                           textra_color_get_red_ratio(fill_color),
                           textra_color_get_green_ratio(fill_color),
                           textra_color_get_blue_ratio(fill_color),
                           textra_color_get_alpha_ratio(fill_color));
  CGContextSetRGBStrokeColor(state.context_,
                             textra_color_get_red_ratio(stroke_color),
                             textra_color_get_green_ratio(stroke_color),
                             textra_color_get_blue_ratio(stroke_color),
                             textra_color_get_alpha_ratio(stroke_color));
  CGContextSetLineWidth(state.context_, painter->stroke_width);
  CGContextSetLineCap(
      state.context_,
      ToCGLineCap(state, static_cast<textra_paint_cap_t>(painter->cap)));
  return mode;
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
inline tttext::Canvas MakeCanvas(CGContextRef target) {
  auto state = std::make_unique<State>();
  state->context_ = target;
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.callbacks = &Callbacks();
  options.native_canvas = state.get();
  state.release();
  return options;
}

}  // namespace cg_canvas

#endif  // SRC_PORTS_NATIVE_IOS_IOS_CANVAS_BASE_H_
