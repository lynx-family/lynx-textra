// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.

#include <gtest/gtest.h>

#include "src/capi/textra_canvas_internal.h"
#include "src/capi/textra_internal.h"
#include "test/capi/typeface_operations_test_support.h"
#if defined(__APPLE__)
#include <CoreGraphics/CoreGraphics.h>
#endif
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <type_traits>
#include <vector>

#include "src/capi/textra_paint_internal.h"
#include "src/ports/platform_helper.h"
#include "src/textlayout/backend_resources.h"
#include "src/textlayout/text_layout.h"
#include "test/capi/backend_operations_test_support.h"
#include "test/capi/canvas_operations_test_support.h"
#include "test_utils.h"

namespace {

constexpr uint32_t MakeFourByteTag(char a, char b, char c, char d) {
  return (static_cast<uint32_t>(static_cast<uint8_t>(a)) << 24) |
         (static_cast<uint32_t>(static_cast<uint8_t>(b)) << 16) |
         (static_cast<uint32_t>(static_cast<uint8_t>(c)) << 8) |
         static_cast<uint32_t>(static_cast<uint8_t>(d));
}

TEST(SkityTypefaceHelperTest, GetWidthBoundsOverwritesOutput) {
  std::array<GlyphID, 2> glyphs = {
      textra_typeface_unichar_to_glyph(TFH_DEFAULT.get(), U'A', 0),
      textra_typeface_unichar_to_glyph(TFH_DEFAULT.get(), U'g', 0)};
  std::array<float, 4> bounds_from_positive_sentinel = {
      std::numeric_limits<float>::max(), std::numeric_limits<float>::max(),
      std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
  std::array<float, 4> bounds_from_negative_sentinel = {
      std::numeric_limits<float>::lowest(),
      std::numeric_limits<float>::lowest(),
      std::numeric_limits<float>::lowest(),
      std::numeric_limits<float>::lowest()};

  textra_typeface_get_width_bounds(TFH_DEFAULT.get(),
                                   bounds_from_positive_sentinel.data(),
                                   glyphs.data(), glyphs.size(), 20.f);
  textra_typeface_get_width_bounds(TFH_DEFAULT.get(),
                                   bounds_from_negative_sentinel.data(),
                                   glyphs.data(), glyphs.size(), 20.f);

  EXPECT_EQ(bounds_from_positive_sentinel, bounds_from_negative_sentinel);
  EXPECT_LT(bounds_from_positive_sentinel[1], bounds_from_positive_sentinel[3]);
}

TEST(SkityTypefaceHelperTest, SupportsTableAccessAndReadsHeadTable) {
  ASSERT_TRUE(textra_typeface_supports_table_access(TFH_DEFAULT.get()));

  constexpr uint32_t kHeadTag = MakeFourByteTag('h', 'e', 'a', 'd');
  const size_t head_size = textra_typeface_get_table_data(
      TFH_DEFAULT.get(), kHeadTag, 0, std::numeric_limits<size_t>::max(),
      nullptr);
  ASSERT_GE(head_size, 54u);

  std::vector<uint8_t> head_bytes(head_size, 0);
  const size_t copied = textra_typeface_get_table_data(
      TFH_DEFAULT.get(), kHeadTag, 0, head_size, head_bytes.data());
  EXPECT_EQ(copied, head_size);
  // Standard OpenType 'head' magicNumber at offset 12 is 0x5F0F3CF5.
  EXPECT_EQ(head_bytes[12], 0x5Fu);
  EXPECT_EQ(head_bytes[13], 0x0Fu);
  EXPECT_EQ(head_bytes[14], 0x3Cu);
  EXPECT_EQ(head_bytes[15], 0xF5u);

  constexpr uint32_t kMissingTag = MakeFourByteTag('Z', 'Z', 'Z', 'Z');
  EXPECT_EQ(textra_typeface_get_table_data(TFH_DEFAULT.get(), kMissingTag, 0,
                                           std::numeric_limits<size_t>::max(),
                                           nullptr),
            0u);
}

}  // namespace

namespace {
static_assert(!std::is_polymorphic_v<ttoffice::tttext::Typeface>);
static_assert(!std::is_polymorphic_v<ttoffice::tttext::FontManager>);
static_assert(!std::is_polymorphic_v<ttoffice::tttext::Canvas>);

TEST(CallbackResources, NestedPathCallbacksKeepRecordsIndependent) {
  struct State {
    ttoffice::tttext::Canvas* canvas = nullptr;
    const textra_path_t* outer = nullptr;
    const textra_path_t* inner = nullptr;
    textra_paint_t* painter = nullptr;
    int calls = 0;
  } state;
  const textra_point_t move_point[] = {{2, 3}};
  const textra_path_t child = {sizeof(textra_path_t),
                               TEXTRA_PATH_KIND_MOVE_TO,
                               move_point,
                               1,
                               0,
                               nullptr,
                               0};
  const textra_path_t outer = {sizeof(textra_path_t),
                               TEXTRA_PATH_KIND_MULTI_PATH,
                               nullptr,
                               0,
                               0,
                               &child,
                               1};
  const textra_point_t line_points[] = {{0, 0}, {4, 5}};
  const textra_path_t inner = {sizeof(textra_path_t),
                               TEXTRA_PATH_KIND_LINES,
                               line_points,
                               2,
                               0,
                               nullptr,
                               0};
  textra_paint_t painter{};
  state.outer = &outer;
  state.inner = &inner;
  state.painter = &painter;
  textra_backend_canvas_api_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  callbacks.draw_path = [](void* object, const textra_path_t* path,
                           const textra_paint_t* paint) -> textra_status_t {
    auto& state = *static_cast<State*>(object);
    const bool nested = ++state.calls == 2;
    EXPECT_EQ(path, nested ? state.inner : state.outer);
    EXPECT_EQ(paint->fill_color, state.painter->fill_color);
    if (!nested) {
      EXPECT_EQ(path->child_count, 1u);
      ttoffice::tttext::TestCanvasDrawPath(state.canvas, state.inner,
                                           state.painter);
      EXPECT_EQ(path, state.outer);
      EXPECT_EQ(paint->fill_color, state.painter->fill_color);
    }
    return TEXTRA_STATUS_OK;
  };
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.callbacks = &callbacks;
  options.native_canvas = &state;
  ttoffice::tttext::Canvas canvas(options);
  state.canvas = &canvas;
  ttoffice::tttext::TestCanvasDrawPath(&(canvas), &outer, &painter);
  EXPECT_EQ(state.calls, 2);
}
}  // namespace

TEST(CallbackResources, UnifiedAbiCanvasRecordIsAccepted) {
  textra_backend_canvas_api_t callbacks{};
  callbacks.struct_size = sizeof(callbacks);
  callbacks.version = TEXTRA_ABI_VERSION;
  textra_canvas_options_t options{};
  options.struct_size = sizeof(options);
  options.backend = TEXTRA_RENDERING_BACKEND_SKITY;
  options.callbacks = &callbacks;
  textra_canvas_t* canvas = nullptr;
  EXPECT_EQ(
      (canvas = &options,
       options.callbacks ? ValidateCanvas(canvas)
                         : textra_native_canvas_callbacks_initialize(canvas)),
      TEXTRA_STATUS_OK);
  ASSERT_NE(canvas, nullptr);
  if (TEXTRA_CANVAS_CALLBACK(canvas, destroy))
    canvas->callbacks->destroy(canvas->native_canvas);
}

// SDK resources belong to the platform draw callback, not the engine paint.
namespace {
namespace ttpaint = ttoffice::tttext;
struct PaintCallbacksState {
  int draws = 0;
  textra_status_t draw_status = TEXTRA_STATUS_OK;
  std::function<void()> nested;
  std::vector<uint32_t> colors;
  textra_backend_canvas_api_t api{};
  PaintCallbacksState() {
    api.struct_size = sizeof(api);
    api.version = TEXTRA_ABI_VERSION;
    api.draw_rect = [](void* u, float, float, float, float,
                       const textra_paint_t* view) {
      auto& state = *static_cast<PaintCallbacksState*>(u);
      const auto color = view->fill_color;
      ++state.draws;
      state.colors.push_back(color);
      auto nested = std::exchange(state.nested, {});
      if (nested) nested();
      EXPECT_EQ(view->fill_color, color);
      return state.draw_status;
    };
  }
  ttpaint::CanvasOwner MakeCanvas() {
    ttpaint::CanvasOwner canvas(new ttpaint::Canvas{}, DestroyPlatformCanvas);
    canvas->struct_size = sizeof(*canvas);
    canvas->callbacks = &api;
    canvas->native_canvas = this;
    return canvas;
  }
};
}  // namespace

TEST(BackendPaintTest, RepeatedDrawReceivesUpdatedProperties) {
  PaintCallbacksState state;
  auto canvas = state.MakeCanvas();
  auto painter = ttpaint::TestCreatePaint(canvas.get());
  for (uint32_t color : {0xffff0000u, 0xff00ff00u}) {
    ASSERT_EQ(textra_paint_set_fill_color(painter.get(), color),
              TEXTRA_STATUS_OK);
    ttpaint::TestCanvasDrawRect(canvas.get(), 0, 0, 10, 10, painter.get());
  }
  EXPECT_EQ(state.colors, (std::vector<uint32_t>{0xffff0000u, 0xff00ff00u}));
}

TEST(BackendPaintTest, NestedDrawKeepsOuterPropertiesIndependent) {
  PaintCallbacksState state;
  auto canvas = state.MakeCanvas();
  auto painter = ttpaint::TestCreatePaint(canvas.get());
  textra_paint_set_fill_color(painter.get(), 0xffff0000u);
  state.nested = [&]() {
    textra_paint_set_fill_color(painter.get(), 0xff00ff00u);
    ttpaint::TestCanvasDrawRect(canvas.get(), 0, 0, 5, 5, painter.get());
  };
  ttpaint::TestCanvasDrawRect(canvas.get(), 0, 0, 10, 10, painter.get());
  EXPECT_EQ(state.colors, (std::vector<uint32_t>{0xffff0000u, 0xff00ff00u}));
}

TEST(BackendPaintTest, DrawFailureUsesExistingOperationErrorAndCanRetry) {
  PaintCallbacksState state;
  auto canvas = state.MakeCanvas();
  auto painter = ttpaint::TestCreatePaint(canvas.get());
  state.draw_status = TEXTRA_STATUS_OUT_OF_MEMORY;
  {
    textra_capi::OperationScope scope;
    ttpaint::TestCanvasDrawRect(canvas.get(), 0, 0, 10, 10, painter.get());
    EXPECT_EQ(scope.local.error, TEXTRA_STATUS_OUT_OF_MEMORY);
    ttpaint::TestCanvasDrawRect(canvas.get(), 0, 0, 10, 10, painter.get());
    EXPECT_EQ(state.draws, 1);
  }
  state.draw_status = TEXTRA_STATUS_OK;
  {
    textra_capi::OperationScope scope;
    ttpaint::TestCanvasDrawRect(canvas.get(), 0, 0, 10, 10, painter.get());
    EXPECT_EQ(scope.local.error, TEXTRA_STATUS_OK);
    EXPECT_EQ(state.draws, 2);
  }
}

#if defined(TEXTRA_ENABLE_MACOS_BACKEND)
TEST(BackendPaintTest, NativeMacCanvasUsesEngineDefaultsWithoutSdkState) {
  auto space = CGColorSpaceCreateDeviceRGB();
  auto context = CGBitmapContextCreate(nullptr, 8, 8, 8, 32, space,
                                       kCGImageAlphaPremultipliedLast);
  CGColorSpaceRelease(space);
  ASSERT_NE(context, nullptr);
  auto canvas = ttoffice::tttext::CanvasOwner(
      CreatePlatformCanvas(static_cast<textra_rendering_backend_t>(
                               ttpaint::RenderingBackend::kMacOS),
                           context, nullptr),
      DestroyPlatformCanvas);
  ASSERT_NE(canvas, nullptr);
  auto painter = ttpaint::TestCreatePaint(canvas.get());
  EXPECT_EQ(painter->text_size, 14);
  EXPECT_EQ(painter->fill_color, TEXTRA_COLOR_TRANSPARENT);
  EXPECT_EQ(painter->stroke_color, TEXTRA_COLOR_TRANSPARENT);
  EXPECT_STREQ(painter->font_family, "pingfang");
  painter.reset();
  canvas.reset();
  CGContextRelease(context);
}
#endif
