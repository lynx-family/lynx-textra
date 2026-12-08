// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include "test/capi/backend_operations_test_support.h"

#include "src/capi/textra_internal.h"
#include "src/capi/textra_paint_internal.h"
#include "src/textlayout/backend_resources.h"
#include "test/capi/canvas_paint_test_support.h"
using namespace textra_capi;
namespace ttoffice {
namespace tttext {

void TestCanvasStartPaint(Canvas* canvas) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->start_paint;
  if (callback) textra_capi::Fail(callback(canvas->native_canvas));
}

void TestCanvasEndPaint(Canvas* canvas) {
  auto callback = canvas->callbacks->end_paint;
  if (callback) textra_capi::Fail(callback(canvas->native_canvas));
}

void TestCanvasSave(Canvas* canvas) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->save;
  if (callback) textra_capi::Fail(callback(canvas->native_canvas));
}

void TestCanvasRestore(Canvas* canvas) {
  auto callback = canvas->callbacks->restore;
  if (callback) textra_capi::Fail(callback(canvas->native_canvas));
}

void TestCanvasTranslate(Canvas* canvas, float dx, float dy) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->translate;
  if (callback) textra_capi::Fail(callback(canvas->native_canvas, dx, dy));
}

void TestCanvasDrawColor(Canvas* canvas, uint32_t color) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_color;
  if (callback) textra_capi::Fail(callback(canvas->native_canvas, color));
}

void TestCanvasDrawLine(Canvas* canvas, float x1, float y1, float x2, float y2,
                        textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_line;
  if (!callback) return;
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, x1, y1, x2, y2,
                             painter ? &paint_view.value : nullptr));
}

void TestCanvasDrawRect(Canvas* canvas, float left, float top, float right,
                        float bottom, textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_rect;
  if (!callback) return;
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, left, top, right, bottom,
                             painter ? &paint_view.value : nullptr));
}

void TestCanvasDrawImage(Canvas* canvas, const char* source, float left,
                         float top, float right, float bottom,
                         textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_image;
  if (!callback) return;
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, source, left, top, right,
                             bottom, painter ? &paint_view.value : nullptr));
}

void TestCanvasClipRect(Canvas* canvas, float left, float top, float right,
                        float bottom, bool antialias) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->clip_rect;
  if (callback)
    textra_capi::Fail(
        callback(canvas->native_canvas, left, top, right, bottom, antialias));
}

void TestCanvasClear(Canvas* canvas) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->clear;
  if (callback) textra_capi::Fail(callback(canvas->native_canvas));
}

void TestCanvasDrawCircle(Canvas* canvas, float x, float y, float radius,
                          textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_circle;
  if (!callback) return;
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, x, y, radius,
                             painter ? &paint_view.value : nullptr));
}

void TestCanvasDrawPath(Canvas* canvas, const textra_path_t* path, textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_path;
  if (!callback) return;
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, path,
                             painter ? &paint_view.value : nullptr));
}

void TestCanvasDrawText(Canvas* canvas, const Typeface* typeface,
                        const char* text, uint32_t text_bytes, float x, float y,
                        textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_text;
  if (!callback) return;
  auto font = ttoffice::tttext::FontRef(
      textra_font_create(const_cast<Typeface*>(typeface),
                         painter ? painter->text_size : 24),
      textra_font_unref);
  if (!font) {
    textra_capi::Fail(TEXTRA_STATUS_UNSUPPORTED);
    return;
  }
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, font.get(), text,
                             text_bytes, x, y,
                             painter ? &paint_view.value : nullptr));
}

void TestCanvasDrawGlyphs(Canvas* canvas, const Typeface* typeface,
                          uint32_t glyph_count, const uint16_t* glyphs,
                          textra_write_direction_t direction, float origin_x,
                          float origin_y, float* x, float* y,
                          textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_glyphs;
  if (!callback) return;
  auto font = ttoffice::tttext::FontRef(
      textra_font_create(const_cast<Typeface*>(typeface),
                         painter ? painter->text_size : 24),
      textra_font_unref);
  if (!font) {
    textra_capi::Fail(TEXTRA_STATUS_UNSUPPORTED);
    return;
  }
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, font.get(), glyph_count,
                             glyphs, direction, origin_x, origin_y, x, y,
                             painter ? &paint_view.value : nullptr));
}

void TestCanvasDrawRoundRect(Canvas* canvas, float left, float top, float right,
                             float bottom, float radius,
                             textra_paint_t* painter) {
  if (operation && operation->error) return;
  auto callback = canvas->callbacks->draw_round_rect;
  if (!callback) return;
  TestCanvasPaint paint_view;
  InitializeTestCanvasPaint(&paint_view, painter, canvas, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      paint_view_guard(&paint_view, DestroyTestCanvasPaint);
  if (paint_view.status != TEXTRA_STATUS_OK) {
    textra_capi::Fail(paint_view.status);
    return;
  }
  textra_capi::Fail(callback(canvas->native_canvas, left, top, right, bottom,
                             radius, painter ? &paint_view.value : nullptr));
}

int TestFontManagerCountFamilies(const FontManager* manager) {
  int32_t n = 0;
  manager->callbacks.count_families(manager->userdata, manager->native_manager,
                                    &n);
  return n;
}

TypefaceRef TestFontManagerMatchFamilyStyleLiteral(
    FontManager* manager, const char* family,
    const textra_font_style_t& font_style) {
  const textra_font_style_t style{font_style.weight, font_style.width,
                                  font_style.slant};
  void* face = nullptr;
  auto status = manager->callbacks.match_family_style_literal(
      manager->userdata, manager->native_manager, family, &style, &face);
  return ttoffice::tttext::AdoptTypefaceRef(
      textra_font_manager_adopt_typeface(manager, face, status));
}

TypefaceRef TestFontManagerLegacyMakeTypeface(const FontManager* manager,
                                              const char* family,
                                              textra_font_style_t font_style) {
  const textra_font_style_t style{font_style.weight, font_style.width,
                                  font_style.slant};
  void* face = nullptr;
  auto status = manager->callbacks.legacy_make_typeface(
      manager->userdata, manager->native_manager, family, &style, &face);
  return ttoffice::tttext::AdoptTypefaceRef(
      textra_font_manager_adopt_typeface(manager, face, status));
}
}  // namespace tttext
}  // namespace ttoffice
