// Copyright 2025 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#ifndef Mocks_h
#define Mocks_h

#include <gmock/gmock.h>

#include "src/textlayout/tt_shaper.h"
#include "test/callback_providers.h"

namespace ttoffice {
namespace tttext {

class MockTTShaper : public TTShaper {
 public:
  explicit MockTTShaper(FontmgrCollection& font_collection) noexcept
      : TTShaper(font_collection) {}

  explicit MockTTShaper(std::unique_ptr<FontmgrCollection> fonts)
      : TTShaper(*fonts), owned_fonts_(std::move(fonts)) {}

 private:
  std::unique_ptr<FontmgrCollection> owned_fonts_;

 public:
  MOCK_METHOD(void, OnShapeText, (const ShapeKey&, ShapeResult*), (const));
};

class MockTypefaceHelper : public TypefaceProvider<MockTypefaceHelper> {
 public:
  explicit MockTypefaceHelper(uint32_t unique_id = 1)
      : TypefaceProvider<MockTypefaceHelper>(unique_id) {}

  MOCK_METHOD(float, GetHorizontalAdvance, (GlyphID glyph_id, float font_size),
              (const));
  MOCK_METHOD(void, GetHorizontalAdvances,
              (GlyphID glyph_ids[], uint32_t count, float widths[],
               float font_size),
              (const));
  MOCK_METHOD(void, GetWidthBound,
              (float* rect_ltwh, GlyphID glyph_id, float font_size), (const));
  MOCK_METHOD(void, GetWidthBounds,
              (float* rect_ltrb, GlyphID glyph_ids[], uint32_t glyph_count,
               float font_size),
              ());
  MOCK_METHOD(const void*, GetFontData, (), (const));
  MOCK_METHOD(size_t, GetFontDataSize, (), (const));
  MOCK_METHOD(int, GetFontIndex, (), (const));
  MOCK_METHOD(uint16_t, UnicharToGlyph,
              (Unichar codepoint, uint32_t variationSelector), (const));
  MOCK_METHOD(void, UnicharsToGlyphs,
              (const Unichar* unichars, uint32_t count, GlyphID* glyphs),
              (const));
  MOCK_METHOD(uint32_t, GetUnitsPerEm, (), (const));
  MOCK_METHOD(void, OnCreateFontInfo,
              (textra_font_metrics_t * info, float font_size), (const));
};

class MockCanvasHelper : public CanvasProvider<MockCanvasHelper> {
 public:
  MOCK_METHOD(PaintOwner, CreatePainter, (), ());
  MOCK_METHOD(void, StartPaint, (), ());
  MOCK_METHOD(void, EndPaint, (), ());

  MOCK_METHOD(void, Save, (), ());
  MOCK_METHOD(void, Restore, (), ());
  MOCK_METHOD(void, Translate, (float dx, float dy), ());
  MOCK_METHOD(void, Scale, (float sx, float sy), ());
  MOCK_METHOD(void, Rotate, (float degrees), ());
  MOCK_METHOD(void, Skew, (float sx, float sy), ());
  MOCK_METHOD(void, ClipRect,
              (float left, float top, float right, float bottom,
               bool doAntiAlias),
              ());
  MOCK_METHOD(void, Clear, (), ());
  MOCK_METHOD(void, ClearRect,
              (float left, float top, float right, float bottom), ());
  MOCK_METHOD(void, FillRect,
              (float left, float top, float right, float bottom,
               uint32_t color),
              ());
  MOCK_METHOD(void, DrawColor, (uint32_t color), ());
  MOCK_METHOD(void, DrawLine,
              (float x1, float y1, float x2, float y2, textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawRect,
              (float left, float top, float right, float bottom,
               textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawOval,
              (float left, float top, float right, float bottom,
               textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawCircle,
              (float x, float y, float radius, textra_paint_t* painter), ());
  MOCK_METHOD(void, DrawArc,
              (float left, float top, float right, float bottom,
               float startAngle, float sweepAngle, bool useCenter,
               textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawPath,
              (const textra_path_t* path, textra_paint_t* painter), ());
  MOCK_METHOD(void, DrawArcTo,
              (float start_x, float start_y, float mid_x, float mid_y,
               float end_x, float end_y, float radius, textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawText,
              (const tttext::Typeface* font, const char* text,
               uint32_t text_bytes, float x, float y, textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawGlyphs,
              (const tttext::Typeface* font, uint32_t glyph_count,
               const uint16_t* glyphs, textra_write_direction_t direction,
               float origin_x, float origin_y, float* x, float* y,
               textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawImage,
              (const char* src, float left, float top, float right,
               float bottom, textra_paint_t* painter),
              ());
  MOCK_METHOD(void, DrawImageRect,
              (const char* src, float src_left, float src_top, float src_right,
               float src_bottom, float dst_left, float dst_top, float dst_right,
               float dst_bottom, textra_paint_t* painter, bool srcRectPercent),
              ());
  MOCK_METHOD(void, DrawRoundRect,
              (float left, float top, float right, float bottom, float radius,
               textra_paint_t* painter),
              ());
};
}  // namespace tttext
}  // namespace ttoffice
#endif
