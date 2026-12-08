// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef TEST_CAPI_BACKEND_OPERATIONS_TEST_SUPPORT_H_
#define TEST_CAPI_BACKEND_OPERATIONS_TEST_SUPPORT_H_
#include <cstring>

#include "src/capi/textra_paint_internal.h"
#include "src/textlayout/backend_resources.h"

namespace ttoffice {
namespace tttext {
inline PaintOwner TestPaintFromProperties(const textra_paint_t* view) {
  textra_paint_t* paint = nullptr;
  if (!view || textra_paint_create(&paint) != TEXTRA_STATUS_OK)
    return {nullptr, textra_paint_destroy};
  paint->fill_color = view->fill_color;
  paint->stroke_color = view->stroke_color;
  paint->stroke_width = view->stroke_width;
  paint->stroke_miter = view->stroke_miter;
  paint->text_size = view->text_size;
  paint->text_skew = view->text_skew;
  paint->underline = view->underline;
  paint->cap = view->cap;
  paint->join = view->join;
  if (textra_paint_set_font_family(
          paint, view->font_family,
          view->font_family ? static_cast<uint32_t>(strlen(view->font_family))
                            : 0) ||
      textra_paint_set_shadows(paint, view->shadows, view->shadow_count) ||
      textra_paint_set_fill_gradient(paint, view->gradient)) {
    textra_paint_destroy(paint);
    paint = nullptr;
  }
  return {paint, textra_paint_destroy};
}
inline PaintOwner TestCreatePaint(Canvas* canvas = nullptr) {
  textra_paint_t* paint = nullptr;
  if (canvas)
    textra_canvas_create_paint(canvas, &paint);
  else
    textra_paint_create(&paint);
  return {paint, textra_paint_destroy};
}
void TestCanvasStartPaint(Canvas*);
void TestCanvasEndPaint(Canvas*);
void TestCanvasSave(Canvas*);
void TestCanvasRestore(Canvas*);
void TestCanvasTranslate(Canvas*, float, float);
void TestCanvasDrawColor(Canvas*, uint32_t);
void TestCanvasDrawLine(Canvas*, float, float, float, float, textra_paint_t*);
void TestCanvasDrawRect(Canvas*, float, float, float, float, textra_paint_t*);
void TestCanvasDrawImage(Canvas*, const char*, float, float, float, float,
                         textra_paint_t*);
// Test adapters for callback operations that core rendering does not call.
void TestCanvasClipRect(Canvas* canvas, float left, float top, float right,
                        float bottom, bool antialias);
void TestCanvasClear(Canvas* canvas);
void TestCanvasDrawCircle(Canvas* canvas, float x, float y, float radius,
                          textra_paint_t* painter);
void TestCanvasDrawPath(Canvas* canvas, const textra_path_t* path, textra_paint_t* painter);
void TestCanvasDrawText(Canvas* canvas, const Typeface* typeface,
                        const char* text, uint32_t text_bytes, float x, float y,
                        textra_paint_t* painter);
void TestCanvasDrawGlyphs(Canvas* canvas, const Typeface* typeface,
                          uint32_t glyph_count, const uint16_t* glyphs,
                          textra_write_direction_t direction, float origin_x,
                          float origin_y, float* x, float* y,
                          textra_paint_t* painter);
void TestCanvasDrawRoundRect(Canvas* canvas, float left, float top, float right,
                             float bottom, float radius,
                             textra_paint_t* painter);
int TestFontManagerCountFamilies(const FontManager* manager);
TypefaceRef TestFontManagerMatchFamilyStyleLiteral(
    FontManager* manager, const char* family,
    const textra_font_style_t& font_style);
TypefaceRef TestFontManagerLegacyMakeTypeface(const FontManager* manager,
                                              const char* family,
                                              textra_font_style_t font_style);
}  // namespace tttext
}  // namespace ttoffice
#endif  // TEST_CAPI_BACKEND_OPERATIONS_TEST_SUPPORT_H_
