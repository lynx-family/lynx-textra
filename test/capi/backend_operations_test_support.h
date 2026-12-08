// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#ifndef TEST_CAPI_BACKEND_OPERATIONS_TEST_SUPPORT_H_
#define TEST_CAPI_BACKEND_OPERATIONS_TEST_SUPPORT_H_
#include <cstring>

#include "src/capi/textra_paint_internal.h"
#include "src/textlayout/backend_resources.h"

#if __has_include(<skity/hpp/skity_bridge.hpp>)
#include <textra/platform/textra_capi_skity.h>

#include <array>
#include <cmath>
#include <skity/hpp/skity_bridge.hpp>
#include <skity/render/canvas.hpp>
#include <skity/text/typeface.hpp>
#include <vector>

inline std::shared_ptr<textra_typeface_t> CreateSkityTypeface(
    const std::shared_ptr<skity::Typeface>& native) {
  textra_font_manager_options_t options{};
  options.struct_size = sizeof(options);
  if (textra_skity_font_manager_callbacks_initialize(&options)) return {};
  auto* manager = textra_font_manager_create_callback_resource(
      options.manager_callbacks, options.typeface_callbacks, options.userdata,
      options.font_manager, TEXTRA_RENDERING_BACKEND_SKITY);
  if (!manager) {
    options.manager_callbacks->destroy(options.userdata, options.font_manager);
    return {};
  }
  auto bridge = skity_typeface_from_native(native.get());
  auto* face = textra_font_manager_get_typeface_from_native(manager, bridge);
  skity_typeface_destroy(bridge);
  textra_font_manager_destroy(manager);
  return {face, textra_typeface_unref};
}
inline ttoffice::tttext::CanvasOwner CreateSkityCanvas(skity::Canvas* native) {
  auto* record = new textra_canvas_t{};
  record->struct_size = sizeof(*record);
  record->native_canvas = skity_canvas_from_native(native);
  if (textra_skity_canvas_callbacks_initialize(record)) {
    skity_canvas_destroy(static_cast<skity_canvas>(record->native_canvas));
    delete record;
    record = nullptr;
  }
  return {record, [](textra_canvas_t* p) {
            if (!p) return;
            skity_canvas_destroy(static_cast<skity_canvas>(p->native_canvas));
            delete p;
          }};
}

#endif
#if __has_include(<textra/platform/textra_capi_skia.h>) && __has_include("include/core/SkCanvas.h")
#include <textra/platform/textra_capi_skia.h>

inline std::shared_ptr<textra_typeface_t> CreateSkiaTypeface(
    sk_sp<SkTypeface> native) {
  textra_typeface_options_t options{};
  options.struct_size = sizeof(options);
  options.native_font = native.get();
  if (textra_skia_typeface_callbacks_initialize(&options)) return {};
  auto* face = CreatePlatformTypeface(&options);
  return {face, textra_typeface_unref};
}
inline ttoffice::tttext::CanvasOwner CreateSkiaCanvas(SkCanvas* native) {
  auto* record = new textra_canvas_t{};
  record->struct_size = sizeof(*record);
  record->native_canvas = native;
  if (textra_skia_canvas_callbacks_initialize(record)) {
    delete record;
    record = nullptr;
  }
  return {record, [](textra_canvas_t* p) {
            if (!p) return;
            p->callbacks->destroy(p->native_canvas);
            delete p;
          }};
}
#endif
#include <array>
#include <cmath>
#include <vector>

// Small geometry fixture for adapter pixel tests; creates real C gradients.
struct TestGradient {
  textra_gradient_type_t type = TEXTRA_GRADIENT_TYPE_LINEAR;
  struct {
    float angle = 180;
  } linear;
  struct Value {
    float value = 0;
    bool percent = false;
  };
  struct {
    Value center_x{.5f, true}, center_y{.5f, true};
    Value radius_x{}, radius_y{};
  } radial;
  struct {
    float start_angle = 0;
  } conic;
  std::vector<textra_gradient_stop_t> stops;
  std::shared_ptr<textra_resolved_gradient_t> Resolve(
      std::array<float, 4> r) const {
    textra_resolved_gradient_options_t o{};
    o.struct_size = sizeof(o);
    o.type = type;
    const auto value = [](Value v, float length) {
      return v.percent ? v.value * length : v.value;
    };
    o.center = {r[0] + value(radial.center_x, r[2]),
                r[1] + value(radial.center_y, r[3])};
    const float angle = linear.angle * 3.14159265358979323846f / 180;
    const float dx = std::sin(angle), dy = -std::cos(angle);
    const float length = (std::abs(r[2] * dx) + std::abs(r[3] * dy)) / 2;
    const float cx = r[0] + r[2] / 2, cy = r[1] + r[3] / 2;
    o.start = {cx - dx * length, cy - dy * length};
    o.end = {cx + dx * length, cy + dy * length};
    o.radius_x = value(radial.radius_x, r[2]);
    o.radius_y = value(radial.radius_y, r[3]);
    o.start_angle = conic.start_angle;
    o.stops = stops.data();
    o.stop_count = static_cast<uint32_t>(stops.size());
    textra_resolved_gradient_t* g = nullptr;
    if (textra_resolved_gradient_create(&o, &g)) return {};
    g->bounds = {r[0], r[1], r[0] + r[2], r[1] + r[3]};
    return {g, textra_resolved_gradient_destroy};
  }
};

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
void TestCanvasDrawPath(Canvas* canvas, const textra_path_t* path,
                        textra_paint_t* painter);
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
