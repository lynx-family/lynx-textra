// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <textra/capi/textra.h>

#include <cstdio>
#include <cstdlib>
#include <vector>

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
  const textra_backend_paint_t* last_view = nullptr;
  bool mixed = false;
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
textra_status_t TEXTRA_CALL FontStyle(void*, void*, textra_font_style_t* out) {
  *out = {400, 5, TEXTRA_FONT_SLANT_UPRIGHT};
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL Metrics(void*, void* face, float size,
                                    textra_backend_font_metrics_t* out) {
  auto font = CTFontCreateCopyWithAttributes(static_cast<CTFontRef>(face), size,
                                             nullptr, nullptr);
  out->ascent = -CTFontGetAscent(font);
  out->descent = CTFontGetDescent(font);
  out->top = out->ascent;
  out->bottom = out->descent;
  out->font_size = size;
  CFRelease(font);
  return TEXTRA_STATUS_OK;
}
textra_status_t TEXTRA_CALL DrawGlyphs(void* userdata, void*, void*,
                                       uint32_t count, const uint16_t*,
                                       const char*, uint32_t, float, float,
                                       float*, float*,
                                       const textra_backend_paint_t* paint) {
  auto& state = *static_cast<State*>(userdata);
  CHECK_GT(count, 0);
  void* object = reinterpret_cast<void*>(1);
  OK(textra_backend_paint_get_host_object(paint, &object));
  if (!state.mixed) CHECK(object == state.expected);
  state.seen.push_back(object);
  CHECK_EQ(paint->text_size, 20);
  if (object)
    ++state.custom_draws;
  else
    ++state.normal_draws;
  state.last_view = paint;
  return TEXTRA_STATUS_OK;
}

struct Fixture {
  State state;
  textra_text_layout_t* engine = nullptr;
  textra_paragraph_t* paragraph = nullptr;
  textra_text_context_t* context = nullptr;
  textra_layout_region_t* region = nullptr;
  textra_layout_drawer_t* drawer = nullptr;
  Fixture() {
    textra_backend_font_manager_api_t managers{};
    managers.struct_size = sizeof(managers);
    managers.version = TEXTRA_FONT_MANAGER_API_VERSION;
    managers.destroy = [](void*, void*) {};
    managers.match_family_style = MatchFont;
    managers.match_generic_family = MatchFont;
    managers.legacy_make_typeface = MatchFont;
    managers.create_typeface_from_platform_font = ImportFont;
    managers.platform_font = ExportFont;
    textra_backend_typeface_api_t faces{};
    faces.struct_size = sizeof(faces);
    faces.version = TEXTRA_TYPEFACE_API_VERSION;
    faces.destroy = DestroyFace;
    faces.font_style = FontStyle;
    faces.font_info = Metrics;
    faces.native_font = NativeFont;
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
    textra_backend_canvas_api_t canvas_api{};
    canvas_api.struct_size = sizeof(canvas_api);
    canvas_api.version = TEXTRA_CANVAS_API_VERSION;
    canvas_api.draw_glyphs = DrawGlyphs;
    textra_canvas_options_t canvas{sizeof(canvas),
                                   TEXTRA_RENDERING_BACKEND_SKITY_CORETEXT,
                                   0,
                                   &state,
                                   &canvas_api,
                                   &state};
    textra_layout_drawer_options_t draw{sizeof(draw), &canvas, nullptr,
                                        nullptr};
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
  void* outside = reinterpret_cast<void*>(1);
  CHECK(textra_backend_paint_get_host_object(f.state.last_view, &outside) ==
        TEXTRA_STATUS_INVALID_STATE);
  CHECK(outside == nullptr);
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
  CHECK_EQ(f.state.custom_draws, 3);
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
}  // namespace

int main() {
  TestLifetimeAndPaintEdits();
  std::puts(
      "C API host paint lifetime, routing and layout preservation passed");
}
