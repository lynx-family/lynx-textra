// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0.
#include <gtest/gtest.h>
#include <textra/textra.h>

#include <limits>
#include <type_traits>

#include "src/capi/textra_canvas_internal.h"
#include "src/capi/textra_internal.h"
#include "src/capi/textra_paint_internal.h"
#include "test/capi/canvas_paint_test_support.h"

namespace {
using Paint = std::unique_ptr<textra_paint_t, decltype(&textra_paint_destroy)>;
Paint CreatePaint() {
  textra_paint_t* paint = nullptr;
  EXPECT_EQ(textra_paint_create(&paint), TEXTRA_STATUS_OK);
  return Paint(paint, textra_paint_destroy);
}
TEST(PaintCapi, BorrowedPropertiesPreserveOwnershipAndAllowSelfAssignment) {
  auto paint = CreatePaint();
  int destroyed = 0;
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &destroyed;
  options.destroy = [](void*, void* object) { ++*static_cast<int*>(object); };
  textra_host_paint_t* host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_host_paint(paint.get(), host), TEXTRA_STATUS_OK);
  textra_host_paint_destroy(host);
  ASSERT_EQ(textra_paint_set_font_family(paint.get(), "custom", 6),
            TEXTRA_STATUS_OK);
  textra_text_shadow_t shadow{0xff123456, 2, 3, 4};
  ASSERT_EQ(textra_paint_set_shadows(paint.get(), &shadow, 1),
            TEXTRA_STATUS_OK);
  textra_gradient_stop_t stops[]{{0xffff0000, 0}, {0xff0000ff, 1}};
  textra_resolved_gradient_options_t gradient_options{};
  gradient_options.struct_size = sizeof(gradient_options);
  gradient_options.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  gradient_options.end.x = 10;
  gradient_options.stops = stops;
  gradient_options.stop_count = 2;
  textra_resolved_gradient_t* gradient = nullptr;
  ASSERT_EQ(textra_resolved_gradient_create(&gradient_options, &gradient),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_fill_gradient(paint.get(), gradient),
            TEXTRA_STATUS_OK);
  textra_resolved_gradient_destroy(gradient);
  uint32_t count = 0;
  const auto* shadows = textra_paint_get_shadows(paint.get(), &count);
  ASSERT_EQ(count, 1u);
  ASSERT_EQ(shadows[0].argb, shadow.argb);
  EXPECT_EQ(shadows, textra_paint_get_shadows(paint.get(), nullptr));
  const auto* borrowed_gradient = textra_paint_get_gradient(paint.get());
  ASSERT_NE(borrowed_gradient, nullptr);
  EXPECT_EQ(borrowed_gradient, textra_paint_get_gradient(paint.get()));
  EXPECT_EQ(borrowed_gradient->colors[0], 0xffff0000u);
  ASSERT_EQ(textra_paint_set_fill_gradient(paint.get(), borrowed_gradient),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_shadows(paint.get(), shadows, count),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_font_family(
                paint.get(), textra_paint_get_font_family(paint.get()), 6),
            TEXTRA_STATUS_OK);
  EXPECT_STREQ(textra_paint_get_font_family(paint.get()), "custom");
  void* object = nullptr;
  ASSERT_EQ(textra_paint_get_host_object(paint.get(), &object),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(object, &destroyed);
  EXPECT_EQ(destroyed, 0);
  paint.reset();
  EXPECT_EQ(destroyed, 1);
  EXPECT_EQ(textra_paint_get_font_family(nullptr), nullptr);
  EXPECT_EQ(textra_paint_get_gradient(nullptr), nullptr);
  EXPECT_EQ(textra_paint_get_shadows(nullptr, &count), nullptr);
  EXPECT_EQ(count, 0u);
}

TEST(PaintCapi, CanonicalValueAndValidatedAttributes) {
  static_assert(std::is_same_v<textra_paint_t, textra_paint_t>);
  static_assert(!std::is_base_of_v<textra_capi::RefCounted, textra_paint_t>);
  auto p = CreatePaint();
  ASSERT_TRUE(p);
  float value = 0;
  EXPECT_EQ(textra_paint_get_text_size(p.get(), &value), TEXTRA_STATUS_OK);
  EXPECT_EQ(value, 14);
  EXPECT_EQ(textra_paint_set_text_size(p.get(), 32), TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_text_size(p.get(), -1),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_paint_get_text_size(p.get(), &value), TEXTRA_STATUS_OK);
  EXPECT_EQ(value, 32);
  EXPECT_EQ(textra_paint_set_text_size(p.get(), 0), TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_stroke_width(p.get(), 2.5f), TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_stroke_miter(p.get(), 4), TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_text_skew(p.get(), -.25f), TEXTRA_STATUS_OK);
  for (auto value : {TEXTRA_FALSE, TEXTRA_TRUE}) {
    EXPECT_EQ(textra_paint_set_fake_bold(p.get(), value), TEXTRA_STATUS_OK);
    EXPECT_EQ(textra_paint_set_fake_italic(p.get(), value), TEXTRA_STATUS_OK);
    textra_bool_t actual = TEXTRA_FALSE;
    EXPECT_EQ(textra_paint_get_fake_bold(p.get(), &actual), TEXTRA_STATUS_OK);
    EXPECT_EQ(actual, value);
    EXPECT_EQ(textra_paint_get_fake_italic(p.get(), &actual), TEXTRA_STATUS_OK);
    EXPECT_EQ(actual, value);
  }
  EXPECT_EQ(textra_paint_set_fake_bold(p.get(), 2),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_paint_get_fake_italic(p.get(), nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_paint_set_fill_color(p.get(), 0xff123456), TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_stroke_color(p.get(), 0xff654321),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_underline(p.get(), TEXTRA_TRUE), TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_cap(p.get(), TEXTRA_PAINT_CAP_ROUND),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_join(p.get(), TEXTRA_PAINT_JOIN_BEVEL),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_set_join(p.get(), 3), TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_paint_set_stroke_width(
                p.get(), std::numeric_limits<float>::infinity()),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  TestCanvasPaint view;
  InitializeTestCanvasPaint(&view, p.get(), nullptr, nullptr);
  std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
      view_guard(&view, DestroyTestCanvasPaint);
  EXPECT_EQ(view.value.fill_color, 0xff123456u);
  EXPECT_EQ(view.value.stroke_color, 0xff654321u);
  EXPECT_EQ(view.value.stroke_width, 2.5f);
  EXPECT_EQ(view.value.stroke_miter, 4);
  EXPECT_EQ(view.value.text_skew, -.25f);
  EXPECT_EQ(view.value.underline, 1u);
  EXPECT_EQ(view.value.cap, 1u);
  EXPECT_EQ(view.value.join, 2u);
  EXPECT_EQ(textra_paint_create(nullptr), TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_paint_get_text_size(nullptr, &value),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(textra_paint_get_text_size(p.get(), nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  textra_paint_destroy(nullptr);
}
TEST(PaintCapi, CopiesBoundedStringsAndShadows) {
  auto p = CreatePaint();
  char family[] = {'t', 'e', 's', 't'};
  ASSERT_EQ(textra_paint_set_font_family(p.get(), family, sizeof(family)),
            TEXTRA_STATUS_OK);
  family[0] = 'X';
  uint32_t count = 0;
  EXPECT_EQ(textra_paint_copy_font_family(p.get(), nullptr, 0, &count),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(count, 4u);
  char output[4] = {'!', '!', '!', '!'};
  EXPECT_EQ(textra_paint_copy_font_family(p.get(), output, 3, &count),
            TEXTRA_STATUS_BUFFER_TOO_SMALL);
  EXPECT_EQ(output[0], '!');
  EXPECT_EQ(textra_paint_copy_font_family(p.get(), output, 4, &count),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(std::string(output, 4), "test");
  const char invalid[] = {'\xc0', '\x80'};
  EXPECT_EQ(textra_paint_set_font_family(p.get(), invalid, 2),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  textra_text_shadow_t shadow{0xff123456, 2, 3, 4};
  ASSERT_EQ(textra_paint_set_shadows(p.get(), &shadow, 1), TEXTRA_STATUS_OK);
  shadow.argb = 0;
  shadow.blur_radius = -1;
  EXPECT_EQ(textra_paint_set_shadows(p.get(), &shadow, 1),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  textra_text_shadow_t out{};
  EXPECT_EQ(textra_paint_copy_shadows(p.get(), &out, 1, &count),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(count, 1u);
  EXPECT_EQ(out.argb, 0xff123456u);
  EXPECT_EQ(out.blur_radius, 4);
  EXPECT_EQ(textra_paint_set_shadows(p.get(), nullptr, 0), TEXTRA_STATUS_OK);
  EXPECT_EQ(textra_paint_copy_shadows(p.get(), nullptr, 0, &count),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(count, 0u);
}
TEST(PaintCapi, RetainsGradientAndHostDependencies) {
  auto p = CreatePaint();
  textra_gradient_stop_t stops[]{{0xffff0000, 0}, {0xff0000ff, 1}};
  textra_resolved_gradient_options_t options{};
  options.struct_size = sizeof(options);
  options.type = TEXTRA_GRADIENT_TYPE_LINEAR;
  options.stops = stops;
  options.stop_count = 2;
  options.end.x = 10;
  textra_resolved_gradient_t* gradient = nullptr;
  ASSERT_EQ(textra_resolved_gradient_create(&options, &gradient),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_fill_gradient(p.get(), gradient),
            TEXTRA_STATUS_OK);
  textra_resolved_gradient_destroy(gradient);
  gradient = nullptr;
  ASSERT_EQ(textra_paint_get_fill_gradient(p.get(), &gradient),
            TEXTRA_STATUS_OK);
  ASSERT_NE(gradient, nullptr);
  EXPECT_EQ(gradient->colors[0], 0xffff0000u);
  textra_resolved_gradient_destroy(gradient);
  int destroyed = 0;
  textra_host_paint_options_t host_options{};
  host_options.struct_size = sizeof(host_options);
  host_options.paint = &destroyed;
  host_options.destroy = [](void*, void* p) { ++*static_cast<int*>(p); };
  textra_host_paint_t* host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&host_options, &host), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_host_paint(p.get(), host), TEXTRA_STATUS_OK);
  textra_host_paint_destroy(host);
  ASSERT_EQ(textra_paint_get_host_paint(p.get(), &host), TEXTRA_STATUS_OK);
  EXPECT_EQ(destroyed, 0);
  {
    TestCanvasPaint view;
    InitializeTestCanvasPaint(&view, p.get(), nullptr, nullptr);
    std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
        view_guard(&view, DestroyTestCanvasPaint);
    void* object = nullptr;
    ASSERT_EQ(textra_paint_get_host_object(&view.value, &object),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(object, &destroyed);
  }
  {
    // A property view carries the host object without dispatching to a canvas.
    textra_capi::OperationScope scope;
    TestCanvasPaint view;
    InitializeTestCanvasPaint(&view, p.get(), nullptr, nullptr);
    std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
        view_guard(&view, DestroyTestCanvasPaint);
    EXPECT_EQ(view.status, TEXTRA_STATUS_OK);
    void* object = nullptr;
    EXPECT_EQ(textra_paint_get_host_object(&view.value, &object),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(object, &destroyed);
    EXPECT_EQ(scope.local.error, TEXTRA_STATUS_OK);
  }
  p.reset();
  EXPECT_EQ(destroyed, 0);
  textra_host_paint_destroy(host);
  EXPECT_EQ(destroyed, 1);
}
struct Factory {
  int destroyed = 0, updates = 0;
  uint32_t last_color = 0;
};
textra_backend_canvas_api_t CanvasApi() {
  textra_backend_canvas_api_t api{};
  api.struct_size = sizeof(api);
  api.version = TEXTRA_ABI_VERSION;
  api.draw_rect = [](void* u, float, float, float, float,
                     const textra_paint_t* view) -> textra_status_t {
    auto& f = *static_cast<Factory*>(u);
    ++f.updates;
    f.last_color = view->fill_color;
    return TEXTRA_STATUS_OK;
  };
  api.destroy = [](void* u) { ++static_cast<Factory*>(u)->destroyed; };
  return api;
}
TEST(PaintCapi, CanvasDefaultsAndCleanupBeforeCanvasDestruction) {
  Factory factory;
  auto api = CanvasApi();
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
  options.native_canvas = &factory;
  options.callbacks = &api;
  textra_canvas_t* canvas = &options;
  ASSERT_EQ(ValidateCanvas(canvas), TEXTRA_STATUS_OK);
  textra_paint_t* paint = nullptr;
  ASSERT_EQ(textra_canvas_create_paint(canvas, &paint), TEXTRA_STATUS_OK);
  ASSERT_NE(paint, nullptr);
  float size = 0;
  EXPECT_EQ(textra_paint_get_text_size(paint, &size), TEXTRA_STATUS_OK);
  EXPECT_EQ(size, 14);
  if (TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    canvas->callbacks->destroy(canvas->native_canvas);
  EXPECT_EQ(factory.destroyed, 1);
  textra_paint_destroy(paint);
}
TEST(PaintCapi, SettersReachEachSynchronousDrawingResource) {
  Factory factory;
  auto api = CanvasApi();
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
  options.native_canvas = &factory;
  options.callbacks = &api;
  textra_canvas_t* canvas = &options;
  ASSERT_EQ(ValidateCanvas(canvas), TEXTRA_STATUS_OK);
  textra_paint_t* paint = nullptr;
  ASSERT_EQ(textra_canvas_create_paint(canvas, &paint), TEXTRA_STATUS_OK);
  for (uint32_t color : {0xff123456u, 0xffabcdefu}) {
    ASSERT_EQ(textra_paint_set_fill_color(paint, color), TEXTRA_STATUS_OK);
    textra_capi::OperationScope scope;
    TestCanvasPaint view;
    InitializeTestCanvasPaint(&view, paint, canvas, nullptr);
    std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
        view_guard(&view, DestroyTestCanvasPaint);
    ASSERT_EQ(view.status, TEXTRA_STATUS_OK);
    EXPECT_EQ(canvas->callbacks->draw_rect(canvas->native_canvas, 0, 0, 10, 10,
                                           &view.value),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(factory.last_color, color);
  }
  EXPECT_EQ(factory.updates, 2);
  textra_paint_destroy(paint);
  if (TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    canvas->callbacks->destroy(canvas->native_canvas);
}

TEST(PaintCapi, HostResourceRetainsWithoutAllocatingWrapperHandles) {
  static_assert(std::is_standard_layout_v<textra_host_paint_t>);
  static_assert(
      !std::is_base_of_v<textra_capi::RefCounted, textra_host_paint_t>);
  int destroyed = 0;
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &destroyed;
  options.destroy = [](void*, void* object) { ++*static_cast<int*>(object); };
  textra_host_paint_t* host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
  auto paint = CreatePaint();
  ASSERT_EQ(textra_paint_set_host_paint(paint.get(), host), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_host_paint(paint.get(), host), TEXTRA_STATUS_OK);
  textra_host_paint_t* retained = nullptr;
  ASSERT_EQ(textra_paint_get_host_paint(paint.get(), &retained),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(retained, host);
  textra_host_paint_destroy(host);
  paint.reset();
  EXPECT_EQ(destroyed, 0);
  textra_host_paint_destroy(retained);
  EXPECT_EQ(destroyed, 1);
}

TEST(PaintCapi, HostCreationRespectsCompleteOptionFields) {
  int destroyed = 0;
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &destroyed;
  options.destroy = [](void*, void* object) { ++*static_cast<int*>(object); };
  EXPECT_EQ(textra_host_paint_create(&options, nullptr),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  textra_host_paint_t* host = reinterpret_cast<textra_host_paint_t*>(1);
  options.struct_size =
      offsetof(textra_host_paint_options_t, paint) + sizeof(options.paint) - 1;
  EXPECT_EQ(textra_host_paint_create(&options, &host),
            TEXTRA_STATUS_INVALID_ARGUMENT);
  EXPECT_EQ(host, nullptr);
  EXPECT_EQ(destroyed, 0);
  options.struct_size = offsetof(textra_host_paint_options_t, destroy) +
                        sizeof(options.destroy) - 1;
  ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
  EXPECT_EQ(host->destroy, nullptr);
  textra_host_paint_destroy(host);
  EXPECT_EQ(destroyed, 0);
  options.struct_size = sizeof(options);
  ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
  textra_host_paint_destroy(host);
  EXPECT_EQ(destroyed, 1);
}

TEST(PaintCapi, ActiveDrawRetainsHostAcrossReplacement) {
  int destroyed = 0;
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &destroyed;
  options.destroy = [](void*, void* object) { ++*static_cast<int*>(object); };
  textra_host_paint_t* host = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &host), TEXTRA_STATUS_OK);
  auto paint = CreatePaint();
  ASSERT_EQ(textra_paint_set_host_paint(paint.get(), host), TEXTRA_STATUS_OK);
  textra_host_paint_destroy(host);
  {
    TestCanvasPaint view;
    InitializeTestCanvasPaint(&view, paint.get(), nullptr, nullptr);
    std::unique_ptr<TestCanvasPaint, decltype(&DestroyTestCanvasPaint)>
        view_guard(&view, DestroyTestCanvasPaint);
    ASSERT_EQ(textra_paint_set_host_paint(paint.get(), nullptr),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(destroyed, 0);
    void* object = nullptr;
    EXPECT_EQ(textra_paint_get_host_object(&view.value, &object),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(object, &destroyed);
  }
  EXPECT_EQ(destroyed, 1);
}

TEST(PaintCapi, ReplacementIsPublishedBeforeHostDestructor) {
  auto paint = CreatePaint();
  struct State {
    textra_paint_t* paint;
    textra_host_paint_t* expected;
    int destroyed = 0;
  } state{paint.get(), nullptr};
  textra_host_paint_options_t options{};
  options.struct_size = sizeof(options);
  options.paint = &state;
  options.destroy = [](void*, void* object) {
    auto& state = *static_cast<State*>(object);
    textra_host_paint_t* current = nullptr;
    EXPECT_EQ(textra_paint_get_host_paint(state.paint, &current),
              TEXTRA_STATUS_OK);
    EXPECT_EQ(current, state.expected);
    textra_host_paint_destroy(current);
    ++state.destroyed;
  };
  textra_host_paint_t* old = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &old), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_host_paint(paint.get(), old), TEXTRA_STATUS_OK);
  textra_host_paint_destroy(old);
  options.destroy = nullptr;
  ASSERT_EQ(textra_host_paint_create(&options, &state.expected),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_host_paint(paint.get(), state.expected),
            TEXTRA_STATUS_OK);
  EXPECT_EQ(state.destroyed, 1);
  textra_host_paint_destroy(state.expected);
}
}  // namespace

TEST(PaintCapi, DefaultFontFamilySurvivesReplacementAndSelfAssignment) {
  auto first = CreatePaint();
  auto second = CreatePaint();
  EXPECT_STREQ(textra_paint_get_font_family(first.get()), "pingfang");
  ASSERT_EQ(textra_paint_set_font_family(
                first.get(), textra_paint_get_font_family(first.get()), 8),
            TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_font_family(first.get(), "custom", 6),
            TEXTRA_STATUS_OK);
  first.reset();
  EXPECT_STREQ(textra_paint_get_font_family(second.get()), "pingfang");
  ASSERT_EQ(textra_paint_set_font_family(second.get(), nullptr, 0),
            TEXTRA_STATUS_OK);
  EXPECT_STREQ(textra_paint_get_font_family(second.get()), "");
}

TEST(PaintCapi, TransparentBlackHasIndependentColorPresence) {
  auto paint = CreatePaint();
  EXPECT_FALSE(textra_paint_has_fill_color(paint.get()));
  EXPECT_FALSE(textra_paint_has_stroke_color(paint.get()));
  ASSERT_EQ(textra_paint_set_fill_color(paint.get(), 0), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_set_stroke_color(paint.get(), 0), TEXTRA_STATUS_OK);
  EXPECT_TRUE(textra_paint_has_fill_color(paint.get()));
  EXPECT_TRUE(textra_paint_has_stroke_color(paint.get()));
  uint32_t value = 1;
  ASSERT_EQ(textra_paint_get_fill_color(paint.get(), &value), TEXTRA_STATUS_OK);
  EXPECT_EQ(value, 0u);
  ASSERT_EQ(textra_paint_clear_fill_color(paint.get()), TEXTRA_STATUS_OK);
  ASSERT_EQ(textra_paint_clear_stroke_color(paint.get()), TEXTRA_STATUS_OK);
  EXPECT_FALSE(textra_paint_has_fill_color(paint.get()));
  EXPECT_FALSE(textra_paint_has_stroke_color(paint.get()));
}
