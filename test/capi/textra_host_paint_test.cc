// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <textra/textra.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "src/capi/textra_paint_internal.h"
#include "test/capi/canvas_operations_test_support.h"

#define CHECK(x)                                      \
  do {                                                \
    if (!(x)) {                                       \
      std::fprintf(stderr, "%d: %s\n", __LINE__, #x); \
      std::abort();                                   \
    }                                                 \
  } while (0)
#define CHECK_EQ(a, b) CHECK((a) == (b))
#define CHECK_GT(a, b) CHECK((a) > (b))
#define OK(x) CHECK_EQ((x), TEXTRA_STATUS_OK)

namespace {
struct State {
  int destroyed = 0;
  int custom_draws = 0;
  int normal_draws = 0;
  int object = 17;
  void* expected = &object;
  bool mixed = false;
  float expected_skew = 0;
  void* native_font = nullptr;
  bool expected_bold = false;
  bool expected_italic = false;
  std::vector<void*> seen;
};

void TEXTRA_CALL DestroyPaint(void* userdata, void* object) {
  auto& state = *static_cast<State*>(userdata);
  CHECK(object == &state.object);
  ++state.destroyed;
}
void TEXTRA_CALL DestroyFace(void*, void* object) { CFRelease(object); }
textra_status_t TEXTRA_CALL MatchFont(void*, void*, const char*,
                                      const textra_font_style_t*, void** out) {
  *out = const_cast<void*>(static_cast<const void*>(
      CTFontCreateWithName(CFSTR("Helvetica"), 20, nullptr)));
  return *out ? TEXTRA_STATUS_OK : TEXTRA_STATUS_NOT_FOUND;
}
textra_status_t TEXTRA_CALL ImportFont(void*, void*, const void* object,
                                       void** out) {
  *out = const_cast<void*>(CFRetain(object));
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL ExportFont(void*, void*, void* face,
                                       const void** out) {
  *out = face;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL NativeFont(void*, void* face, const void** out) {
  *out = face;
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL GetFontStyle(void*, void*,
                                         textra_font_style_t* out) {
  *out = {400, 5, TEXTRA_FONT_SLANT_UPRIGHT};
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL Metrics(void*, const textra_font_t* font,
                                    textra_font_metrics_t* out) {
  void* face = textra_font_get_native_typeface(font);
  float size = textra_font_get_size(font);

  auto native_font = CTFontCreateCopyWithAttributes(
      static_cast<CTFontRef>(face), size, nullptr, nullptr);
  out->ascent = -CTFontGetAscent(native_font);
  out->descent = CTFontGetDescent(native_font);
  out->top = out->ascent;
  out->bottom = out->descent;
  out->font_size = size;
  CFRelease(native_font);
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL DrawGlyphs(void* canvas, const textra_font_t* font,
                                       uint32_t count, const uint16_t*,
                                       textra_write_direction_t direction,
                                       float, float, const float*, const float*,
                                       const textra_paint_t* paint) {
  auto& state = *static_cast<State*>(canvas);
  CHECK_GT(count, 0);
  void* object = reinterpret_cast<void*>(1);
  OK(textra_paint_get_host_object(paint, &object));
  if (!state.mixed) CHECK(object == state.expected);
  state.seen.push_back(object);
  CHECK(font);
  CHECK_EQ(textra_font_get_size(font), 20);
  CHECK_EQ(paint->text_skew, state.expected_skew);
  if (state.native_font)
    CHECK(textra_font_get_native_font(font) == state.native_font);
  state.native_font = textra_font_get_native_font(font);
  CHECK_EQ(paint->fake_bold, state.expected_bold);
  CHECK_EQ(paint->fake_italic, state.expected_italic);
  if (object)
    ++state.custom_draws;
  else
    ++state.normal_draws;
  return TEXTRA_STATUS_OK;
}

struct Fixture {
  textra_backend_canvas_api_t canvas_api{};
  textra_canvas_t canvas{};
  State state;
  textra_text_layout_t* engine = nullptr;
  textra_paragraph_t* paragraph = nullptr;
  textra_text_context_t* context = nullptr;
  textra_layout_region_t* region = nullptr;
  textra_layout_drawer_t* drawer = nullptr;
  Fixture() {
    textra_backend_font_manager_api_t managers{};
    managers.struct_size = sizeof(managers);
    managers.version = TEXTRA_ABI_VERSION;
    managers.destroy = [](void*, void*) {};
    managers.match_family_style = MatchFont;
    managers.match_generic_family = MatchFont;
    managers.legacy_make_typeface = MatchFont;
    managers.create_typeface_from_native_font = ImportFont;
    managers.get_native_font = ExportFont;
    textra_backend_typeface_api_t faces{};
    faces.struct_size = sizeof(faces);
    faces.version = TEXTRA_ABI_VERSION;
    faces.destroy = DestroyFace;
    faces.font_style = GetFontStyle;
    faces.font_callbacks.get_metrics = Metrics;
    faces.get_native_font = NativeFont;
    textra_font_manager_options_t source{sizeof(source), &state, &managers,
                                         &faces, nullptr};
    textra_text_layout_options_t layout{};
    layout.struct_size = sizeof(layout);
    layout.backend = TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT;
    layout.default_font_manager = &source;
    OK(textra_text_layout_create(&layout, &engine));
    textra_paragraph_options_t para{};
    para.struct_size = sizeof(para);
    OK(textra_paragraph_create(&para, &paragraph));
    OK(textra_text_context_create(&context));
    textra_layout_region_options_t bounds{};
    bounds.struct_size = sizeof(bounds);
    bounds.width = bounds.height = 500;
    bounds.width_mode = bounds.height_mode = TEXTRA_LAYOUT_MODE_AT_MOST;
    OK(textra_layout_region_create(&bounds, &region));

    canvas_api.struct_size = sizeof(canvas_api);
    canvas_api.version = TEXTRA_ABI_VERSION;
    canvas_api.draw_glyphs = DrawGlyphs;
    canvas = {sizeof(canvas), TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT, 0,
              &state, &canvas_api};
    textra_layout_drawer_options_t draw{sizeof(draw), &canvas, nullptr,
                                        nullptr};
    OK(InitializeTestCanvas(draw.canvas));
    OK(textra_layout_drawer_create(&draw, &drawer));
  }
  ~Fixture() {
    textra_layout_drawer_destroy(drawer);
    textra_layout_region_destroy(region);
    textra_text_context_destroy(context);
    textra_paragraph_destroy(paragraph);
    CHECK_EQ(state.destroyed, 1);
    textra_text_layout_destroy(engine);
  }
};

void CheckAnalysis(const Fixture& f, float width, float height) {
  textra_paragraph_metrics_t metrics{};
  metrics.struct_size = sizeof(metrics);
  OK(textra_paragraph_get_metrics(f.paragraph, &metrics));
  float min = 0, max = 0;
  OK(textra_paragraph_get_intrinsic_widths(f.paragraph, &min, &max));
  CHECK_GT(max, 0);
  textra_text_range_t boundary{};
  OK(textra_paragraph_get_word_boundary(f.paragraph, 0, &boundary));
  OK(textra_paragraph_get_grapheme_boundary(f.paragraph, 0, &boundary));
  textra_layout_region_metrics_t region_metrics{};
  region_metrics.struct_size = sizeof(region_metrics);
  OK(textra_layout_region_get_metrics(f.region, &region_metrics));
  CHECK(region_metrics.width == width && region_metrics.height == height);
}

void TestLifetimeAndPaintEdits() {
  Fixture f;
  textra_host_paint_options_t paint_options{
      sizeof(paint_options), &f.state.object, &f.state, DestroyPaint};
  textra_host_paint_t* paint = nullptr;
  auto invalid = paint_options;
  invalid.paint = nullptr;
  CHECK(textra_host_paint_create(&invalid, &paint) ==
        TEXTRA_STATUS_INVALID_ARGUMENT);
  CHECK(!paint && !f.state.destroyed);
  OK(textra_host_paint_create(&paint_options, &paint));
  textra_style_t* style = nullptr;
  OK(textra_style_create(&style));
  OK(textra_style_set_text_size(style, 20));
  OK(textra_style_set_foreground_paint(style, paint));
  textra_style_t* clone = nullptr;
  OK(textra_style_clone(style, &clone));
  textra_host_paint_destroy(paint);
  OK(textra_style_reset(style));
  CHECK(!f.state.destroyed);
  textra_paragraph_style_t* para_style = nullptr;
  OK(textra_paragraph_style_create(&para_style));
  OK(textra_paragraph_style_set_default_style(para_style, clone));
  OK(textra_paragraph_set_paragraph_style(f.paragraph, para_style));
  textra_paragraph_style_destroy(para_style);
  OK(textra_paragraph_add_text_run(f.paragraph, nullptr, "paint", 5));
  textra_style_destroy(clone);
  textra_style_destroy(style);
  CHECK(!f.state.destroyed);
  textra_layout_flow_t flow;
  OK(textra_text_layout_layout(f.engine, f.paragraph, f.region, f.context,
                               &flow));
  CHECK(flow == TEXTRA_LAYOUT_FLOW_NORMAL);
  textra_layout_region_metrics_t metrics{};
  metrics.struct_size = sizeof(metrics);
  OK(textra_layout_region_get_metrics(f.region, &metrics));
  const auto width = metrics.width, height = metrics.height;
  textra_layout_position_t* position = nullptr;
  OK(textra_text_context_save_position(f.context, &position));
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  CHECK_EQ(f.state.custom_draws, 2);
  // Drawing-only skew edits preserve the shaped Font and layout geometry.
  OK(textra_paragraph_save_style(f.paragraph));
  OK(textra_style_create(&style));
  OK(textra_style_set_text_skew(style, 0.3f));
  textra_text_range_t all_text{0, 5};
  OK(textra_paragraph_apply_style(f.paragraph, style, &all_text));
  f.state.expected_skew = 0.3f;
  CheckAnalysis(f, width, height);
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  OK(textra_paragraph_restore_style(f.paragraph));
  f.state.expected_skew = 0;
  textra_style_destroy(style);
  style = nullptr;
  // Manual synthesis is a reversible paint edit, with no native font creation.
  OK(textra_paragraph_save_style(f.paragraph));
  OK(textra_style_create(&style));
  OK(textra_style_set_bold(style, TEXTRA_TRUE));
  OK(textra_style_set_italic(style, TEXTRA_TRUE));
  OK(textra_paragraph_apply_style(f.paragraph, style, &all_text));
  f.state.expected_bold = true;
  f.state.expected_italic = true;
  CheckAnalysis(f, width, height);
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  OK(textra_paragraph_restore_style(f.paragraph));
  f.state.expected_bold = false;
  f.state.expected_italic = false;
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  textra_style_destroy(style);
  style = nullptr;

  OK(textra_paragraph_save_style(f.paragraph));
  OK(textra_style_create(&style));
  OK(textra_style_set_foreground_paint(style, nullptr));
  OK(textra_style_set_foreground_color(style, 0xff123456));
  textra_bool_t present = TEXTRA_FALSE;
  OK(textra_style_has_attribute(style, TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_PAINT,
                                &present));
  CHECK(present == TEXTRA_TRUE);
  textra_text_range_t range{0, 5};
  OK(textra_paragraph_apply_style(f.paragraph, style, &range));
  CheckAnalysis(f, width, height);
  f.state.expected = nullptr;
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  CHECK_EQ(f.state.normal_draws, 1);
  OK(textra_paragraph_restore_style(f.paragraph));
  CheckAnalysis(f, width, height);
  OK(textra_text_context_reset(f.context));
  OK(textra_text_context_restore_position(f.context, position));
  f.state.expected = &f.state.object;
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  CHECK_EQ(f.state.custom_draws, 7);
  // A range-local clear splits drawing without changing glyph placement.
  OK(textra_paragraph_save_style(f.paragraph));
  textra_text_range_t middle{1, 4};
  OK(textra_paragraph_apply_style(f.paragraph, style, &middle));
  f.state.mixed = true;
  f.state.seen.clear();
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  CHECK((f.state.seen ==
         std::vector<void*>{&f.state.object, nullptr, &f.state.object}));
  f.state.mixed = false;
  OK(textra_paragraph_restore_style(f.paragraph));
  CheckAnalysis(f, width, height);

  // A host paint cannot be silently ignored by a built-in native canvas.
  auto color_space = CGColorSpaceCreateDeviceRGB();
  auto native_canvas = CGBitmapContextCreate(
      nullptr, 32, 32, 8, 128, color_space, kCGImageAlphaPremultipliedLast);
  CHECK(native_canvas != nullptr);
  textra_canvas_options_t native_options{};
  native_options.struct_size = sizeof(native_options);
  native_options.backend = TEXTRA_RENDERING_BACKEND_MACOS;
  native_options.native_canvas = native_canvas;
  textra_layout_drawer_options_t native_draw{};
  native_draw.struct_size = sizeof(native_draw);
  native_draw.canvas = &native_options;
  textra_layout_drawer_t* native_drawer = nullptr;
  OK(InitializeTestCanvas(native_draw.canvas));
  OK(textra_layout_drawer_create(&native_draw, &native_drawer));
  CHECK(textra_layout_drawer_draw_region(native_drawer, f.region) ==
        TEXTRA_STATUS_UNSUPPORTED);
  textra_layout_drawer_destroy(native_drawer);
  CGContextRelease(native_canvas);
  CGColorSpaceRelease(color_space);
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  CheckAnalysis(f, width, height);

  textra_style_t* queried = nullptr;
  OK(textra_paragraph_query_style(f.paragraph, 0, &queried));
  textra_host_paint_t* retained = nullptr;
  OK(textra_style_get_foreground_paint(queried, &retained));
  CHECK(retained != nullptr);
  textra_style_destroy(queried);
  textra_host_paint_destroy(retained);
  OK(textra_style_unset_attribute(style,
                                  TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_PAINT));
  OK(textra_style_has_attribute(style, TEXTRA_STYLE_ATTRIBUTE_FOREGROUND_PAINT,
                                &present));
  CHECK(present == TEXTRA_FALSE);
  OK(textra_style_set_text_size(style, 30));
  CHECK(textra_paragraph_apply_style(f.paragraph, style, &range) ==
        TEXTRA_STATUS_UNSUPPORTED);
  CheckAnalysis(f, width, height);
  // The normal resolved-gradient path preserves the same geometry too.
  OK(textra_style_reset(style));
  textra_gradient_stop_t stops[]{{0xff000000, 0}, {0xffffffff, 1}};
  textra_resolved_gradient_options_t gradient_options{};
  gradient_options.struct_size = sizeof(gradient_options);
  gradient_options.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  gradient_options.end.x = 100;
  gradient_options.stops = stops;
  gradient_options.stop_count = 2;
  textra_resolved_gradient_t* gradient = nullptr;
  OK(textra_resolved_gradient_create(&gradient_options, &gradient));
  OK(textra_style_set_foreground_gradient(style, gradient));
  textra_resolved_gradient_destroy(gradient);
  OK(textra_paragraph_apply_style(f.paragraph, style, &range));
  CheckAnalysis(f, width, height);
  OK(textra_layout_drawer_draw_region(f.drawer, f.region));
  textra_style_destroy(style);
  textra_layout_position_destroy(position);
  CHECK(!f.state.destroyed);
}
void TestSingleLineSynthesis() {
  for (bool automatic : {false, true}) {
    for (bool manual : {false, true}) {
      Fixture f;
      textra_paragraph_destroy(f.paragraph);
      textra_paragraph_options_t options{};
      options.struct_size = sizeof(options);
      options.type = TEXTRA_PARAGRAPH_TYPE_SINGLE_LINE;
      OK(textra_paragraph_create(&options, &f.paragraph));
      textra_host_paint_options_t paint_options{
          sizeof(paint_options), &f.state.object, &f.state, DestroyPaint};
      textra_host_paint_t* paint = nullptr;
      OK(textra_host_paint_create(&paint_options, &paint));
      textra_style_t* style = nullptr;
      OK(textra_style_create(&style));
      OK(textra_style_set_text_size(style, 20));
      OK(textra_style_set_foreground_paint(style, paint));
      OK(textra_style_set_bold(style, manual));
      OK(textra_style_set_italic(style, manual));
      OK(textra_style_set_text_skew(style, 0.3f));
      if (automatic) {
        textra_font_descriptor_t* descriptor = nullptr;
        OK(textra_font_descriptor_create(&descriptor));
        textra_font_style_t requested{900, 5, TEXTRA_FONT_SLANT_ITALIC};
        OK(textra_font_descriptor_set_font_style(descriptor, &requested));
        OK(textra_style_set_font_descriptor(style, descriptor));
        textra_font_descriptor_destroy(descriptor);
      }
      OK(textra_paragraph_add_text_run(f.paragraph, style, "paint", 5));
      textra_style_destroy(style);
      textra_host_paint_destroy(paint);
      OK(textra_text_layout_layout_single_line(f.engine, f.paragraph,
                                               f.context));
      f.state.expected_bold = automatic || manual;
      f.state.expected_italic = automatic || manual;
      f.state.expected_skew = 0.3f;
      OK(textra_layout_drawer_draw_single_line(f.drawer, f.paragraph, 0, 0));
      OK(textra_layout_drawer_draw_single_line(f.drawer, f.paragraph, 0, 0));
    }
  }
}
}  // namespace

int main() {
  TestLifetimeAndPaintEdits();
  TestSingleLineSynthesis();
  std::puts(
      "C API host paint lifetime, routing and layout preservation passed");
}
